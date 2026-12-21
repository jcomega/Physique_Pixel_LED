#include "connexion_maison.h"
#include "journal.h"

#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_wifi.h>

namespace noyau {

using wifimaison::Etat;
using wifimaison::Raison;

namespace {
const char* const NVS_ESPACE = "wifimaison";
constexpr int MAX_RESEAUX = 20;  // réseaux listés au plus

// Partagé entre les pages (tâche AsyncTCP), les événements Wi-Fi (tâche des événements)
// et entretien() (boucle principale), sous ce verrou
SemaphoreHandle_t verrou = nullptr;
struct Partage {
  // Demandes des pages
  bool chercher = false;
  bool oublier = false;
  bool nouveau = false;
  char ssid[33] = "";
  char mdp[65] = "";
  // Événements Wi-Fi
  bool evtRelie = false;
  uint8_t canalRelie = 0;
  uint8_t bssid[6] = {};  // point d'émission de la box (plusieurs possibles : répéteur, mesh)
  bool evtCoupe = false;
  uint8_t codeCoupe = 0;
  uint32_t tRelie = 0, tCoupe = 0;  // millis() des deux événements (diagnostic des refus de la box)
  // Réponses toutes prêtes
  char etat[256] = "{}";
  char reseaux[MAX_RESEAUX * 80 + 32] = "{\"encours\":false,\"reseaux\":[]}";
} partage;
uint8_t canalAttendu = 1;  // pour l'événement « relié » (fixé une fois au démarrage)

struct Verrou {
  Verrou() { xSemaphoreTake(verrou, portMAX_DELAY); }
  ~Verrou() { xSemaphoreGive(verrou); }
};

// Ajoute s entre guillemets, échappé pour JSON (caractères de contrôle remplacés par « ? »)
void ajouterTexte(String& json, const char* s) {
  json += '"';
  for (; *s; s++) {
    const char c = *s;
    if (c == '"' || c == '\\') {
      json += '\\';
      json += c;
    } else if ((unsigned char)c < 0x20) {
      json += '?';
    } else {
      json += c;
    }
  }
  json += '"';
}

const char* nomEtat(Etat e) {
  switch (e) {
    case Etat::AUCUN: return "aucun";
    case Etat::CONNEXION: return "connexion";
    case Etat::RELIE: return "relie";
    case Etat::ATTENTE: return "attente";
    case Etat::MAUVAIS_CANAL: return "canal";
  }
  return "?";
}

const char* nomRaison(Raison r) {
  switch (r) {
    case Raison::AUCUNE: return "";
    case Raison::INTROUVABLE: return "introuvable";
    case Raison::MOT_DE_PASSE: return "mot de passe refuse ?";
    case Raison::AUTRE: return "refus";
    case Raison::DELAI: return "pas de reponse";
    case Raison::PERDU: return "liaison perdue";
  }
  return "";
}

// Page de configuration (dans le programme : fonctionne même sans LittleFS)
const char PAGE_WIFI[] PROGMEM = R"PAGE(<!DOCTYPE html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>PixelLED - Wi-Fi</title>
<style>
body{margin:0;padding:0 1em;font-family:sans-serif;background:#111;color:#eee;max-width:28em;margin:auto}
h1{font-size:1.3em;text-align:center}
.boite{background:#222;border-radius:8px;padding:.7em;margin:.8em 0}
#etat b{color:#fd6}#etat.relie b{color:#6f6}#etat.canal b,#etat.attente b{color:#f66}
button{font-size:1em;border:0;border-radius:8px;background:#335;color:#fff;padding:.6em 1em;margin:.3em 0}
button:active{background:#66c}
.vert{background:#383}.rouge{background:#633}
input,select{font-size:1em;width:100%;box-sizing:border-box;padding:.5em;margin:.3em 0;border-radius:6px;border:0}
label{display:block;margin-top:.5em}
#reseaux div{padding:.5em;border-bottom:1px solid #333;cursor:pointer}
#reseaux div:active{background:#335}
small{color:#999}
</style></head><body>
<h1>PixelLED : Wi-Fi de la maison</h1>
<div class="boite" id="etat">...</div>
<div class="boite">
<button id="chercher">Chercher les réseaux</button>
<div><small>La recherche dure quelques secondes ; les télécommandes peuvent décrocher un instant.</small></div>
<div id="reseaux"></div>
<label>Nom du réseau<input id="ssid" maxlength="32" autocomplete="off"></label>
<label>Mot de passe<input id="mdp" type="password" maxlength="63" autocomplete="off"></label>
<label><input type="checkbox" id="voir" style="width:auto"> afficher le mot de passe</label>
<button class="vert" id="enregistrer">Enregistrer et se relier</button>
<div id="retour"></div>
</div>
<div class="boite"><button class="rouge" id="oublier">Oublier ce réseau</button></div>
<p><a href="/" style="color:#9cf">Retour à la manette</a></p>
<script>
const $=id=>document.getElementById(id);
function texteEtat(e){
 if(e.etat=='aucun')return'<b>Aucun réseau enregistré</b>';
 const n='« '+esc(e.reseau)+' »';
 if(e.etat=='relie')return'<b>Reliée</b> à '+n+'<br>Adresse : '+e.ip+' (ou pixelled.local)<br>Signal : '+e.signal+' dBm, canal '+e.canal;
 if(e.etat=='connexion')return'<b>Connexion</b> à '+n+'…';
 if(e.etat=='canal')return'<b>Box sur le canal '+e.canal+'</b> : la carte a besoin du canal '+e.canalAttendu+
  ' (télécommandes). Réglez la box sur le canal '+e.canalAttendu+' puis enregistrez à nouveau.';
 return'<b>Pas reliée</b> à '+n+(e.raison?' ('+e.raison+')':'')+'<br>Nouvel essai dans '+e.dans+' s';
}
function esc(s){const d=document.createElement('div');d.textContent=s;return d.innerHTML}
async function etat(){
 try{const e=await(await fetch('/wifi/etat')).json();$('etat').className=e.etat;$('etat').innerHTML=texteEtat(e);
  if(!$('ssid').value&&e.reseau)$('ssid').value=e.reseau;}
 catch(x){$('etat').textContent='Carte injoignable';}
}
// Pendant la recherche, la carte quitte son canal : le téléphone peut la perdre quelques
// secondes. On réessaie (30 fois au plus) au lieu d'abandonner
async function lireReseaux(essais=30){
 let r;
 try{r=await(await fetch('/wifi/reseaux')).json();}catch(x){r=null;}
 if(!r||r.encours){
  if(essais>0){setTimeout(()=>lireReseaux(essais-1),1000);return;}
  $('chercher').disabled=false;$('reseaux').textContent='Pas de réponse : réessayez';return;}
 $('chercher').disabled=false;
 const l=$('reseaux');l.textContent='';
 if(!r.reseaux.length)l.textContent='Aucun réseau trouvé';
 for(const x of r.reseaux){const d=document.createElement('div');
  d.textContent=(x.protege?'🔒 ':'')+x.ssid+'  ('+x.signal+' dBm, canal '+x.canal+')';
  if(x.canal!=r.canalAttendu)d.textContent+=' ⚠ pas sur le canal '+r.canalAttendu;
  d.onclick=()=>{$('ssid').value=x.ssid;$('mdp').focus();};l.appendChild(d);}
}
$('chercher').onclick=async()=>{$('chercher').disabled=true;$('reseaux').textContent='Recherche…';
 try{await fetch('/wifi/chercher',{method:'POST'});}
 catch(x){$('chercher').disabled=false;$('reseaux').textContent='Carte injoignable';return;}
 setTimeout(()=>lireReseaux(),2500);};
$('voir').onchange=()=>{$('mdp').type=$('voir').checked?'text':'password';};
$('enregistrer').onclick=async()=>{
 const b=new URLSearchParams({ssid:$('ssid').value,mdp:$('mdp').value});
 const r=await fetch('/wifi/enregistrer',{method:'POST',body:b});
 $('retour').textContent=await r.text();$('mdp').value='';};
$('oublier').onclick=async()=>{if(!confirm('Oublier le réseau de la maison ?'))return;
 await fetch('/wifi/oublier',{method:'POST'});$('ssid').value='';etat();};
etat();setInterval(etat,2000);
</script></body></html>)PAGE";

void envoyerJson(AsyncWebServerRequest* r, const char* texte) {
  String copie;
  {
    Verrou v;
    copie = texte;
  }
  r->send(200, "application/json", copie);
}
}  // namespace

void ConnexionMaison::demarrer(uint8_t canal, AsyncWebServer& serveur) {
  canal_ = canal;
  canalAttendu = canal;
  verrou = xSemaphoreCreateMutex();

  Preferences nvs;
  if (nvs.begin(NVS_ESPACE, true)) {
    nvs.getString("ssid", ssid_, sizeof(ssid_));
    nvs.getString("mdp", mdp_, sizeof(mdp_));
    nvs.end();
  }
  // Pas de reconnexion automatique ni d'enregistrement par la bibliothèque : géré ici
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);

  WiFi.onEvent([](arduino_event_id_t evt, arduino_event_info_t info) {
    if (evt == ARDUINO_EVENT_WIFI_STA_CONNECTED) {
      // Box sur un autre canal : quittée tout de suite (le point d'accès l'a déjà suivie)
      if (info.wifi_sta_connected.channel != canalAttendu) esp_wifi_disconnect();
      Verrou v;
      partage.evtRelie = true;
      partage.canalRelie = info.wifi_sta_connected.channel;
      partage.tRelie = millis();
      memcpy(partage.bssid, info.wifi_sta_connected.bssid, 6);
    } else if (evt == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
      Verrou v;
      partage.evtCoupe = true;
      partage.codeCoupe = info.wifi_sta_disconnected.reason;
      partage.tCoupe = millis();
    }
  });

  if (MDNS.begin("pixelled")) MDNS.addService("http", "tcp", 80);

  serveur.on("/wifi/etat", HTTP_GET, [](AsyncWebServerRequest* r) { envoyerJson(r, partage.etat); });
  serveur.on("/wifi/reseaux", HTTP_GET, [](AsyncWebServerRequest* r) { envoyerJson(r, partage.reseaux); });
  serveur.on("/wifi/chercher", HTTP_POST, [](AsyncWebServerRequest* r) {
    {
      Verrou v;
      partage.chercher = true;
      strlcpy(partage.reseaux, "{\"encours\":true}", sizeof(partage.reseaux));
    }
    r->send(200, "text/plain; charset=utf-8", "ok");
  });
  serveur.on("/wifi/enregistrer", HTTP_POST, [](AsyncWebServerRequest* r) {
    const String ssid = r->hasParam("ssid", true) ? r->getParam("ssid", true)->value() : String();
    const String mdp = r->hasParam("mdp", true) ? r->getParam("mdp", true)->value() : String();
    if (ssid.length() < 1 || ssid.length() > 32) {
      r->send(400, "text/plain; charset=utf-8", "Nom du réseau : 1 à 32 caractères");
      return;
    }
    if (mdp.length() != 0 && (mdp.length() < 8 || mdp.length() > 63)) {
      r->send(400, "text/plain; charset=utf-8", "Mot de passe : 8 à 63 caractères (vide si réseau ouvert)");
      return;
    }
    {
      Verrou v;
      strlcpy(partage.ssid, ssid.c_str(), sizeof(partage.ssid));
      strlcpy(partage.mdp, mdp.c_str(), sizeof(partage.mdp));
      partage.nouveau = true;
    }
    r->send(200, "text/plain; charset=utf-8", "Enregistré : connexion dans quelques secondes");
  });
  serveur.on("/wifi/oublier", HTTP_POST, [](AsyncWebServerRequest* r) {
    {
      Verrou v;
      partage.oublier = true;
    }
    r->send(200, "text/plain; charset=utf-8", "ok");
  });

  // La page en dernier : « /wifi » capte aussi « /wifi/… » (ESPAsyncWebServer), essayé avant elle
  serveur.on("/wifi", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "text/html; charset=utf-8", (const uint8_t*)PAGE_WIFI, strlen_P(PAGE_WIFI));
  });

  suivi_.configurer(ssid_[0] != '\0', millis());
  journal.printf("Wi-Fi maison : %s%s%s\n", ssid_[0] ? "reseau enregistre \"" : "aucun reseau enregistre",
                ssid_, ssid_[0] ? "\"" : "");
  preparerEtat();
}

void ConnexionMaison::enregistrer(const char* ssid, const char* mdp) {
  strlcpy(ssid_, ssid, sizeof(ssid_));
  strlcpy(mdp_, mdp, sizeof(mdp_));
  Preferences nvs;
  if (nvs.begin(NVS_ESPACE, false)) {
    if (ssid_[0]) {
      nvs.putString("ssid", ssid_);
      nvs.putString("mdp", mdp_);
    } else {
      nvs.clear();
    }
    nvs.end();
  }
}

void ConnexionMaison::lancerTentative() {
  journal.printf("Wi-Fi maison : connexion a \"%s\"\n", ssid_);
  WiFi.begin(ssid_, mdp_[0] ? mdp_ : nullptr, canal_);  // canal : cherché en premier
}

void ConnexionMaison::entretien() {
  const uint32_t maintenant = millis();

  // 1. Événements Wi-Fi reçus depuis la dernière fois
  bool evtRelie, evtCoupe, nouveau, oublier, chercher;
  uint8_t canalRelie, codeCoupe, bssid[6];
  uint32_t tRelie, tCoupe;
  char ssid[33], mdp[65];
  {
    Verrou v;
    evtRelie = partage.evtRelie;
    canalRelie = partage.canalRelie;
    memcpy(bssid, partage.bssid, 6);
    evtCoupe = partage.evtCoupe;
    codeCoupe = partage.codeCoupe;
    tRelie = partage.tRelie;
    tCoupe = partage.tCoupe;
    nouveau = partage.nouveau;
    oublier = partage.oublier;
    chercher = partage.chercher;
    strlcpy(ssid, partage.ssid, sizeof(ssid));
    strlcpy(mdp, partage.mdp, sizeof(mdp));
    partage.evtRelie = partage.evtCoupe = partage.nouveau = partage.oublier = partage.chercher = false;
    partage.mdp[0] = '\0';
  }
  if (evtRelie)
    journal.printf("Wi-Fi maison : associee a %02X:%02X:%02X:%02X:%02X:%02X, canal %u, signal %d dBm\n", bssid[0],
                   bssid[1], bssid[2], bssid[3], bssid[4], bssid[5], canalRelie, WiFi.RSSI());
  if (evtRelie && evtCoupe)
    journal.printf("Wi-Fi maison : coupure %ld ms %s l'association%s\n", labs((long)(int32_t)(tCoupe - tRelie)),
                   (int32_t)(tCoupe - tRelie) < 0 ? "avant" : "apres",
                   (int32_t)(tCoupe - tRelie) < 0 ? " (essai refait par la puce)" : "");
  wifimaison::Suivi::Evenements e;
  e.relie = evtRelie;
  e.canal = canalRelie;
  e.tRelie = tRelie;
  e.coupe = evtCoupe;
  e.raison = wifimaison::Suivi::raisonDuCode(codeCoupe);
  e.tCoupe = tCoupe;
  bool coupureComptee = false;
  if (!suivi_.traiter(e, canal_, maintenant, coupureComptee))
    journal.printf("Wi-Fi maison : box sur le canal %u au lieu de %u, quittee\n", canalRelie, canal_);
  if (coupureComptee)
    journal.printf("Wi-Fi maison : coupe (code %u, %s), nouvel essai dans %lu s\n", codeCoupe,
                   nomRaison(suivi_.raison()), (unsigned long)((suivi_.prochainEssai() - maintenant + 999) / 1000));

  // 2. Demandes des pages. Après un changement, la tentative attend l'entretien suivant :
  // l'événement de la déconnexion arrive entre-temps et sera ignoré (état ATTENTE)
  if (nouveau || oublier) {
    WiFi.disconnect(false, false);
    enregistrer(oublier ? "" : ssid, oublier ? "" : mdp);
    suivi_.configurer(ssid_[0] != '\0', maintenant + 1000);
    journal.printf("Wi-Fi maison : %s\n", oublier ? "reseau oublie" : "nouveau reseau enregistre");
  }
  if (chercher && !rechercheEnCours_ && suivi_.etat() != Etat::CONNEXION) {
    // 120 ms par canal (300 par défaut) : moins longtemps loin du canal des télécommandes
    rechercheEnCours_ = WiFi.scanNetworks(true, false, false, 120) == WIFI_SCAN_RUNNING;
    if (!rechercheEnCours_) {
      Verrou v;
      strlcpy(partage.reseaux, "{\"encours\":false,\"reseaux\":[]}", sizeof(partage.reseaux));
    }
  } else if (chercher) {
    Verrou v;
    partage.chercher = true;  // connexion en cours : recherche à l'entretien suivant
  }
  if (rechercheEnCours_) lireRecherche();

  // 3. Tentative (pas pendant une recherche)
  if (!rechercheEnCours_ && suivi_.aTenter(maintenant)) lancerTentative();

  // 4. Hors liaison, le point d'accès revient sur le canal des télécommandes s'il l'a quitté
  if (!rechercheEnCours_ && suivi_.etat() != Etat::RELIE && suivi_.etat() != Etat::CONNEXION) {
    uint8_t primaire = 0;
    wifi_second_chan_t secondaire;
    if (esp_wifi_get_channel(&primaire, &secondaire) == ESP_OK && primaire != canal_) {
      // Point d'accès actif : esp_wifi_set_channel() est refusé (ESP_FAIL, essayé le 2026-12-21) ;
      // on redonne le canal à la configuration du point d'accès (téléphones décrochés un instant)
      wifi_config_t config;
      esp_err_t e = esp_wifi_get_config(WIFI_IF_AP, &config);
      if (e == ESP_OK) {
        config.ap.channel = canal_;
        e = esp_wifi_set_config(WIFI_IF_AP, &config);
      }
      static esp_err_t dernierEchec = ESP_OK;  // un échec répété n'est écrit qu'une fois
      if (e == ESP_OK || e != dernierEchec)
        journal.printf("Wi-Fi maison : retour du point d'acces sur le canal %u (etait %u) : %s\n", canal_, primaire,
                      e == ESP_OK ? "ok" : esp_err_to_name(e));
      dernierEchec = e;
    }
  }

  if (suivi_.etat() != etatAffiche_ && suivi_.etat() == Etat::RELIE)
    journal.printf("Wi-Fi maison : relie a \"%s\", %s (pixelled.local), signal %d dBm, canal %u\n", ssid_,
                  WiFi.localIP().toString().c_str(), WiFi.RSSI(), suivi_.canalBox());
  etatAffiche_ = suivi_.etat();
  preparerEtat();
}

void ConnexionMaison::preparerEtat() {
  String json = "{\"etat\":\"";
  json += nomEtat(suivi_.etat());
  json += "\",\"reseau\":";
  ajouterTexte(json, ssid_);
  json += ",\"raison\":\"";
  json += nomRaison(suivi_.raison());
  json += "\",\"canalAttendu\":";
  json += canal_;
  json += ",\"canal\":";
  json += suivi_.canalBox();
  if (suivi_.etat() == Etat::RELIE) {
    json += ",\"ip\":\"";
    json += WiFi.localIP().toString();
    json += "\",\"signal\":";
    json += WiFi.RSSI();
  }
  const int32_t dans = (int32_t)(suivi_.prochainEssai() - millis());
  json += ",\"dans\":";
  json += dans > 0 ? (dans + 999) / 1000 : 0;
  json += '}';
  Verrou v;
  strlcpy(partage.etat, json.c_str(), sizeof(partage.etat));
}

void ConnexionMaison::lireRecherche() {
  const int16_t n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  rechercheEnCours_ = false;
  // Port série : tous les points d'émission trouvés (le même nom peut revenir sur plusieurs canaux)
  for (int i = 0; i < n; i++)
    journal.printf("Wi-Fi maison :   \"%s\" %s canal %d, %d dBm\n", WiFi.SSID(i).c_str(), WiFi.BSSIDstr(i).c_str(),
                  (int)WiFi.channel(i), (int)WiFi.RSSI(i));
  // Un réseau par nom (le plus fort), du plus fort au plus faible ; réseaux cachés ignorés
  int indices[MAX_RESEAUX];
  int nb = 0;
  for (int i = 0; i < n; i++) {
    const String nom = WiFi.SSID(i);
    if (nom.length() == 0) continue;
    int deja = -1;
    for (int k = 0; k < nb && deja < 0; k++)
      if (WiFi.SSID(indices[k]) == nom) deja = k;
    if (deja >= 0) {
      if (WiFi.RSSI(i) > WiFi.RSSI(indices[deja])) indices[deja] = i;
    } else if (nb < MAX_RESEAUX) {
      indices[nb++] = i;
    }
  }
  for (int a = 1; a < nb; a++)  // tri par insertion, du plus fort au plus faible
    for (int b = a; b > 0 && WiFi.RSSI(indices[b]) > WiFi.RSSI(indices[b - 1]); b--) {
      const int t = indices[b];
      indices[b] = indices[b - 1];
      indices[b - 1] = t;
    }
  String json = "{\"encours\":false,\"canalAttendu\":";
  json += canal_;
  json += ",\"reseaux\":[";
  for (int k = 0; k < nb; k++) {
    const int i = indices[k];
    if (k) json += ',';
    json += "{\"ssid\":";
    ajouterTexte(json, WiFi.SSID(i).c_str());
    json += ",\"signal\":";
    json += WiFi.RSSI(i);
    json += ",\"canal\":";
    json += WiFi.channel(i);
    json += ",\"protege\":";
    json += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "false" : "true";
    json += '}';
  }
  json += "]}";
  WiFi.scanDelete();
  journal.printf("Wi-Fi maison : recherche terminee, %d reseau(x)\n", n < 0 ? 0 : n);
  Verrou v;
  strlcpy(partage.reseaux, json.c_str(), sizeof(partage.reseaux));
}

}  // namespace noyau

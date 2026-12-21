#include "envoi_fichiers.h"

#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <MD5Builder.h>
#include <SD_MMC.h>

#include <algorithm>

#include "ff.h"  // FatFs : parcours rapide de la SD

#include "fichiers.h"
#include "journal.h"

namespace noyau {

namespace {
const char* const CACHE = "/.empreintes";
String motDePasseEnvoi;
volatile bool autorise = true;

enum Zone : uint8_t { ZONE_SD, ZONE_PAGE, ZONE_INCONNUE };

Zone zoneDe(AsyncWebServerRequest* r) {
  if (!r->hasParam("zone")) return ZONE_INCONNUE;
  const String z = r->getParam("zone")->value();
  return z == "sd" ? ZONE_SD : z == "page" ? ZONE_PAGE : ZONE_INCONNUE;
}

fs::FS* systemeDe(Zone z) {
  if (z == ZONE_SD) return SD_MMC.cardType() != CARD_NONE ? (fs::FS*)&SD_MMC : nullptr;
  if (z == ZONE_PAGE) return &LittleFS;
  return nullptr;
}

// Vérifie le mot de passe, l'autorisation et la zone ; sinon répond l'erreur et retourne nullptr
fs::FS* controler(AsyncWebServerRequest* r, Zone& zone) {
  if (motDePasseEnvoi.isEmpty() || !r->hasHeader("X-Mot-De-Passe") ||
      r->getHeader("X-Mot-De-Passe")->value() != motDePasseEnvoi) {
    r->send(401, "text/plain; charset=utf-8", "mot de passe refuse");
    return nullptr;
  }
  if (!autorise) {
    r->send(409, "text/plain; charset=utf-8", "partie en cours : revenir au menu");
    return nullptr;
  }
  zone = zoneDe(r);
  fs::FS* fs = systemeDe(zone);
  if (!fs) r->send(400, "text/plain; charset=utf-8", zone == ZONE_SD ? "carte SD absente" : "zone inconnue");
  return fs;
}

// Crée les dossiers parents de chemin
void creerDossiers(fs::FS& fs, const char* chemin) {
  char partiel[fichiers::LONGUEUR_CHEMIN + 1];
  for (const char* p = strchr(chemin + 1, '/'); p; p = strchr(p + 1, '/')) {
    const size_t n = (size_t)(p - chemin);
    memcpy(partiel, chemin, n);
    partiel[n] = '\0';
    if (!fs.exists(partiel)) fs.mkdir(partiel);
  }
}

// Texte qui grandit en PSRAM (la mémoire interne, ~130 Ko libres, sert au Wi-Fi et aux transferts de la SD)
struct Texte {
  char* d = nullptr;
  size_t n = 0, cap = 0;
  bool ok = true;
  ~Texte() { free(d); }
  void ajouter(const char* s, size_t l) {
    if (!ok) return;
    if (n + l + 1 > cap) {
      const size_t nouvelle = std::max(cap * 2, n + l + 1 + 16384);
      char* nd = (char*)heap_caps_realloc(d, nouvelle, MALLOC_CAP_SPIRAM);
      if (!nd) {
        ok = false;
        return;
      }
      d = nd;
      cap = nouvelle;
    }
    memcpy(d + n, s, l);
    n += l;
    d[n] = '\0';
  }
  void ajouter(const char* s) { ajouter(s, strlen(s)); }
};

// Ancien cache, en PSRAM : tableau trié par chemin (puis par ordre de lecture : la dernière ligne l'emporte)
struct Connue {
  fichiers::Empreinte e;
  uint32_t ordre;
};

// ----- Carte SD par FatFs -----
// Parcourir la SD avec openNextFile() d'Arduino coûtait ~42 ms par fichier (stat + fopen + stat, chacun relit
// le dossier depuis le début : 16 s pour 376 fichiers). f_readdir() donne nom, taille et date d'un coup.
// Date = date et heure FAT brutes ((fdate << 16) | ftime), la même après un envoi (infosSd).

// Lecteur FatFs de la SD ("0:" ou "1:"), ou -1
int lecteurSd() {
  static int lecteur = -1;
  if (lecteur >= 0) return lecteur;
  for (int i = 0; i < FF_VOLUMES; i++) {
    char racine[4] = {(char)('0' + i), ':', '/', '\0'};
    FF_DIR d;
    if (f_opendir(&d, racine) == FR_OK) {
      f_closedir(&d);
      lecteur = i;
      journal.printf("Envoi : carte SD = lecteur FatFs %d\n", i);
      break;
    }
  }
  return lecteur;
}

bool infosSd(const char* chemin, uint32_t& taille, uint32_t& date) {
  const int lecteur = lecteurSd();
  if (lecteur < 0) return false;
  char complet[fichiers::LONGUEUR_CHEMIN + 3];
  snprintf(complet, sizeof(complet), "%d:%s", lecteur, chemin);
  FILINFO info;
  if (f_stat(complet, &info) != FR_OK) return false;
  taille = (uint32_t)info.fsize;
  date = ((uint32_t)info.fdate << 16) | info.ftime;
  return true;
}

// ----- Liste (tâche du cœur 0) -----
struct Liste {
  volatile bool encours = false;
  bool pret = false;
  Zone zone = ZONE_INCONNUE;
  bool verifier = false;
  uint32_t fin = 0;  // millis() à la fin du calcul
  String json;
} liste;
constexpr uint32_t FRAICHEUR_LISTE_MS = 10000;  // une liste plus ancienne est recalculée
SemaphoreHandle_t verrouListe = nullptr;

struct Parcours {
  fs::FS* fs;
  Connue* cache = nullptr;  // ancien cache (PSRAM)
  size_t nbCache = 0;
  Texte json;
  Texte nouveauCache;
  uint32_t nb = 0, calcules = 0, ignores = 0;
  bool verifier = false;
  uint8_t* tampon = nullptr;  // lecture pour le MD5, en PSRAM pendant la liste
};

constexpr size_t TAILLE_TAMPON = 4096;

void calculerMd5(fs::File& f, char* md5, uint8_t* tampon) {
  MD5Builder m;
  m.begin();
  f.seek(0);
  size_t n;
  while ((n = f.read(tampon, TAILLE_TAMPON)) > 0) m.add(tampon, n);
  m.calculate();
  m.getChars(md5);
}

bool avant(const Connue& a, const Connue& b) {
  const int c = strcmp(a.e.chemin, b.e.chemin);
  return c < 0 || (c == 0 && a.ordre < b.ordre);
}

// Dernière ligne du cache pour ce chemin, ou nullptr
const Connue* chercher(const Parcours& p, const char* chemin) {
  const Connue* debut = p.cache;
  const Connue* fin = debut + p.nbCache;
  const Connue* apres = std::upper_bound(debut, fin, chemin, [](const char* c, const Connue& k) {
    return strcmp(c, k.e.chemin) < 0;
  });
  if (apres == debut) return nullptr;
  const Connue* k = apres - 1;
  return strcmp(k->e.chemin, chemin) == 0 ? k : nullptr;
}

// Relit le cache d'un coup (fichier entier en PSRAM), puis le trie
void lireCache(Parcours& p) {
  fs::File c = p.fs->open(CACHE, FILE_READ);
  if (!c) return;
  const size_t taille = c.size();
  char* texte = (char*)heap_caps_malloc(taille + 1, MALLOC_CAP_SPIRAM);
  const size_t maxLignes = taille / 38 + 1;  // ligne la plus courte : "0\t0\t<32 hex>\t/x\n"
  p.cache = (Connue*)heap_caps_malloc(maxLignes * sizeof(Connue), MALLOC_CAP_SPIRAM);
  if (texte && p.cache && c.read((uint8_t*)texte, taille) == taille) {
    texte[taille] = '\0';
    for (char* ligne = texte; *ligne && p.nbCache < maxLignes;) {
      char* fin = strchr(ligne, '\n');
      if (fin) *fin = '\0';
      if (fichiers::lireLigne(ligne, p.cache[p.nbCache].e)) {
        p.cache[p.nbCache].ordre = p.nbCache;
        p.nbCache++;
      }
      if (!fin) break;
      ligne = fin + 1;
    }
    std::sort(p.cache, p.cache + p.nbCache, avant);
  }
  free(texte);
  c.close();
}

// Un fichier trouvé : empreinte reprise du cache, ou calculée (fichier ouvert seulement dans ce cas)
void ajouterFichier(Parcours& p, fichiers::Empreinte& e) {
  const Connue* connu = chercher(p, e.chemin);
  if (!p.verifier && connu && connu->e.taille == e.taille && connu->e.date == e.date) {
    strlcpy(e.md5, connu->e.md5, sizeof(e.md5));
  } else {
    fs::File f = p.fs->open(e.chemin, FILE_READ);
    if (!f) {
      p.ignores++;
      return;
    }
    calculerMd5(f, e.md5, p.tampon);
    p.calcules++;
  }
    char ligne[fichiers::LONGUEUR_CHEMIN + 96];  // chemins déjà validés : pas de guillemet
    snprintf(ligne, sizeof(ligne), "%s{\"chemin\":\"%s\",\"taille\":%lu,\"md5\":\"%s\"}", p.nb++ ? "," : "", e.chemin,
             (unsigned long)e.taille, e.md5);
    p.json.ajouter(ligne);
    if (fichiers::ecrireLigne(e, ligne, sizeof(ligne))) p.nouveauCache.ajouter(ligne);
}

// LittleFS (page des téléphones : quelques fichiers)
void parcourir(Parcours& p, const char* dossier, int profondeur) {
  if (profondeur > 8) return;
  fs::File d = p.fs->open(dossier);
  if (!d || !d.isDirectory()) return;
  for (fs::File f = d.openNextFile(); f; f = d.openNextFile()) {
    const String chemin = f.path();
    if (fichiers::ignorer(f.name())) continue;
    if (!fichiers::cheminValide(chemin.c_str())) {
      p.ignores++;
      continue;
    }
    if (f.isDirectory()) {
      parcourir(p, chemin.c_str(), profondeur + 1);
      continue;
    }
    fichiers::Empreinte e;
    strlcpy(e.chemin, chemin.c_str(), sizeof(e.chemin));
    e.taille = (uint32_t)f.size();
    e.date = (uint32_t)f.getLastWrite();
    f.close();
    ajouterFichier(p, e);
  }
}

// Carte SD. complet = "0:/dossier" (modifié puis remis en place), debut = où commence le chemin de la carte
void parcourirSd(Parcours& p, char* complet, size_t debut, int profondeur) {
  if (profondeur > 8) return;
  FF_DIR d;
  if (f_opendir(&d, complet) != FR_OK) return;
  const size_t longueur = strlen(complet);
  FILINFO info;
  while (f_readdir(&d, &info) == FR_OK && info.fname[0]) {
    if (fichiers::ignorer(info.fname)) continue;
    const bool racine = complet[longueur - 1] == '/';
    if (longueur + strlen(info.fname) + 2 > debut + fichiers::LONGUEUR_CHEMIN) {
      p.ignores++;
      continue;
    }
    snprintf(complet + longueur, fichiers::LONGUEUR_CHEMIN + 4 - longueur, "%s%s", racine ? "" : "/", info.fname);
    const char* chemin = complet + debut;
    if (!fichiers::cheminValide(chemin)) {
      p.ignores++;
    } else if (info.fattrib & AM_DIR) {
      parcourirSd(p, complet, debut, profondeur + 1);
    } else {
      fichiers::Empreinte e;
      strlcpy(e.chemin, chemin, sizeof(e.chemin));
      e.taille = (uint32_t)info.fsize;
      e.date = ((uint32_t)info.fdate << 16) | info.ftime;
      ajouterFichier(p, e);
    }
    complet[longueur] = '\0';
  }
  f_closedir(&d);
}

void tacheListe(void*) {
  const uint32_t debut = millis();
  Parcours p;
  p.fs = systemeDe(liste.zone);
  p.verifier = liste.verifier;
  p.tampon = (uint8_t*)heap_caps_malloc(TAILLE_TAMPON, MALLOC_CAP_SPIRAM);
  String json;
  if (!p.fs || !p.tampon) {
    json = "{\"encours\":false,\"erreur\":\"zone absente\"}";
  } else {
    const size_t libreAvant = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    lireCache(p);  // une ligne par fichier ; les lignes ajoutées après un envoi l'emportent
    if (liste.zone == ZONE_SD) {
      char complet[fichiers::LONGUEUR_CHEMIN + 4];
      snprintf(complet, sizeof(complet), "%d:/", lecteurSd());
      if (lecteurSd() >= 0) parcourirSd(p, complet, 2, 0);
    } else {
      parcourir(p, "/", 0);
    }
    if (p.nouveauCache.ok && p.nouveauCache.d) {
      fs::File n = p.fs->open(CACHE, FILE_WRITE);
      if (n) {
        n.write((const uint8_t*)p.nouveauCache.d, p.nouveauCache.n);
        n.close();
      }
    }
    if (!p.json.ok) {
      json = "{\"encours\":false,\"erreur\":\"memoire\"}";
    } else {
      json.reserve(p.json.n + 40);  // > 4 Ko : en PSRAM
      json = "{\"encours\":false,\"fichiers\":[";
      if (p.json.d) json += p.json.d;
      json += "]}";
    }
    journal.printf("Envoi : liste de la zone %s, %lu fichier(s), %lu empreinte(s) calculee(s), %lu ignore(s), %lu ms, "
                   "cache %u ligne(s), memoire interne %u -> %u o (min %u o)\n",
                   liste.zone == ZONE_SD ? "sd" : "page", (unsigned long)p.nb, (unsigned long)p.calcules,
                   (unsigned long)p.ignores, (unsigned long)(millis() - debut), (unsigned)p.nbCache, (unsigned)libreAvant,
                   (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                   (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
  }
  free(p.tampon);
  free(p.cache);
  xSemaphoreTake(verrouListe, portMAX_DELAY);
  liste.json = json;
  liste.pret = true;
  liste.fin = millis();
  liste.encours = false;
  xSemaphoreGive(verrouListe);
  vTaskDelete(nullptr);
}

// ----- Envoi d'un fichier (tâche réseau, un à la fois) -----
struct Envoi {
  AsyncWebServerRequest* requete = nullptr;
  fs::FS* fs = nullptr;
  fs::File fichier;
  MD5Builder md5;
  char chemin[fichiers::LONGUEUR_CHEMIN + 1] = "";
  char provisoire[fichiers::LONGUEUR_CHEMIN + 5] = "";
  char md5Attendu[fichiers::LONGUEUR_MD5 + 1] = "";
  uint32_t debut = 0, dernier = 0;
  int code = 200;
  String reponse;
} envoi;

void abandonner() {
  if (envoi.fichier) envoi.fichier.close();
  if (envoi.fs && envoi.provisoire[0]) envoi.fs->remove(envoi.provisoire);
  envoi.requete = nullptr;
  envoi.provisoire[0] = '\0';
}

void echec(int code, const char* message) {
  envoi.code = code;
  envoi.reponse = message;
  if (envoi.fichier) envoi.fichier.close();
  if (envoi.fs && envoi.provisoire[0]) envoi.fs->remove(envoi.provisoire);
  envoi.provisoire[0] = '\0';
}

void surCorps(AsyncWebServerRequest* r, uint8_t* donnees, size_t taille, size_t index, size_t total) {
  if (index == 0) {
    // Envoi précédent bloqué (connexion perdue) depuis 30 s : abandonné
    if (envoi.requete && millis() - envoi.dernier > 30000) abandonner();
    if (envoi.requete || liste.encours) return;  // occupé : refusé dans surFinEnvoi
    Zone zone;
    fs::FS* fs = controler(r, zone);
    if (!fs) return;  // réponse déjà envoyée
    envoi.requete = r;
    envoi.fs = fs;
    envoi.code = 200;
    envoi.reponse = "";
    envoi.debut = envoi.dernier = millis();
    envoi.provisoire[0] = '\0';
    r->onDisconnect([r]() {
      if (envoi.requete == r) abandonner();
    });
    const String chemin = r->hasParam("chemin") ? r->getParam("chemin")->value() : String();
    const String md5 = r->hasParam("md5") ? r->getParam("md5")->value() : String();
    if (!fichiers::cheminValide(chemin.c_str())) return echec(400, "chemin refuse");
    if (md5.length() != fichiers::LONGUEUR_MD5) return echec(400, "md5 attendu");
    strlcpy(envoi.chemin, chemin.c_str(), sizeof(envoi.chemin));
    strlcpy(envoi.md5Attendu, md5.c_str(), sizeof(envoi.md5Attendu));
    snprintf(envoi.provisoire, sizeof(envoi.provisoire), "%s.tmp", envoi.chemin);
    creerDossiers(*fs, envoi.chemin);
    envoi.fichier = fs->open(envoi.provisoire, FILE_WRITE);
    if (!envoi.fichier) return echec(500, "ecriture impossible");
    envoi.md5.begin();
  }
  if (envoi.requete != r || envoi.code != 200) return;
  envoi.dernier = millis();
  if (envoi.fichier.write(donnees, taille) != taille) return echec(500, "ecriture incomplete (carte pleine ?)");
  envoi.md5.add(donnees, taille);
  if (index + taille < total) return;

  // Fin : vérification puis remplacement
  envoi.fichier.close();
  envoi.md5.calculate();
  char md5[fichiers::LONGUEUR_MD5 + 1];
  envoi.md5.getChars(md5);
  if (strcmp(md5, envoi.md5Attendu) != 0) return echec(422, "contenu abime pendant l'envoi (md5 different)");
  if (envoi.fs->exists(envoi.chemin)) envoi.fs->remove(envoi.chemin);
  if (!envoi.fs->rename(envoi.provisoire, envoi.chemin)) return echec(500, "renommage impossible");
  envoi.provisoire[0] = '\0';
  // Cache : ligne ajoutée (elle remplace l'ancienne à la prochaine liste)
  fichiers::Empreinte e;
  strlcpy(e.chemin, envoi.chemin, sizeof(e.chemin));
  strlcpy(e.md5, md5, sizeof(e.md5));
  bool infos = false;
  if (envoi.fs == &SD_MMC) {
    infos = infosSd(envoi.chemin, e.taille, e.date);  // même date que la liste de la SD
  } else {
    fs::File f = envoi.fs->open(envoi.chemin, FILE_READ);
    if (f) {
      e.taille = (uint32_t)f.size();
      e.date = (uint32_t)f.getLastWrite();
      f.close();
      infos = true;
    }
  }
  char ligne[fichiers::LONGUEUR_CHEMIN + 64];
  fs::File c = envoi.fs->open(CACHE, FILE_APPEND);
  if (c && infos && fichiers::ecrireLigne(e, ligne, sizeof(ligne))) c.print(ligne);
  if (c) c.close();
  const uint32_t duree = millis() - envoi.debut;
  journal.printf("Envoi : %s recu (%lu octets, %lu ms)\n", envoi.chemin, (unsigned long)total, (unsigned long)duree);
  envoi.reponse = "ok";
}

void surFinEnvoi(AsyncWebServerRequest* r) {
  if (envoi.requete != r) {
    // Pas de corps, ou refusé dès le début (réponse déjà envoyée par controler(), sinon ici)
    if (!r->isSent()) r->send(409, "text/plain; charset=utf-8", "occupe, ou fichier vide (refuse)");
    return;
  }
  envoi.requete = nullptr;
  r->send(envoi.code, "text/plain; charset=utf-8", envoi.reponse);
}
}  // namespace

void EnvoiFichiers::autoriser(bool oui) { autorise = oui; }

void EnvoiFichiers::demarrer(AsyncWebServer& serveur, const char* motDePasse) {
  motDePasseEnvoi = motDePasse ? motDePasse : "";
  if (motDePasseEnvoi.isEmpty()) return;
  verrouListe = xSemaphoreCreateMutex();

  serveur.on("/fichiers/liste", HTTP_GET, [](AsyncWebServerRequest* r) {
    Zone zone;
    if (!controler(r, zone)) return;
    xSemaphoreTake(verrouListe, portMAX_DELAY);
    String reponse;
    if (liste.encours) {
      reponse = "{\"encours\":true}";
    } else if (liste.pret && liste.zone == zone && millis() - liste.fin < FRAICHEUR_LISTE_MS) {
      reponse = liste.json;  // résultat lu une fois ; la demande suivante relance un calcul
      liste.pret = false;
      liste.json = "";
    } else if (envoi.requete) {
      xSemaphoreGive(verrouListe);
      r->send(409, "text/plain; charset=utf-8", "envoi en cours");
      return;
    } else {
      liste.zone = zone;
      liste.verifier = r->hasParam("verifier");
      liste.pret = false;
      liste.encours = true;
      if (xTaskCreatePinnedToCore(tacheListe, "liste", 8192, nullptr, 1, nullptr, 0) != pdPASS) liste.encours = false;
      reponse = liste.encours ? "{\"encours\":true}" : "{\"encours\":false,\"erreur\":\"tache impossible\"}";
    }
    xSemaphoreGive(verrouListe);
    r->send(200, "application/json", reponse);
  });
  serveur.on("/fichiers/envoi", HTTP_POST, surFinEnvoi, nullptr, surCorps);
  serveur.on("/fichiers/supprimer", HTTP_POST, [](AsyncWebServerRequest* r) {
    Zone zone;
    fs::FS* fs = controler(r, zone);
    if (!fs) return;
    if (envoi.requete || liste.encours) {
      r->send(409, "text/plain; charset=utf-8", "occupe");
      return;
    }
    const String chemin = r->hasParam("chemin") ? r->getParam("chemin")->value() : String();
    if (!fichiers::cheminValide(chemin.c_str())) {
      r->send(400, "text/plain; charset=utf-8", "chemin refuse");
      return;
    }
    const bool ok = fs->remove(chemin.c_str());
    journal.printf("Envoi : %s supprime : %s\n", chemin.c_str(), ok ? "ok" : "ECHEC");
    r->send(ok ? 200 : 404, "text/plain; charset=utf-8", ok ? "ok" : "absent");
  });
  journal.println("Envoi : fichiers de la SD et de la page modifiables depuis le Mac (tools/envoi_fichiers.py)");
}

}  // namespace noyau

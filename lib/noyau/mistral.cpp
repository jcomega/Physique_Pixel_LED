#include "mistral.h"

#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>

#include "journal.h"
#include "texte.h"
#include "wav.h"

namespace noyau {
namespace mistral {

namespace {
constexpr char URL_ECOUTE[] = "https://api.mistral.ai/v1/audio/transcriptions";
constexpr char URL_REPONSE[] = "https://api.mistral.ai/v1/chat/completions";
constexpr char MODELE_ECOUTE[] = "voxtral-mini-latest";
constexpr char MODELE_REPONSE[] = "mistral-small-latest";
constexpr char URL_VOIX[] = "https://api.mistral.ai/v1/audio/speech";
constexpr char MODELE_VOIX[] = "voxtral-mini-tts-latest";
constexpr char VOIX[] = "fr_marie_happy";
constexpr size_t SON_MAX = 30 * 48000 + 1024;        // voix : 30 s à 24 kHz
constexpr float CRETE_VOULUE = 29000, GAIN_MAX = 3;  // voix remontée sans saturer
constexpr uint32_t AVANCE_TRAMES = 7200;             // 0,3 s reçue avant de commencer à parler
constexpr char CONSIGNE[] =
    "Tu es l'assistant d'une table de jeu familiale ; Tu t'appelles PixelLED. "
    "Réponds en français, en 1 ou 2 phrases courtes et simples (200 caractères au plus), adaptées à toute la "
    "famille. "
    "Ta réponse sera lue à voix haute : pas de liste, pas de symboles, pas d'émoji. "
    "Tu n'as pas Internet ni l'heure : pour les nouvelles, la météo ou le programme télé, dis que tu ne sais "
    "pas, "
    "n'invente jamais.";
constexpr char LIMITE[] = "pixelled-7f3a91c2";  // séparateur du formulaire
constexpr uint32_t VOIX_MAX = 10 * 16000;       // échantillons
constexpr size_t REQUETE_MAX = VOIX_MAX * 2 + 1024;
constexpr size_t REPONSE_MAX = 8 * 1024;
constexpr size_t TEXTE_MAX = 600;
constexpr int ECHANGES = 10;  // gardés en mémoire
constexpr int DELAI_MS = 20000;

struct Echange {
  char question[TEXTE_MAX];
  char reponse[TEXTE_MAX];
};

volatile Etat etat_ = Etat::Libre;
volatile bool entendu_ = false;
volatile bool repondu_ = false;
volatile bool aFermer_ = false;
volatile uint32_t conversation_ = 0;  // change à chaque oublier()
char question_[TEXTE_MAX] = "";
char reponse_[TEXTE_MAX] = "";
char erreur_[22] = "";
char autorisation_[96] = "";

// PSRAM, alloués au premier appel et gardés
char* requete_ = nullptr;
char* recu_ = nullptr;
Echange* echanges_ = nullptr;
int nbEchanges_ = 0;
int16_t* voix_ = nullptr;
uint8_t* son_ = nullptr;  // réponse dite : jamais rendu (la tâche audio peut encore le lire)
// Voix en cours d'arrivée
formats::FluxBase64 flux_("audio_data");
bool fluxActif_ = false;
size_t octetsSon_ = 0;
size_t debutSon_ = 0;  // premier échantillon dans son_ (0 : en-tête pas encore lu)
uint32_t amplifies_ = 0;
float gain_ = GAIN_MAX;
volatile uint32_t trames_ = 0;  // échantillons prêts à être joués
volatile uint32_t frequenceSon_ = 0;
uint32_t echantillons_ = 0, frequence_ = 0;

esp_http_client_handle_t client_ = nullptr;  // connexion gardée ouverte
size_t nbRecus_ = 0;

// Les échantillons arrivés : lecture de l'en-tête WAV, puis volume remonté (sans jamais saturer)
void traiterSon(bool fin) {
  if (!debutSon_) {
    formats::InfoWav info;
    if (octetsSon_ < formats::ENTETE_WAV || !formats::analyserWav(son_, octetsSon_, info)) return;
    if (info.canaux != 1 || (info.debutDonnees & 1)) return;
    debutSon_ = info.debutDonnees;
    frequenceSon_ = info.frequence;
  }
  const uint32_t nb = (octetsSon_ - debutSon_) / 2;
  int16_t* ech = reinterpret_cast<int16_t*>(son_ + debutSon_);
  int crete = 1;
  for (uint32_t i = amplifies_; i < nb; i++) crete = max(crete, abs((int)ech[i]));
  gain_ = min(gain_, max(1.0f, CRETE_VOULUE / crete));  // ne remonte jamais en cours de phrase
  for (uint32_t i = amplifies_; i < nb; i++) ech[i] = (int16_t)(ech[i] * gain_);
  amplifies_ = nb;
  if (fin || nb >= AVANCE_TRAMES) trames_ = nb;
}

esp_err_t surEvenement(esp_http_client_event_t* e) {
  if (e->event_id != HTTP_EVENT_ON_DATA || !recu_) return ESP_OK;
  // Début de la réponse gardé (texte JSON, ou message d'erreur à écrire au journal)
  const size_t n = min((size_t)e->data_len, REPONSE_MAX - 1 - nbRecus_);
  memcpy(recu_ + nbRecus_, e->data, n);
  nbRecus_ += n;
  if (fluxActif_) {
    octetsSon_ = flux_.donner(static_cast<const char*>(e->data), e->data_len, son_, octetsSon_, SON_MAX);
    traiterSon(false);
  }
  return ESP_OK;
}

bool echec(const char* motif) {
  strlcpy(erreur_, motif, sizeof(erreur_));
  return false;
}

// POST de requete_ (taille octets) ; le début de la réponse est dans recu_
bool poster(const char* url, const char* type, size_t taille, const char* nom) {
  if (!client_) {
    esp_http_client_config_t config = {};
    config.url = url;
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = DELAI_MS;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.event_handler = surEvenement;
    config.buffer_size = 2048;
    config.buffer_size_tx = 1024;
    config.keep_alive_enable = true;
    client_ = esp_http_client_init(&config);
    if (!client_) return echec("MEMOIRE PLEINE");
  }
  esp_http_client_set_url(client_, url);
  esp_http_client_set_method(client_, HTTP_METHOD_POST);
  esp_http_client_set_header(client_, "Authorization", autorisation_);
  esp_http_client_set_header(client_, "Content-Type", type);
  esp_http_client_set_post_field(client_, requete_, taille);

  const uint32_t t0 = millis();
  esp_err_t retour = ESP_FAIL;
  // Deux essais : le serveur a pu fermer la connexion gardée depuis la dernière question
  for (int essai = 0; essai < 2 && retour != ESP_OK && octetsSon_ == 0; essai++) {
    nbRecus_ = 0;
    retour = esp_http_client_perform(client_);
    if (retour != ESP_OK) esp_http_client_close(client_);
  }
  recu_[nbRecus_] = '\0';
  if (retour != ESP_OK) return echec("PAS D'INTERNET");
  const int code = esp_http_client_get_status_code(client_);
  journal.printf("Mistral : %s %d en %lu ms\n", nom, code, (unsigned long)(millis() - t0));
  if (code != 200) {
    journal.printf("Mistral : %.200s\n", recu_);
    return echec(code == 401 ? "CLE REFUSEE" : "ERREUR MISTRAL");
  }
  return true;
}

bool ecouter() {
  int n = snprintf(requete_, 512,
                   "--%s\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n%s\r\n"
                   "--%s\r\nContent-Disposition: form-data; name=\"language\"\r\n\r\nfr\r\n"
                   "--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voix.wav\"\r\n"
                   "Content-Type: audio/wav\r\n\r\n",
                   LIMITE, MODELE_ECOUTE, LIMITE, LIMITE);
  const uint32_t octets = echantillons_ * 2;
  formats::ecrireEnteteWav(reinterpret_cast<uint8_t*>(requete_ + n), frequence_, 1, octets);
  n += formats::ENTETE_WAV;
  memcpy(requete_ + n, voix_, octets);
  n += octets;
  n += snprintf(requete_ + n, 64, "\r\n--%s--\r\n", LIMITE);

  char type[64];
  snprintf(type, sizeof(type), "multipart/form-data; boundary=%s", LIMITE);
  if (!poster(URL_ECOUTE, type, n, "ecoute")) return false;
  char texte[TEXTE_MAX];
  if (!formats::champTexte(recu_, "text", texte, sizeof(texte))) return echec("REPONSE ILLISIBLE");
  const char* debut = texte;
  while (*debut == ' ') debut++;
  if (!*debut) return echec("RIEN ENTENDU");
  strlcpy(question_, debut, sizeof(question_));
  entendu_ = true;
  return true;
}

bool repondre() {
  size_t n = 0;
  auto ajouter = [&](const char* s) { n += strlcpy(requete_ + n, s, REQUETE_MAX - n); };
  auto message = [&](const char* role, const char* texte) {
    ajouter("{\"role\":\"");
    ajouter(role);
    ajouter("\",\"content\":\"");
    n += formats::echapperJson(texte, requete_ + n, REQUETE_MAX - n);
    ajouter("\"}");
  };
  ajouter("{\"model\":\"");
  ajouter(MODELE_REPONSE);
  ajouter("\",\"max_tokens\":200,\"messages\":[");
  message("system", CONSIGNE);
  for (int i = 0; i < nbEchanges_; i++) {
    ajouter(",");
    message("user", echanges_[i].question);
    ajouter(",");
    message("assistant", echanges_[i].reponse);
  }
  ajouter(",");
  message("user", question_);
  ajouter("]}");
  if (!poster(URL_REPONSE, "application/json", n, "reponse")) return false;
  if (!formats::champTexte(recu_, "content", reponse_, sizeof(reponse_)) || !reponse_[0])
    return echec("REPONSE ILLISIBLE");
  repondu_ = true;
  return true;
}

// Voix de la réponse : WAV envoyé par morceaux (événements « audio_data » en base64)
bool dire() {
  size_t n = 0;
  auto ajouter = [&](const char* s) { n += strlcpy(requete_ + n, s, REQUETE_MAX - n); };
  ajouter("{\"model\":\"");
  ajouter(MODELE_VOIX);
  ajouter("\",\"voice_id\":\"");
  ajouter(VOIX);
  ajouter("\",\"response_format\":\"wav\",\"stream\":true,\"input\":\"");
  n += formats::echapperJson(reponse_, requete_ + n, REQUETE_MAX - n);
  ajouter("\"}");
  flux_.recommencer();
  fluxActif_ = true;
  const bool ok = poster(URL_VOIX, "application/json", n, "voix");
  fluxActif_ = false;
  if (octetsSon_ > 0) traiterSon(true);  // le reste, même si la liaison a lâché en route
  return ok && trames_ > 0;
}

void retenir() {
  if (nbEchanges_ == ECHANGES) {
    memmove(echanges_, echanges_ + 1, sizeof(Echange) * (ECHANGES - 1));
    nbEchanges_--;
  }
  strlcpy(echanges_[nbEchanges_].question, question_, TEXTE_MAX);
  strlcpy(echanges_[nbEchanges_].reponse, reponse_, TEXTE_MAX);
  nbEchanges_++;
}

void liberer() {
  if (client_) esp_http_client_cleanup(client_);
  client_ = nullptr;
  aFermer_ = false;
}

void tache(void*) {
  static uint32_t conversationGardee = 0;
  const uint32_t conversation = conversation_;
  if (conversation != conversationGardee) {
    nbEchanges_ = 0;
    conversationGardee = conversation;
  }
  const bool ok = ecouter() && repondre();
  if (ok && conversation == conversation_) retenir();
  if (ok && !dire()) journal.println("Mistral : pas de voix");  // le texte reste affiché
  if (aFermer_) liberer();
  etat_ = ok ? Etat::Fait : Etat::Echec;
  vTaskDelete(nullptr);
}

template <typename T>
bool reserver(T*& p, size_t octets) {
  if (!p) p = static_cast<T*>(heap_caps_malloc(octets, MALLOC_CAP_SPIRAM));
  return p != nullptr;
}
}  // namespace

bool demander(const char* cle, const int16_t* voix, uint32_t echantillons, uint32_t frequence) {
  if (etat_ == Etat::EnCours || !cle || !*cle || echantillons == 0 || echantillons > VOIX_MAX) return false;
  entendu_ = false;
  repondu_ = false;
  octetsSon_ = debutSon_ = 0;
  amplifies_ = 0;
  trames_ = 0;
  gain_ = GAIN_MAX;
  if (WiFi.status() != WL_CONNECTED) {
    strlcpy(erreur_, "PAS DE WI-FI", sizeof(erreur_));
    etat_ = Etat::Echec;
    return true;
  }
  if (!reserver(voix_, VOIX_MAX * 2) || !reserver(requete_, REQUETE_MAX) || !reserver(recu_, REPONSE_MAX) ||
      !reserver(echanges_, sizeof(Echange) * ECHANGES) || !reserver(son_, SON_MAX))
    return false;
  memcpy(voix_, voix, echantillons * 2);
  echantillons_ = echantillons;
  frequence_ = frequence;
  snprintf(autorisation_, sizeof(autorisation_), "Bearer %s", cle);
  aFermer_ = false;
  etat_ = Etat::EnCours;
  // Pile large pour la négociation chiffrée ; priorité basse : derrière le son et les entrées
  if (xTaskCreatePinnedToCore(tache, "mistral", 10240, nullptr, 1, nullptr, 0) == pdPASS) return true;
  etat_ = Etat::Libre;
  return false;
}

Etat etat() { return etat_; }
bool entendu() { return entendu_; }
bool repondu() { return repondu_; }
bool voix(Son& son) {
  const uint32_t trames = trames_;
  if (!trames) return false;
  son.donnees = reinterpret_cast<const int16_t*>(son_ + debutSon_);
  son.trames = trames;
  son.frequence = frequenceSon_;
  son.canaux = 1;
  return true;
}
uint32_t voixTrames() { return trames_; }
const char* question() { return question_; }
const char* reponse() { return reponse_; }
const char* erreur() { return erreur_; }
void oublier() { conversation_ = conversation_ + 1; }

void fermer() {
  if (etat_ == Etat::EnCours)
    aFermer_ = true;
  else
    liberer();
}

}  // namespace mistral
}  // namespace noyau

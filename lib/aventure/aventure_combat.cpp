// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_combat.h"

#include "aventure_boss.h"

#include <cmath>
#include <initializer_list>
#include <cstdlib>

#include "dessin_armes.h"
#include "aventure_dessin_lave.h"

namespace aventure {

using namespace pixelroad;

namespace {
constexpr float PI_F = 3.14159265f;
constexpr float APPARITION_MIN = 108, APPARITION_MAX = 125;  // px : hors de l'écran
constexpr uint32_t DEVANT = 80;          // % des arrivées devant un joueur qui roule (à 45° près) : il le croise
constexpr float DISPARITION = 145;       // px : semé, il abandonne et un autre arrive plus tard
constexpr float VITESSE_DEBUT = 34, VITESSE_FIN = 46;  // px/s (le joueur : 54 sur une route)
constexpr float AVANT_TIR_S = 1.5f;      // au moins, entre son entrée à l'écran et son premier tir
constexpr float RECHARGE_DEBUT = 4.2f, RECHARGE_FIN = 3.5f;  // s entre deux tirs, plus 0 à 0,8 s au hasard
constexpr int ERREUR_VISEE = 210;        // millièmes de radian au plus (12°)
constexpr float PORTEE_CHASSEUR = 150;   // px : caisse qu'il repère
constexpr float ANTICIPE_S = 1.2f;       // vise au plus où le joueur sera dans 1,2 s (pour rouler, pas pour tirer)
constexpr float VUE_GARDIEN = 72, OUBLI_GARDIEN = 105;  // px : attaque, puis retourne à son poste
constexpr float LAISSE = 32;                            // px autour de sa ronde
constexpr float SOMMEIL_GARDIEN = 150;                  // px : ne bouge pas (décor pas encore connu)
constexpr float PRES = 42, LOIN = 62;     // px : distance de tir gardée ; à l'écran (64 px)
constexpr float ECART_TANKS = 9.5f;       // px entre deux tanks
constexpr float ROTATION_ENNEMI = 2.2f;   // rad/s
constexpr float TOUCHE_PX = 6;            // obus sur un tank
constexpr float DUREE_VOL_S = 1.1f;
constexpr uint16_t CYAN = 0x5F3F;
constexpr float CAISSE_MIN = 55, CAISSE_MAX = 110;  // px : distance au joueur
constexpr uint32_t CAISSE_RISQUE = 40;              // % des essais qui veulent de la lave à côté

float entre(float a, float b, float t) { return a + (b - a) * t; }
float ecartAngle(float a) { return remainderf(a, 2 * PI_F); }
float capVers(float dx, float dy) { return atan2f(dx, -dy); }
bool gros(const Ennemi& e) { return e.chef || e.genre == Genre::GROS; }
float enPlus(const Ennemi& e) { return gros(e) ? RAYON_CHEF_EN_PLUS : e.champ > 0 ? CHAMP_EN_PLUS : e.genre == Genre::BLINDE ? RAYON_BLINDE_EN_PLUS : 0; }

// Selon le genre : vies, part de la vitesse, rad/s, px gardés avec le joueur (à l'arrêt), px où il recule, taille
struct Reglage {
  int8_t vies;
  float vitesse, rotation, pres, recule, echelle;
};
constexpr Reglage REGLAGES[NB_GENRES] = {{VIES_ENNEMI, 1, ROTATION_ENNEMI, PRES, 24, 1},
                                         {1, 1.5f, 4, 0, 0, 0.8f},
                                         {VIES_ENNEMI, 0.55f, 0.6f, PRES, 0, 1.3f},
                                         {1, 1.35f, 3, 0, 0, 0.9f},
                                         {VIES_ENNEMI, 0.9f, ROTATION_ENNEMI, 58, 36, 1},
                                         {VIES_GROS, VITESSE_CHEF, ROTATION_ENNEMI, PRES, 24, 1.6f}};
const Reglage& reglage(const Ennemi& e) { return REGLAGES[(int)e.genre]; }
constexpr float TOUR_ECLAIREUR = 38;      // px : rayon de son cercle autour du joueur
constexpr float CONTACT_KAMIKAZE = 12.5f;  // px : il explose
constexpr float COS_BLINDAGE = 0.64f;     // l'avant : 50° de chaque côté
}  // namespace

const char* nomGenre(Genre g) {
  static const char* const NOMS[NB_GENRES] = {"TANK", "ECLAIREUR", "BLINDE", "KAMIKAZE", "TIREUR", "GROS TANK"};
  return NOMS[(int)g];
}

uint32_t Combat::hasard(uint32_t n) {
  etat_ ^= etat_ << 13;
  etat_ ^= etat_ >> 17;
  etat_ ^= etat_ << 5;
  return etat_ % n;
}

void Combat::commencer(uint32_t graine) {
  *this = Combat();
  etat_ = graine * 2246822519u ^ 0x9E3779B9u;
  if (etat_ == 0) etat_ = 1;
}

int Combat::nbEnnemis() const {
  int n = 0;
  for (const auto& e : ennemis_) n += e.actif;
  return n;
}

void Combat::ajouterEnnemi(float x, float y, float angle, Genre genre) {
  for (auto& e : ennemis_) {
    if (e.actif) continue;
    e = Ennemi();
    e.actif = true;
    e.genre = genre;
    e.vies = reglage(e).vies;
    e.tank.x = x;
    e.tank.y = y;
    e.tank.angle = e.cap = angle;
    e.recharge = AVANT_TIR_S;
    e.mine = 3 + hasard(3);
    return;
  }
}

bool Combat::chefVivant() const {
  for (const auto& e : ennemis_)
    if (e.actif && e.chef) return true;
  return false;
}

int Combat::nbGardiens() const {
  int n = 0;
  for (const auto& e : ennemis_) n += e.actif && e.gardien;
  return n;
}

uint8_t Combat::retirerGardiens() {
  uint8_t restants = 0;
  for (auto& e : ennemis_)
    if (e.actif && e.gardien) {
      restants |= 1 << e.numero;
      e.actif = false;
    }
  return restants;
}

void Combat::ajouterGardien(int numero, float x0, float y0, float x1, float y1, Genre genre) {
  for (auto& e : ennemis_) {
    if (e.actif) continue;
    ajouterEnnemi(x0, y0, capVers(x1 - x0, y1 - y0), genre);  // prend cette place, la première libre
    e.horaire = numero & 1;
    if (genre == Genre::BLINDE && hasard(2)) e.champ = COUPS_CHAMP;
    e.gardien = true;
    e.numero = numero;
    e.versRonde = 1;
    e.rx[0] = x0;
    e.ry[0] = y0;
    e.rx[1] = x1;
    e.ry[1] = y1;
    return;
  }
}

void Combat::ajouterChef(float x0, float y0, float x1, float y1) {
  for (auto& e : ennemis_) {
    if (e.actif) continue;
    ajouterGardien(7, x0, y0, x1, y1);  // prend cette place, la première libre
    e.chef = true;
    e.vies = VIES_CHEF;
    return;
  }
}

void Combat::ajouterTour(int numero, float x, float y) {
  tours_[numero] = {x, y, AVANT_TIR_S * (1 + numero), 0, 0, VIES_TOUR, true};  // pas toutes en même temps
}

uint8_t Combat::retirerTours() {
  uint8_t debout = 0;
  for (int k = 0; k < MAX_TOURS; k++) {
    if (tours_[k].active && tours_[k].vies > 0) debout |= 1 << k;
    tours_[k].active = false;
  }
  return debout;
}

int Combat::nbTours() const {
  int n = 0;
  for (const auto& t : tours_) n += t.active && t.vies > 0;
  return n;
}

// Tire vers le joueur s'il est à portée et que rien n'arrête l'obus : jamais à travers ses propres remparts
void Combat::actualiserTours(float dt, const Decor& decor, const Lave& lave, const Voiture& j) {
  for (auto& t : tours_) {
    if (!t.active || t.vies <= 0) continue;
    t.touche = fmaxf(0, t.touche - dt);
    const float dx = j.x - t.x, dy = j.y - t.y, d = hypotf(dx, dy);
    if (d > PORTEE_TOUR || d < 1) {
      t.recharge = fmaxf(t.recharge, AVANT_TIR_S);
      continue;
    }
    t.angle = capVers(dx, dy);
    if ((t.recharge -= dt) > 0) continue;
    Voiture v;
    v.angle = t.angle + ((int)hasard(2 * ERREUR_VISEE + 1) - ERREUR_VISEE) / 1000.0f;
    const float bord = DEMI_TOUR_PX * 1.4142136f - 5;  // l'obus part 6 px plus loin : juste hors de la tour
    v.x = t.x + sinf(v.angle) * bord;
    v.y = t.y - cosf(v.angle) * bord;
    if (decor.arreteObus(v.x + sinf(v.angle) * 6, v.y - cosf(v.angle) * 6, lave)) continue;
    if (lancer(v, VITESSE_OBUS_ENNEMI, true)) evenements_ |= EVT_TIR_ENNEMI;
    t.recharge = RECHARGE_TOUR_S + hasard(800) / 1000.0f;
  }
}

bool Combat::toucherTour(float x, float y, bool mega) {
  for (auto& t : tours_) {
    if (!t.active || t.vies <= 0 || fabsf(x - t.x) > DEMI_TOUR_PX + 1 || fabsf(y - t.y) > DEMI_TOUR_PX + 1) continue;
    t.touche = 0.4f;
    t.vies = mega ? 0 : t.vies - 1;
    if (t.vies > 0) {
      evenements_ |= EVT_TOUCHE;
      return true;
    }
    evenements_ |= EVT_DETRUIT | EVT_TOUR;
    exploser(t.x, t.y, TRACE_MINE);
    for (int k = 0; k < 4; k++) exploser(t.x + 8 * cosf(k * PI_F / 2), t.y + 8 * sinf(k * PI_F / 2), TRACE_MINE);
    return true;
  }
  return false;
}

bool Combat::ajouterSentinelle(float x, float y, float angle) {
  for (auto& e : ennemis_) {
    if (e.actif) continue;
    ajouterEnnemi(x, y, angle);  // prend cette place, la première libre
    e.sentinelle = e.fixe = true;
    return true;
  }
  return false;
}

void Combat::retirerSentinelle() {
  for (auto& e : ennemis_)
    if (e.fixe) e.actif = e.fixe = false;
}

void Combat::libererSentinelle() {
  for (auto& e : ennemis_) e.fixe = false;
}

bool Combat::sentinelle() const {
  for (const auto& e : ennemis_)
    if (e.actif && e.fixe) return true;
  return false;
}

void Combat::poserCoeur(float x, float y) {
  for (auto& c : coeurs_)
    if (!c.actif) {
      c = {x, y, 0, true, false};
      return;
    }
}

void Combat::poserCaisse(float x, float y, bool doree) {
  for (auto& c : caisses_)
    if (!c.actif) {
      c = {x, y, 0, true, doree};
      return;
    }
}

int Combat::nbCaisses() const {
  int n = 0;
  for (const auto& c : caisses_) n += c.actif;
  return n;
}

bool Combat::caisse(int k, float& x, float& y) const {
  x = caisses_[k].x;
  y = caisses_[k].y;
  return caisses_[k].actif;
}

void Combat::placerCaisse(Decor& decor, const Lave& lave, const Voiture& j) {
  auto chaud = [&](float x, float y) { return lave.etat(Lave::caseDe(x), Lave::caseDe(y)) >= Lave::ANNONCEE; };
  const bool risque = hasard(100) < CAISSE_RISQUE, roule = hypotf(j.vx, j.vy) > 20;
  for (int essais = 0; essais < 4; essais++) {
    float a = hasard(6283) / 1000.0f;
    if (roule) a = atan2f(j.vy, j.vx) + ((int)hasard(2001) - 1000) / 1000.0f;  // plutôt devant
    const float d = CAISSE_MIN + hasard((uint32_t)(CAISSE_MAX - CAISSE_MIN));
    const float x = j.x + d * cosf(a), y = j.y + d * sinf(a);
    if (chaud(x, y) || !decor.connu(x, y) || !decor.libre(x, y, lave)) continue;
    if (risque && !chaud(x - 18, y) && !chaud(x + 18, y) && !chaud(x, y - 18) && !chaud(x, y + 18)) continue;
    poserCaisse(x, y);
    avantCaisse_ = ENTRE_CAISSES_S;
    return;
  }
}

// Au hasard, mais surtout ce qui manque
Contenu Combat::tirerContenu(int vies) {
  if (!mega_ && !rafale_) {
    const uint32_t s = hasard(100);
    if (s < CHANCE_MEGA) return Contenu::MEGA;
    if (s < CHANCE_MEGA + CHANCE_RAFALE) return Contenu::RAFALE;
  }
  const uint32_t coeur = vies <= 2 ? 50 : vies < limites_.vies ? 25 : 0;
  uint32_t h = hasard(100);
  if (h < coeur) return Contenu::COEUR;
  if (h >= 90) return Contenu::RECHARGE;
  const uint32_t obus = 1 + 3 * (limites_.obus - obus_), mines = 1 + 2 * (limites_.mines - mines_);
  return hasard(obus + mines) < obus ? Contenu::OBUS : Contenu::MINES;
}

void Combat::ouvrir(Contenu c, int vies) {
  const bool plein = obus_ >= limites_.obus && mines_ >= limites_.mines;
  const bool speciale = c == Contenu::MEGA || c == Contenu::RAFALE;
  if ((c == Contenu::COEUR && vies >= limites_.vies) || (speciale && (mega_ || rafale_))) c = Contenu::OBUS;
  if (c != Contenu::COEUR && c != Contenu::MEGA && c != Contenu::RAFALE && c != Contenu::SUPER && plein) c = vies < limites_.vies ? Contenu::COEUR : Contenu::POINTS;
  if (c == Contenu::OBUS && obus_ >= limites_.obus) c = Contenu::MINES;
  else if (c == Contenu::MINES && mines_ >= limites_.mines) c = Contenu::OBUS;
  auto ajouter = [](int& n, int plus, int max) { n = n + plus > max ? max : n + plus; };
  switch (c) {
    case Contenu::OBUS: ajouter(obus_, CAISSE_OBUS, limites_.obus); break;
    case Contenu::MINES: ajouter(mines_, CAISSE_MINES, limites_.mines); break;
    case Contenu::RECHARGE:
      obus_ = limites_.obus;
      mines_ = limites_.mines;
      break;
    case Contenu::COEUR: evenements_ |= EVT_COEUR; break;
    case Contenu::POINTS: points_ += CAISSE_POINTS; break;
    case Contenu::MEGA: mega_ = true; break;
    case Contenu::RAFALE: rafale_ = true; break;
    case Contenu::SUPER:
      obus_ = limites_.obus;
      mines_ = limites_.mines;
      evenements_ |= EVT_COEUR;
      if (!mega_ && !rafale_) (hasard(2) ? mega_ : rafale_) = true;
      break;
  }
  contenu_ = c;
  evenements_ |= EVT_CAISSE;
}

bool Combat::lancer(const Voiture& v, float vitesse, bool ennemi, bool mega) {
  for (auto& o : tirs_) {
    if (o.actif) continue;
    const float fx = sinf(v.angle), fy = -cosf(v.angle);
    o = {v.x + fx * 6, v.y + fy * 6, fx * vitesse, fy * vitesse, 0, ennemi, true, mega};
    return true;
  }
  return false;
}

void Combat::tirerBoss(float x, float y, float angle, float vitesse) {
  Voiture v;
  v.x = x;
  v.y = y;
  v.angle = angle;
  if (lancer(v, vitesse, true)) evenements_ |= EVT_TIR_ENNEMI;
}

bool Combat::tirer(const Voiture& joueur) {
  if (enRafale()) return false;
  if (rafale_ && recharge_ <= 0) {  // les coups partent dans actualiser()
    rafale_ = false;
    coupsRafale_ = COUPS_RAFALE;
    avantCoup_ = 0;
    return true;
  }
  if ((obus_ <= 0 && !mega_) || recharge_ > 0 || !lancer(joueur, arenecombat::VITESSE_OBUS, false, mega_)) return false;
  if (mega_) mega_ = false;
  else obus_--;
  recharge_ = arenecombat::RECHARGE_CANON_S;
  return true;
}

bool Combat::poser(const Voiture& v, Decor& decor, const Lave& lave) {
  if (mines_ <= 0 || rechargeMine_ > 0) return false;
  for (auto& m : posees_) {
    if (m.active) continue;
    float d = 10;  // derrière le tank, sinon dessous
    if (!decor.libre(v.x - sinf(v.angle) * d, v.y + cosf(v.angle) * d, lave)) d = 0;
    m = {v.x - sinf(v.angle) * d, v.y + cosf(v.angle) * d, 0, false, true};
    mines_--;
    rechargeMine_ = arenecombat::RECHARGE_MINE_S;
    return true;
  }
  return false;
}

void Combat::freiner(int k) {
  Ennemi& e = ennemis_[k];
  if (e.ralenti <= 0) {
    e.vitesse *= ARBRE_RALENTIT;
    e.tank.vx *= ARBRE_RALENTIT;
    e.tank.vy *= ARBRE_RALENTIT;
  }
  e.ralenti = RALENTI_ARBRE_S;
}

bool Combat::miner(float x, float y) {
  int deja = 0;
  Mine* place = nullptr;
  for (auto& m : posees_) {
    deja += m.active && m.ennemi;
    if (!m.active) place = &m;
  }
  if (!place || deja >= MINES_PONTS) return false;
  *place = {x, y, 0, true, true};
  minesEnnemies_++;
  return true;
}

void Combat::exploser(float x, float y, int rayonTrace) {
  Explosion* place = &explosions_[0];
  for (auto& e : explosions_) {
    if (!e.active) {
      place = &e;
      break;
    }
    if (e.age > place->age) place = &e;
  }
  *place = {x, y, 0, true, (uint8_t)rayonTrace, false};
}

void Combat::ricocher(float x, float y) {
  evenements_ |= EVT_RICOCHET;
  for (auto& e : explosions_)
    if (!e.active) {
      e = {x, y, 0, true, 0, true};
      return;
    }
}

void Combat::souffler(float x, float y, int joueurVies) {
  evenements_ |= EVT_MINE;
  exploser(x, y, TRACE_MINE);
  if (hypotf(x - xJoueur_, y - yJoueur_) < RAYON_KAMIKAZE) souffle_ = true;
  for (auto& e : ennemis_)
    if (e.actif && hypotf(x - e.tank.x, y - e.tank.y) < RAYON_KAMIKAZE) {
      e.chef ? blesser(e, joueurVies) : frapper(e, joueurVies);
    }
}

bool Combat::gene(float x, float y, float nx, float ny) const {
  for (const auto& e : ennemis_) {
    if (!e.actif) continue;
    const float d = hypotf(nx - e.tank.x, ny - e.tank.y);
    if (d < ECART_TANKS + enPlus(e) && d < hypotf(x - e.tank.x, y - e.tank.y)) return true;
  }
  return false;
}

bool Combat::enPaix(float x, float y) const {
  const float dx = x - xPaix_, dy = y - yPaix_;
  return dx * dx + dy * dy < rPaix_ * rPaix_;
}

bool Combat::interdit(const Ennemi& e, float x, float y) const {
  if (enPaix(x, y)) return true;
  if (!e.gardien) {
    const float dx = x - xZone_, dy = y - yZone_;
    return dx * dx + dy * dy < rZone_ * rZone_;
  }
  return false;
}

bool Combat::degage(float x, float y) const {
  for (const auto& e : ennemis_)
    if (e.actif && hypotf(x - e.tank.x, y - e.tank.y) < 30) return false;
  for (const auto& m : posees_)
    if (m.active && m.ennemi && hypotf(x - m.x, y - m.y) < 14) return false;
  return true;
}

// Détruit d'un coup (le chef et le gros : 3 vies), ou fait seulement éclater un champ de force
void Combat::frapper(Ennemi& e, int joueurVies) {
  if (e.champ > 0) e.champ = 1;
  else e.vies = gros(e) ? (e.vies > 2 ? e.vies - 2 : 1) : 1;
  blesser(e, joueurVies);
}

void Combat::blesser(Ennemi& e, int joueurVies) {
  if (e.champ > 0) {
    evenements_ |= --e.champ ? EVT_RICOCHET : EVT_TOUCHE;
    return;
  }
  e.touche = 0.4f;
  if (--e.vies > 0) {
    evenements_ |= EVT_TOUCHE;
    return;
  }
  e.actif = false;
  detruits_++;
  if (e.chef) {  // il explose en grand
    evenements_ |= EVT_CHEF;
    for (int k = 0; k < 6; k++) exploser(e.tank.x + 9 * cosf(k * PI_F / 3), e.tank.y + 9 * sinf(k * PI_F / 3), TRACE_MINE);
  }
  evenements_ |= EVT_DETRUIT;
  exploser(e.tank.x, e.tank.y, TRACE_DETRUIT);
  exploser(e.tank.x - 4, e.tank.y + 3, TRACE_OBUS);
  if (butin_) butin_->lacher(e.tank.x + 8, e.tank.y);  // à côté du cœur éventuel
  if (butin_ && e.genre == Genre::BLINDE) butin_->lacher(e.tank.x - 8, e.tank.y);  // il en vaut deux
  if (e.genre == Genre::KAMIKAZE) souffler(e.tank.x, e.tank.y, joueurVies);
  // La caisse volée, sinon parfois un cœur : plus souvent quand le joueur va mal
  if (e.voleur) poserCaisse(e.tank.x, e.tank.y, true);
  else if (hasard(100) < (joueurVies <= 2 ? 60u : 30u)) poserCoeur(e.tank.x, e.tank.y);
}

bool Combat::toucherPolice(float x, float y, float rayon) {
  bool touchee = false;
  for (int k = 0; police_ && k < MAX_POLICE; k++) {
    const Patrouille& p = police_->patrouille(k);
    if (!p.active || hypotf(x - p.x, y - p.y) >= rayon) continue;
    exploser(p.x, p.y, TRACE_DETRUIT);
    police_->detruire(k);
    detruits_++;
    evenements_ |= EVT_DETRUIT;
    touchee = true;
  }
  return touchee;
}

void Combat::exploserMega(float x, float y, int joueurVies) {
  evenements_ |= EVT_MEGA;
  for (auto& e : ennemis_)
    if (e.actif && hypotf(x - e.tank.x, y - e.tank.y) < RAYON_MEGA) {
      frapper(e, joueurVies);
    }
  toucherPolice(x, y, RAYON_MEGA);
  if (boss_ && boss_->exploser(x, y, RAYON_MEGA)) evenements_ |= EVT_TOUCHE;
  exploser(x, y, TRACE_MINE);
  for (int k = 0; k < 6; k++) {
    const float a = k * PI_F / 3;
    exploser(x + 11 * cosf(a), y + 11 * sinf(a), TRACE_OBUS);
  }
}

// Le numéro du nouvel ennemi, -1 : aucun
int Combat::apparaitre(const Monde& monde, Decor& decor, const Lave& lave, const Voiture& j) {
  const bool roule = hypotf(j.vx, j.vy) > 20;
  for (int essais = 0; essais < 4; essais++) {
    float a = hasard(6283) / 1000.0f;
    if (roule && hasard(100) < DEVANT) a = atan2f(j.vy, j.vx) + ((int)hasard(1571) - 785) / 1000.0f;
    const float d = APPARITION_MIN + hasard((uint32_t)(APPARITION_MAX - APPARITION_MIN));
    const float x = j.x + d * cosf(a), y = j.y + d * sinf(a);
    if (lave.etat(Lave::caseDe(x), Lave::caseDe(y)) >= Lave::ANNONCEE || interdit(Ennemi(), x, y) || !decor.connu(x, y) ||
        !decor.libre(x, y, lave))
      continue;
    bool deja = false;
    for (const auto& e : ennemis_) deja |= e.actif && e.chasseur;
    int place = 0;
    while (place < MAX_ENNEMIS && ennemis_[place].actif) place++;
    if (place == MAX_ENNEMIS) return -1;
    Genre genre = Genre::TANK;
    if (niveau_ > 0 && hasard(100) < CHANCE_GENRE) {
      genre = (Genre)(1 + hasard(niveau_));
      for (const auto& e : ennemis_)
        if (e.actif && e.genre == genre) genre = Genre::TANK;
    }
    ajouterEnnemi(x, y, capVers(j.x - x, j.y - y), genre);
    if (genre == Genre::BLINDE && hasard(2)) ennemis_[place].champ = COUPS_CHAMP;
    ennemis_[place].horaire = genre == Genre::ECLAIREUR && hasard(2);
    ennemis_[place].chasseur = genre == Genre::TANK && !deja && hasard(100) < CHANCE_CHASSEUR;
    return place;
  }
  return -1;
}

bool Combat::caisseProche(const Ennemi& e, float& x, float& y) const {
  float meilleur = PORTEE_CHASSEUR;
  for (const auto& c : caisses_) {
    const float d = hypotf(c.x - e.tank.x, c.y - e.tank.y);
    if (!c.actif || d >= meilleur) continue;
    meilleur = d;
    x = c.x;
    y = c.y;
  }
  return meilleur < PORTEE_CHASSEUR;
}

// Choisit où aller : parmi 12 directions, la plus dégagée (eau, lave) qui rapproche du joueur ; assez
// près et le voyant, s'arrête pour viser
void Combat::decider(Ennemi& e, const Monde& monde, const Decor& decor, const Lave& lave, const Voiture& j) {
  const float dx = j.x - e.tank.x, dy = j.y - e.tank.y, distance = hypotf(dx, dy);
  auto chaud = [&](float x, float y) { return lave.etat(Lave::caseDe(x), Lave::caseDe(y)) >= Lave::ANNONCEE; };
  const bool brule = chaud(e.tank.x, e.tank.y);
  bool vue = fabsf(dx) < LOIN && fabsf(dy) < LOIN;
  for (float d = 8; d < distance && vue; d += 4)
    vue = !decor.arreteObus(e.tank.x + dx * d / distance, e.tank.y + dy * d / distance, lave);
  if (e.fixe) {
    e.vise = vue && distance < LOIN;
    if (e.vise) e.cap = capVers(dx, dy);
    return;
  }
  float bx = 0, by = 0;
  bool chasse = e.chasseur && caisseProche(e, bx, by);  // va en (bx, by) au lieu de s'occuper du joueur
  if (e.gardien) {
    e.alerte = poursuite_ || e.touche > 0 || distance < (e.alerte ? OUBLI_GARDIEN : VUE_GARDIEN);
    const float mx = (e.rx[0] + e.rx[1]) / 2, my = (e.ry[0] + e.ry[1]) / 2;
    const bool tropLoin = !poursuite_ && hypotf(e.tank.x - mx, e.tank.y - my) > LAISSE;
    if (!e.alerte || (tropLoin && !vue)) {
      if (hypotf(e.tank.x - e.rx[e.versRonde], e.tank.y - e.ry[e.versRonde]) < 6) e.versRonde ^= 1;
      bx = e.rx[e.versRonde];
      by = e.ry[e.versRonde];
      chasse = true;
    }
  }
  e.vise = vue && distance < LOIN && !brule && !chasse;
  const Reglage& r = reglage(e);
  if (e.vise && distance > r.recule && r.pres > 0) {
    e.cap = capVers(dx, dy);
    if (distance <= r.pres) return;
  }
  // Trop près : s'écarte ; sinon se rapproche, en lui coupant la route
  const float avance = fminf(ANTICIPE_S, distance / VITESSE_FIN);
  // Éclaireur : tourne autour du joueur, en s'en rapprochant ou en s'en écartant
  const float biais = PI_F / 2 + fmaxf(-0.8f, fminf(0.8f, (TOUR_ECLAIREUR - distance) * 0.05f));
  const float voulu = chasse ? capVers(bx - e.tank.x, by - e.tank.y) : e.genre == Genre::ECLAIREUR && distance < LOIN ? capVers(dx, dy) + (e.horaire ? biais : -biais) : distance < r.recule ? capVers(-dx, -dy) : capVers(dx + j.vx * avance, dy + j.vy * avance);
  float meilleur = -1e9f;
  for (int k = 0; k < 12; k++) {
    const float a = voulu + k * PI_F / 6, ux = sinf(a), uy = -cosf(a);
    float d = 6;
    for (; d <= 38; d += 8) {
      const float x = e.tank.x + ux * d, y = e.tank.y + uy * d;
      if (chaud(x, y) != brule ? !brule : (brule && d > 24)) break;  // en feu : la sortie la plus proche
      if (decor.sol(x, y) == Sol::EAU || decor.arreteObus(x, y, lave)) break;
      if (brule && !chaud(x, y)) {
        d = 60 - d;  // sortie trouvée : d'autant mieux qu'elle est proche
        break;
      }
    }
    const float note = d + 16 * cosf(a - voulu) + 5 * cosf(a - e.cap) + hasard(60) / 10.0f;
    if (note > meilleur) {
      meilleur = note;
      e.cap = ecartAngle(a);
    }
  }
}

void Combat::conduire(Ennemi& e, float dt, const Monde& monde, Decor& decor, const Lave& lave, const Voiture& j, float t) {
  const Reglage& r = reglage(e);
  const bool fige = e.visee > 0 && e.visee < VISEE_FIGEE_S;  // le tireur ne suit plus le joueur
  const float ecart = fige ? 0 : ecartAngle(e.cap - e.tank.angle), tour = r.rotation * dt;
  e.tank.angle = ecartAngle(e.tank.angle + fmaxf(-tour, fminf(tour, ecart)));
  const float distance = hypotf(j.x - e.tank.x, j.y - e.tank.y);
  const bool brule = lave.brule(e.tank.x, e.tank.y);
  bool arret = e.fixe || e.visee > 0 || (e.vise && distance <= r.pres && distance > r.recule);
  if (e.gardien && e.vise && !poursuite_ && r.pres > 0) {  // tire sans s'éloigner de sa ronde (éclaireur et kamikaze : libres)
    const float mx = (e.rx[0] + e.rx[1]) / 2, my = (e.ry[0] + e.ry[1]) / 2;
    arret |= hypotf(e.tank.x - mx, e.tank.y - my) > LAISSE;
  }
  const float voulue = arret || fabsf(ecart) > 0.9f ? 0 : entre(VITESSE_DEBUT, VITESSE_FIN, t) * (brule ? 0.6f : 1) * (e.gardien && !e.alerte ? 0.5f : 1) * (e.chef ? VITESSE_CHEF : 1) * r.vitesse;
  const float dv = 90 * dt;
  e.ralenti = fmaxf(0, e.ralenti - dt);
  const float gardee = e.ralenti > 0 ? ARBRE_RALENTIT : 1;
  e.vitesse += fmaxf(-dv, fminf(dv, voulue * gardee - e.vitesse));
  e.tank.vx = e.vitesse * sinf(e.tank.angle);
  e.tank.vy = -e.vitesse * cosf(e.tank.angle);
  const float nx = e.tank.x + e.tank.vx * dt, ny = e.tank.y + e.tank.vy * dt;
  auto passe = [&](float x, float y) {
    if (interdit(e, x, y) || !decor.connu(x, y) || !decor.libre(x, y, lave, true)) return false;
    if (e.gardien && !poursuite_ && !brule && lave.brule(x, y)) return false;  // reste dans le parcours
    auto tropPres = [&](const Voiture& v) {
      const float d = hypotf(x - v.x, y - v.y);
      return d < ECART_TANKS && d < hypotf(e.tank.x - v.x, e.tank.y - v.y);
    };
    if (tropPres(j)) return false;
    for (const auto& o : ennemis_)
      if (o.actif && &o != &e && tropPres(o.tank)) return false;
    return true;
  };
  if (e.vitesse > 0.5f) {
    if (passe(nx, ny)) {
      e.tank.x = nx;
      e.tank.y = ny;
    } else if (passe(nx, e.tank.y)) {
      e.tank.x = nx;
    } else if (passe(e.tank.x, ny)) {
      e.tank.y = ny;
    } else {
      e.vitesse = 0;
    }
  }
  e.distance = fmodf(e.distance + e.vitesse * dt, 1000);
  if (e.genre == Genre::KAMIKAZE) return;  // ni tir ni mine
  if (e.visee > 0) {  // tireur : le trait suit le joueur, se fige, puis l'obus part tout droit
    if (e.visee >= VISEE_FIGEE_S) {
      e.cap = capVers(j.x - e.tank.x, j.y - e.tank.y);
      e.portee = distance;
    }
    if ((e.visee -= dt) > 0) return;
    e.visee = 0;
    if (lancer(e.tank, VITESSE_OBUS_TIREUR, true)) evenements_ |= EVT_TIR_ENNEMI;
    e.recharge = RECHARGE_FIN + hasard(800) / 1000.0f;
    return;
  }
  // Tir, un peu imprécis
  if (fabsf(j.x - e.tank.x) > 64 || fabsf(j.y - e.tank.y) > 64) e.recharge = fmaxf(e.recharge, AVANT_TIR_S);
  else e.recharge -= dt;
  const float vers = capVers(j.x - e.tank.x, j.y - e.tank.y);
  const bool eclaireur = e.genre == Genre::ECLAIREUR;  // tire sans se tourner, deux fois moins souvent
  if (e.vise && e.recharge <= 0 && distance < LOIN && (eclaireur || fabsf(ecartAngle(vers - e.tank.angle)) < 0.15f)) {
    if (e.genre == Genre::TIREUR) {
      e.visee = VISEE_S;
      e.portee = distance;
      return;
    }
    Voiture v = e.tank;
    if (eclaireur) v.angle = vers;
    v.angle += ((int)hasard(2 * ERREUR_VISEE + 1) - ERREUR_VISEE) / 1000.0f;
    if (lancer(v, VITESSE_OBUS_ENNEMI, true)) evenements_ |= EVT_TIR_ENNEMI;
    if (gros(e)) {
      for (float cote : {-ECART_TIRS_CHEF, ECART_TIRS_CHEF}) {
        Voiture w = v;
        w.angle += cote;
        lancer(w, VITESSE_OBUS_ENNEMI, true);
      }
    }
    e.recharge = entre(RECHARGE_DEBUT, RECHARGE_FIN, t) * (eclaireur ? 2 : 1) + hasard(800) / 1000.0f;
  }
  // Mine sous lui, dès que le joueur est à l'écran sans être trop près (on la voit et on peut l'éviter)
  if (e.fixe || e.genre != Genre::TANK) return;
  e.mine -= dt;
  if (e.mine <= 0 && distance < LOIN && distance > 25) {
    e.mine = 6 + hasard(5);
    int deja = 0;
    Mine* place = nullptr;
    for (auto& m : posees_) {
      deja += m.active && m.ennemi;
      if (!m.active) place = &m;
    }
    if (place && deja < 3) {
      *place = {e.tank.x, e.tank.y, 0, true, true};
      minesEnnemies_++;
    }
  }
}

void Combat::actualiser(float dt, const Monde& monde, Decor& decor, const Lave& lave, const Voiture& j, int vies,
                        int voulus, float t, bool intouchable) {
  evenements_ = 0;
  coupsBarriere_ = 0;
  souffle_ = false;
  xJoueur_ = j.x;
  yJoueur_ = j.y;
  if (dt > 0.1f) dt = 0.1f;
  recharge_ = fmaxf(0, recharge_ - dt);
  rechargeMine_ = fmaxf(0, rechargeMine_ - dt);
  auto revenir = [dt](int& n, int max, float& attente, float periode) {
    if (n >= max) attente = 0;
    else if ((attente += dt) >= periode) {
      attente = 0;
      n++;
    }
  };
  revenir(obus_, limites_.obus, retourObus_, limites_.retourObus);
  revenir(mines_, limites_.mines, retourMine_, RETOUR_MINE_S);

  if (enRafale() && (avantCoup_ -= dt) <= 0) {
    avantCoup_ += PERIODE_RAFALE_S;
    if (--coupsRafale_ == 0) recharge_ = arenecombat::RECHARGE_CANON_S;
    if (lancer(j, arenecombat::VITESSE_OBUS, false)) evenements_ |= EVT_RAFALE;
  }

  // Arrivées
  const int gardiens = nbGardiens() + sentinelle(), presents = nbEnnemis() - gardiens;
  if (presents < voulus && (avantEnnemi_ -= dt) <= 0) {
    if (apparaitre(monde, decor, lave, j) >= 0) avantEnnemi_ = ENTRE_ENNEMIS_S;
  }
  if (embuscade_ > 0) {
    const int k = apparaitre(monde, decor, lave, j);
    if (k >= 0) {
      ennemis_[k].genre = Genre::TANK;
      ennemis_[k].champ = 0;
      ennemis_[k].vies = VIES_EMBUSCADE;
      ennemis_[k].chasseur = false;
      avantEnnemi_ = ENTRE_ENNEMIS_S;
      embuscade_--;
    }
    if ((finEmbuscade_ -= dt) <= 0) embuscade_ = 0;
  }
  // Un seul réfléchit, une image sur 3, à tour de rôle parmi les présents (4 au moins : pas plus souvent)
  const int nb = nbEnnemis();
  tourDeDecider_ = (tourDeDecider_ + 1) % ((nb > 4 ? nb : 4) * 3);
  for (int k = 0, rang = 0; k < MAX_ENNEMIS; k++) {
    Ennemi& e = ennemis_[k];
    if (!e.actif) continue;
    const bool sonTour = tourDeDecider_ == 3 * rang++;
    if ((e.gardien || e.fixe) && hypotf(e.tank.x - j.x, e.tank.y - j.y) > SOMMEIL_GARDIEN) continue;
    if (sonTour) decider(e, monde, decor, lave, j);
    conduire(e, dt, monde, decor, lave, j, t);
    e.touche = fmaxf(0, e.touche - dt);
    e.brulure = fmaxf(0, e.brulure - dt);
    if (!e.chef && lave.brule(e.tank.x, e.tank.y) && e.brulure <= 0) {
      e.brulure = 1.2f;
      blesser(e, vies);
    } else if (e.genre == Genre::KAMIKAZE && hypotf(e.tank.x - j.x, e.tank.y - j.y) < CONTACT_KAMIKAZE) {
      e.actif = false;  // rien à gagner
      avantEnnemi_ = ENTRE_ENNEMIS_S;
      souffler(e.tank.x, e.tank.y, vies);
    } else if (!e.gardien && !e.fixe && hypotf(e.tank.x - j.x, e.tank.y - j.y) > DISPARITION) {
      e.actif = false;
      avantEnnemi_ = ENTRE_ENNEMIS_S;
    }
  }

  actualiserTours(dt, decor, lave, j);
  bool coup = false;
  for (auto& o : tirs_) {
    if (!o.actif) continue;
    o.age += dt;
    if (o.age > DUREE_VOL_S * (o.ennemi ? 1.3f : 1)) {
      o.actif = false;
      if (o.mega) {
        exploserMega(o.x, o.y, vies);
        decor.demolir(o.x, o.y, RAYON_MEGA);
      }
    }
    bool ricochet = false;
    const int pas = (int)ceilf(hypotf(o.vx, o.vy) * dt);  // 1 px au plus : ne traverse rien
    for (int p = 0; p < pas && o.actif; p++) {
      o.x += o.vx * dt / pas;
      o.y += o.vy * dt / pas;
      const Impact surBoss = !boss_ || o.ennemi ? Impact::RIEN : boss_->toucher(o.x, o.y);
      if (surBoss != Impact::RIEN) {
        o.actif = false;
        ricochet = surBoss == Impact::RICOCHET;
        if (!ricochet) evenements_ |= EVT_TOUCHE;
      } else if (!o.ennemi && toucherTour(o.x, o.y, o.mega)) {
        o.actif = false;
      } else if (decor.arreteObus(o.x, o.y, lave)) {
        o.actif = false;
        // Une maison touchée deux fois par le joueur s'écroule
        if (!o.ennemi && decor.toucherMaison(o.x, o.y, o.mega ? Decor::TIRS_MAISON : 1) == 2) exploser(o.x, o.y, TRACE_MINE);
        evenements_ |= EVT_IMPACT;
        if (!o.ennemi && decor.surBarriere(o.x, o.y)) coupsBarriere_ += o.mega ? 10 : 1;
      } else if (o.ennemi) {
        if (hypotf(o.x - j.x, o.y - j.y) < TOUCHE_PX) {
          o.actif = false;
          if (!intouchable) coup = true;
        }
      } else {
        for (auto& e : ennemis_)
          if (e.actif && hypotf(o.x - e.tank.x, o.y - e.tank.y) < TOUCHE_PX + (o.mega ? 3 : 0) + enPlus(e)) {
            o.actif = false;
            // De face sur un blindé : il va contre son sens de marche
            ricochet = !o.mega && e.genre == Genre::BLINDE && e.champ == 0 &&
                       o.vy * cosf(e.tank.angle) - o.vx * sinf(e.tank.angle) > COS_BLINDAGE * hypotf(o.vx, o.vy);
            if (!o.mega && !ricochet) blesser(e, vies);
            break;
          }
        if (o.actif && toucherPolice(o.x, o.y, TOUCHE_PX)) o.actif = false;
      }
      if (!o.actif && o.mega) {
        exploserMega(o.x, o.y, vies);
        decor.demolir(o.x, o.y, RAYON_MEGA);
      } else if (ricochet) ricocher(o.x, o.y);
      else if (!o.actif) exploser(o.x, o.y, TRACE_OBUS);
    }
  }

  for (auto& m : posees_) {
    if (!m.active) continue;
    m.age += dt;
    const float loin = hypotf(m.x - j.x, m.y - j.y);
    if (lave.brule(m.x, m.y) || loin > DISPARITION) {  // la lave l'efface
      m.active = false;
      continue;
    }
    if (m.age < arenecombat::ARMEMENT_MINE_S) continue;
    if (m.ennemi) {
      if (loin > RAYON_TANK + 2.5f || intouchable) continue;
      m.active = false;
      coup = true;
    } else {
      for (auto& e : ennemis_)
        if (m.active && e.actif && hypotf(m.x - e.tank.x, m.y - e.tank.y) < RAYON_TANK + 2.5f + enPlus(e)) {
          m.active = false;
          frapper(e, vies);
        }
      if (m.active && toucherPolice(m.x, m.y, RAYON_TANK + 2.5f)) m.active = false;
      if (m.active && boss_ && boss_->contact(m.x, m.y, 2.5f)) {
        m.active = false;
        if (boss_->exploser(m.x, m.y, 1e9f)) evenements_ |= EVT_TOUCHE;
      }
    }
    if (!m.active) {
      evenements_ |= EVT_MINE;
      exploser(m.x, m.y, TRACE_MINE);
      if (!m.ennemi) decor.demolir(m.x, m.y, TRACE_MINE);
    }
  }
  if (coup || (souffle_ && !intouchable)) evenements_ |= EVT_COUP;

  for (auto& c : coeurs_) {
    if (!c.actif) continue;
    c.age += dt;
    if (c.age > DUREE_COEUR_S) c.actif = false;
    else if (hypotf(c.x - j.x, c.y - j.y) < RAYON_TANK + 4) {
      c.actif = false;
      evenements_ |= EVT_COEUR;
    }
  }

  avantCaisse_ -= dt;
  // Nouvelle caisse seulement s'il manque quelque chose au joueur (sinon elle ne donnait que des points)
  const bool manque = obus_ < limites_.obus || mines_ < limites_.mines || vies < limites_.vies;
  if (avantCaisse_ <= 0 && manque && nbCaisses() < MAX_CAISSES) placerCaisse(decor, lave, j);
  for (auto& c : caisses_) {
    if (!c.actif) continue;
    c.age += dt;
    const float d = hypotf(c.x - j.x, c.y - j.y);
    if (d < RAYON_TANK + 4.5f) {
      c.actif = false;
      ouvrir(c.doree ? Contenu::SUPER : tirerContenu(vies), vies);
    } else if (c.age > DUREE_CAISSE_S || d > DISPARITION || lave.brule(c.x, c.y)) {
      c.actif = false;
    } else {
      for (auto& e : ennemis_)  // volée
        if (c.actif && e.actif && !e.voleur && !e.gardien && e.genre == Genre::TANK && hypotf(c.x - e.tank.x, c.y - e.tank.y) < RAYON_TANK + 4.5f) {
          c.actif = false;
          e.voleur = true;
          e.chasseur = false;  // maintenant, il s'en prend au joueur
          vols_++;
        }
    }
  }
  for (auto& e : explosions_)
    if (e.active && (e.age += dt) >= arenecombat::DUREE_EXPLOSION_S) e.active = false;
}

// ---------- Dessin ----------
void Combat::dessinerSol(uint16_t* image, int L, int H, int32_t ox, int32_t oy) const {
  static const uint8_t VOLEUR[3] = {60, 255, 70}, GARDIEN[3] = {120, 130, 150}, CHEF[3] = {210, 30, 150}, TOUCHE[3] = {255, 255, 255};
  auto px = [&](float x) { return (int)floorf(x) - (int)ox; };
  auto py = [&](float y) { return (int)floorf(y) - (int)oy; };
  for (const auto& t : tours_) {  // canon tourné vers le joueur et vies ; ou ruines
    const int x = px(t.x), y = py(t.y);
    if (!t.active || x < -20 || y < -20 || x > L + 20 || y > H + 20) continue;
    if (t.vies <= 0) {
      for (int v = -9; v <= 9; v++)
        for (int u = -9; u <= 9; u++) {
          if (u * u + v * v > 80 || x + u < 0 || y + v < 0 || x + u >= L || y + v >= H) continue;
          const int grain = (u * 7 + v * 13 + u * v) & 7;
          image[(y + v) * L + x + u] = grain < 3 ? 0x2104 : grain < 6 ? 0x4A49 : 0x7BCF;
        }
      continue;
    }
    const bool blanc = (int)(t.touche * 12) % 2;
    const float ux = sinf(t.angle), uy = -cosf(t.angle);
    for (int d = 0; d <= 12; d++) arenecombat::remplirRect(image, L, H, x + (int)lroundf(ux * d) - 1, y + (int)lroundf(uy * d) - 1, 3, 3, blanc ? 0xFFFF : 0x2104);
    arenecombat::remplirRect(image, L, H, x - 3, y - 3, 7, 7, blanc ? 0xFFFF : 0x4A49);
    arenecombat::remplirRect(image, L, H, x - 2 * VIES_TOUR - 1, y - 15, 4 * VIES_TOUR + 2, 4, 0x0000);
    arenecombat::remplirRect(image, L, H, x - 2 * VIES_TOUR, y - 14, 4 * t.vies, 2, 0xF9A0);
  }
  for (const auto& m : posees_)
    if (m.active)  // voyant rouge : ennemie ; cyan : au joueur
      arenecombat::dessinerMine(image, L, H, px(m.x), py(m.y), m.age, m.age >= arenecombat::ARMEMENT_MINE_S,
                                m.ennemi ? arenecombat::VOYANT_MINE : CYAN, m.ennemi ? 0x7800 : 0x0210);
  for (const auto& c : coeurs_)  // clignote avant de disparaître
    if (c.actif && (c.age < DUREE_COEUR_S - 3 || (int)(c.age * 6) % 2)) dessinerCoeur(image, L, H, px(c.x) - 3, py(c.y) - 3, true);
  for (const auto& c : caisses_)
    if (c.actif && (c.age < DUREE_CAISSE_S - 3 || (int)(c.age * 6) % 2)) dessinerCaisse(image, L, H, px(c.x), py(c.y), c.age, c.doree);
  static const uint8_t GENRES[NB_GENRES][3] = {{120, 60, 170}, {240, 200, 30}, {62, 66, 76}, {235, 35, 25}, {25, 90, 45}, {210, 30, 150}}, MECHE[3] = {255, 170, 40};
  for (const auto& e : ennemis_)
    if (e.actif)
      dessinerTank(image, L, H, e.tank.x - ox, e.tank.y - oy, e.tank.angle, e.distance,
                   (int)(e.touche * 12) % 2 ? TOUCHE : e.chef ? CHEF : e.voleur ? VOLEUR : (e.gardien && e.genre == Genre::TANK) || e.sentinelle ? GARDIEN : e.genre == Genre::KAMIKAZE && (int)(e.distance * 0.15f) % 2 ? MECHE : GENRES[(int)e.genre],
                   e.chef ? 1.6f : reglage(e).echelle);
  for (const auto& e : ennemis_)  // la plaque bleu clair du blindé : là où les obus ricochent
    if (e.actif && e.genre == Genre::BLINDE) {
      const float ux = sinf(e.tank.angle), uy = -cosf(e.tank.angle);
      for (int s = -10; s <= 10; s++) {
        const int x = px(e.tank.x + ux * 9 - uy * s * 0.6f), y = py(e.tank.y + uy * 9 + ux * s * 0.6f);
        if (x >= 0 && y >= 0 && x < L && y < H) image[y * L + x] = CYAN;
      }
    }
  for (const auto& e : ennemis_)  // la bulle du champ de force : pleine, puis en pointillé avant d'éclater
    if (e.actif && e.champ > 0)
      for (int k = 0; k < 72; k++) {
        if (e.champ == 1 && k / 4 % 2) continue;
        const float a = k * PI_F / 36;
        const int x = px(e.tank.x + RAYON_CHAMP * cosf(a)), y = py(e.tank.y + RAYON_CHAMP * sinf(a));
        if (x >= 0 && y >= 0 && x < L && y < H) image[y * L + x] = (k + (int)(e.distance * 2)) % 9 ? 0x3DFF : 0xFFFF;
      }
  for (const auto& e : ennemis_)  // la vie du chef et du gros
    if (e.actif && gros(e)) {
      const int vies = e.chef ? VIES_CHEF : VIES_GROS, x = px(e.tank.x) - vies, y = py(e.tank.y) - 17;
      arenecombat::remplirRect(image, L, H, x - 1, y - 1, 2 * vies + 2, 4, 0x0000);
      arenecombat::remplirRect(image, L, H, x, y, 2 * e.vies, 2, 0xF9A0);
    }
  for (const auto& e : ennemis_)
    if (e.actif && e.voleur) dessinerPointInterrogation(image, L, H, px(e.tank.x), py(e.tank.y) - 13);
}

void Combat::dessinerTirs(uint16_t* image, int L, int H, int32_t ox, int32_t oy) const {
  for (const auto& o : tirs_)
    if (o.actif && o.mega) dessinerBouleDeFeu(image, L, H, (int)floorf(o.x) - ox, (int)floorf(o.y) - oy, o.age);
    else if (o.actif)  // rouge clair : ennemi ; jaune : joueur
      arenecombat::dessinerObus(image, L, H, (int)floorf(o.x) - ox, (int)floorf(o.y) - oy,
                                (int)floorf(o.x - o.vx * 0.03f) - ox, (int)floorf(o.y - o.vy * 0.03f) - oy,
                                o.ennemi ? 0xFB2C : 0xFE85);
  for (const auto& e : ennemis_)  // le trait du tireur : pointillé, puis plein quand il ne bouge plus
    if (e.actif && e.visee > 0) {
      const float ux = sinf(e.tank.angle), uy = -cosf(e.tank.angle);
      for (int d = 10; d < e.portee; d++) {
        if (e.visee >= VISEE_FIGEE_S && d % 4 > 1) continue;
        const int x = (int)floorf(e.tank.x + ux * d) - ox, y = (int)floorf(e.tank.y + uy * d) - oy;
        if (x >= 0 && y >= 0 && x < L && y < H) image[y * L + x] = 0xF904;
      }
    }
  for (const auto& e : explosions_)
    if (e.active && e.etincelle) {
      const int x = (int)floorf(e.x) - ox, y = (int)floorf(e.y) - oy, r = 1 + (int)(e.age * 14);
      if (e.age < 0.25f)
        for (int k = 0; k < 4; k++)
          arenecombat::remplirRect(image, L, H, x + (k & 1 ? r : -r), y + (k & 2 ? r : -r), 1, 1, k & 1 ? 0xFFFF : 0xFFE0);
    } else if (e.active)
      arenecombat::dessinerExplosion(image, L, H, (int)floorf(e.x) - ox, (int)floorf(e.y) - oy,
                                     e.age / arenecombat::DUREE_EXPLOSION_S);
}

}  // namespace aventure

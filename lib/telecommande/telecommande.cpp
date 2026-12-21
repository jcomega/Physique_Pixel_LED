#include "telecommande.h"

namespace telecommande {

namespace {
int16_t lire16(const uint8_t* p) { return (int16_t)(uint16_t)(p[0] | (p[1] << 8)); }

// Flèches enfoncées après cette trame, avec hystérésis : une flèche enfoncée le reste tant que
// l'axe n'est pas revenu en deçà de SEUIL_RELACHE ; une flèche relâchée s'enfonce au-delà de
// SEUIL_APPUI. valeurPositive = valeur de l'axe dans le sens de la flèche.
bool enfoncee(bool avant, int valeurPositive) {
  return avant ? valeurPositive > SEUIL_RELACHE : valeurPositive > SEUIL_APPUI;
}
}  // namespace

bool lire(const uint8_t* donnees, size_t taille, Trame& trame) {
  if (!donnees || taille != TAILLE_TRAME || donnees[0] != 'P' || donnees[1] != 'X' || donnees[2] != VERSION)
    return false;
  trame.numero = donnees[3];
  for (int i = 0; i < NB_AXES; i++) trame.axes[i] = lire16(donnees + 4 + 2 * i);
  trame.interrupteur = (uint16_t)lire16(donnees + 14);
  trame.boutons = donnees[16];
  return true;
}

float normaliser(int16_t brut) {
  const int v = brut < 0 ? -brut : brut;
  if (v <= ZONE_MORTE_AXE) return 0;
  float n = (float)(v - ZONE_MORTE_AXE) / (PLEINE_COURSE - ZONE_MORTE_AXE);
  if (n > 1) n = 1;
  return brut < 0 ? -n : n;
}

Analogique analogique(const Trame& t) {
  Analogique a;
  a.gx = -normaliser(t.axes[JOY_G_X]);
  a.gy = normaliser(t.axes[JOY_G_Y]);
  a.levier = normaliser(t.axes[LEVIER]);
  a.dx = -normaliser(t.axes[JOY_D_X]);
  a.dy = normaliser(t.axes[JOY_D_Y]);
  return a;
}

void Interprete::oublier() {
  fleches_ = 0;
  boutonEnfonce_ = false;
  menuEnvoye_ = false;
  levierArme_ = true;
}

Sortie Interprete::recevoir(const Trame& trame, uint32_t maintenantMs) {
  Sortie s;
  if (active_ && trame.numero == numero_) return s;  // même trame reçue deux fois : ignorée
  if (active_) perdues_ += (uint8_t)(trame.numero - numero_ - 1);
  active_ = true;
  numero_ = trame.numero;
  derniere_ = maintenantMs;
  recues_++;

  // Flèches (joystick gauche ; X retourné : gauche = X positif)
  const int x = trame.axes[JOY_G_X], y = trame.axes[JOY_G_Y];
  uint8_t f = 0;
  if (enfoncee(fleches_ & FLECHE_HAUT, -y)) f |= FLECHE_HAUT;
  if (enfoncee(fleches_ & FLECHE_BAS, y)) f |= FLECHE_BAS;
  if (enfoncee(fleches_ & FLECHE_GAUCHE, x)) f |= FLECHE_GAUCHE;
  if (enfoncee(fleches_ & FLECHE_DROITE, -x)) f |= FLECHE_DROITE;
  s.appuyees = f & ~fleches_;
  s.relachees = fleches_ & ~f;
  fleches_ = f;
  s.maintenues = f;

  // Bouton : Valider au relâchement, Menu après un appui long
  const bool bouton = trame.boutons & 1;
  if (bouton && !boutonEnfonce_) {
    boutonEnfonce_ = true;
    menuEnvoye_ = false;
    debutAppui_ = maintenantMs;
  } else if (bouton && !menuEnvoye_ && maintenantMs - debutAppui_ >= DUREE_APPUI_LONG_MS) {
    menuEnvoye_ = true;
    s.menu = true;
  } else if (!bouton && boutonEnfonce_) {
    boutonEnfonce_ = false;
    if (!menuEnvoye_) s.valider = true;
  }

  // Levier vers le haut : Dé, une fois par poussée
  const int levier = trame.axes[LEVIER];
  if (levierArme_ && levier > SEUIL_LEVIER) {
    levierArme_ = false;
    s.de = true;
  } else if (!levierArme_ && levier < SEUIL_RELACHE) {
    levierArme_ = true;
  }
  return s;
}

Sortie Interprete::silence(uint32_t maintenantMs) {
  Sortie s;
  // Écart signé : une trame reçue juste après la lecture de maintenantMs (autre tâche) est plus
  // récente que lui ; en non signé, l'écart deviendrait énorme et ferait un faux silence
  if (!active_ || (int32_t)(maintenantMs - derniere_) < (int32_t)DELAI_SILENCE_MS) return s;
  active_ = false;
  s.relachees = fleches_;  // bouton tenu : ni Valider ni Menu
  oublier();
  return s;
}

int Poussees::lire(float v) {
  if (sens_ != 0) {
    const float s = v * sens_;  // dans le sens de la poussée en cours
    if (s > extreme_) extreme_ = s;
    if (s > extreme_ - RECUL) return 0;  // toujours tenu
    precedent_ = sens_;                  // relâché, même sans revenir au milieu
    sens_ = 0;
    creux_ = s > 0 ? s : 0;
  }
  const float s = v * precedent_;
  if (s < creux_) creux_ = s > 0 ? s : 0;
  const float a = v < 0 ? -v : v;
  if (a <= SEUIL) return 0;
  const int8_t signe = v > 0 ? 1 : -1;
  if (signe == precedent_ && a < creux_ + RECUL) return 0;  // pas assez repoussé depuis l'arrêt
  sens_ = signe;
  extreme_ = a;
  return signe;
}

void Poussees::oublier() { *this = Poussees(); }

}  // namespace telecommande

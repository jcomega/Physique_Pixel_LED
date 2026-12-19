#include "partie.h"

#include <cstring>

namespace courtcircuit {

void Piece::moitie(int k, int& c, int& r) const {
  // Moitié « première » du carré (gauche ou haut) ou l'autre (droite ou bas)
  const bool premiere = (orientation == 0 || orientation == 1) ? k == 0 : k == 1;
  c = colonne;
  r = rangee;
  if (orientation & 1) {
    if (premiere) r--;
  } else if (!premiere) {
    c++;
  }
}

Lien Piece::lien(int k) const {
  const bool premiere = (orientation == 0 || orientation == 1) ? k == 0 : k == 1;
  if (orientation & 1) return premiere ? Lien::BAS : Lien::HAUT;
  return premiere ? Lien::DROITE : Lien::GAUCHE;
}

// Nombres au hasard (xorshift) : une suite pour les bugs, une pour les pièces, une pour les résistances
uint32_t Partie::tirer(uint32_t& e) {
  e ^= e << 13;
  e ^= e >> 17;
  e ^= e << 5;
  return e >> 4;
}

int Partie::nombreBugs(int niveau) { return 6 + 3 * (niveau - 1); }
int Partie::hauteurBugs(int niveau) { return 9 + niveau / 6; }
int Partie::rangeesDanger(int niveau) { return (RANGEES - hauteurBugs(niveau)) / 2; }

void Partie::commencer(uint32_t graine, int niveau, int vitesse) {
  niveau_ = niveau < 1 ? 1 : niveau > NIVEAU_MAX ? NIVEAU_MAX : niveau;
  vitesse_ = vitesse < 0 ? 0 : vitesse >= NB_VITESSES ? NB_VITESSES - 1 : vitesse;
  // Graines jamais nulles (le xorshift resterait à 0), bien mélangées
  const uint32_t g = graine * 2654435761u;
  hasardBugs_ = (g ^ 0x5bd1e995u) | 1u;
  hasardPieces_ = (g ^ 0x9e3779b9u) | 1u;
  hasardChute_ = (g ^ 0x1b873593u) | 1u;
  for (int k = 0; k < 8; k++) tirer(hasardBugs_), tirer(hasardPieces_), tirer(hasardChute_);
  for (auto& rangee : grille_)
    for (Cellule& c : rangee) c = Cellule();
  memset(marquees_, 0, sizeof(marquees_));
  charge_ = chaine_ = alignements_ = attaque_ = attente_ = 0;
  score_ = pieces_ = 0;
  gauche_ = droite_ = basBloque_ = false;
  bas_ = 0;
  placerBugs();
  evenements_ = 0;
  suivante_ = nouvellePiece();
  entrerPiece();
}

// Bugs au hasard dans le bas de la grille, jamais plus de 2 de même couleur à la suite
void Partie::placerBugs() {
  bugs_ = 0;
  const int voulus = nombreBugs(niveau_);
  const int hauteur = hauteurBugs(niveau_);
  for (int essai = 0; essai < 20000 && bugs_ < voulus; essai++) {
    const int c = (int)(tirer(hasardBugs_) % COLONNES), r = RANGEES - 1 - (int)(tirer(hasardBugs_) % hauteur);
    if (grille_[r][c].type != Type::VIDE) continue;
    const uint8_t couleur = (uint8_t)(tirer(hasardBugs_) % NB_COULEURS);
    auto suite = [&](int dc, int dr) {  // bugs de cette couleur à la suite de (c, r) dans ce sens
      int n = 0;
      for (int x = c + dc, y = r + dr; x >= 0 && x < COLONNES && y >= 0 && y < RANGEES; x += dc, y += dr) {
        if (grille_[y][x].type != Type::BUG || grille_[y][x].couleur != couleur) break;
        n++;
      }
      return n;
    };
    if (suite(-1, 0) + suite(1, 0) >= 2 || suite(0, -1) + suite(0, 1) >= 2) continue;
    grille_[r][c].type = Type::BUG;
    grille_[r][c].couleur = couleur;
    bugs_++;
  }
}

Piece Partie::nouvellePiece() {
  Piece p;
  p.colonne = COLONNES / 2 - 1;
  p.couleurs[0] = (uint8_t)(tirer(hasardPieces_) % NB_COULEURS);
  p.couleurs[1] = (uint8_t)(tirer(hasardPieces_) % NB_COULEURS);
  return p;
}

void Partie::entrerPiece() {
  piece_ = suivante_;
  suivante_ = nouvellePiece();
  if (charge_ >= CHARGE_MAX) {  // condensateur plein : la suivante est un éclair
    charge_ -= CHARGE_MAX;
    suivante_.eclair = true;
    evenements_ |= EVT_CHARGE;
  }
  pieces_++;
  chaine_ = alignements_ = 0;
  temps_ = contact_ = repetition_ = 0;
  basBloque_ = bas_ > 0;  // la flèche bas doit être relâchée avant d'accélérer la pièce suivante
  etat_ = Etat::CHUTE;
  if (!tient(piece_)) {
    etat_ = Etat::PERDU;
    evenements_ |= EVT_PERDU;
  }
}

bool Partie::tient(const Piece& p) const {
  for (int k = 0; k < 2; k++) {
    int c, r;
    p.moitie(k, c, r);
    if (c < 0 || c >= COLONNES || r >= RANGEES) return false;
    if (r >= 0 && grille_[r][c].type != Type::VIDE) return false;
  }
  return true;
}

int Partie::rangeePose() const {
  Piece p = piece_;
  while (tient(p)) p.rangee++;
  return p.rangee - 1;
}

float Partie::periode() const {
  static const float BASE[NB_VITESSES] = {0.85f, 0.6f, 0.4f};
  float s = BASE[vitesse_];
  for (uint32_t k = pieces_ / PIECES_PAR_PALIER; k > 0 && s > 0.13f; k--) s *= 0.94f;
  return s;
}

bool Partie::deplacer(int dc) {
  Piece p = piece_;
  p.colonne += dc;
  if (!tient(p)) return false;
  piece_ = p;
  evenements_ |= EVT_DEPLACE;
  return true;
}

bool Partie::tourner(int sens) {
  Piece p = piece_;
  p.orientation = (uint8_t)((p.orientation + (sens > 0 ? 1 : 3)) & 3);
  // Coincée en se couchant : d'un cran à gauche ; sinon un demi-tour (échange les couleurs)
  if (!tient(p)) {
    p.colonne--;
    if ((p.orientation & 1) || !tient(p)) {
      p = piece_;
      p.orientation = (uint8_t)((p.orientation + 2) & 3);
    }
  }
  piece_ = p;
  evenements_ |= EVT_TOURNE;
  return true;
}

bool Partie::action(Action a) {
  if (etat_ != Etat::CHUTE) return false;
  switch (a) {
    case Action::GAUCHE: repetition_ = 0; return deplacer(-1);
    case Action::DROITE: repetition_ = 0; return deplacer(1);
    case Action::TOURNER: return tourner(1);
    case Action::TOURNER_INVERSE: return tourner(-1);
    case Action::LACHER:
      piece_.rangee = rangeePose();
      poser();
      return true;
  }
  return false;
}

void Partie::maintenir(bool gauche, bool droite, float bas) {
  if (gauche != gauche_ || droite != droite_) repetition_ = 0;
  gauche_ = gauche;
  droite_ = droite;
  bas_ = bas;
  if (bas <= 0) basBloque_ = false;
}

void Partie::poser() {
  evenements_ |= EVT_POSE;
  temps_ = 0;
  if (piece_.eclair) {
    // Éclair : tout grille autour de chaque moitié (elle comprise)
    for (int k = 0; k < 2; k++) {
      int c, r;
      piece_.moitie(k, c, r);
      for (int y = r - 1; y <= r + 1; y++)
        for (int x = c - 1; x <= c + 1; x++)
          if (x >= 0 && x < COLONNES && y >= 0 && y < RANGEES) marquees_[y][x] = true;
    }
    evenements_ |= EVT_ECLAIR;
    etat_ = Etat::GRILLADE;
    return;
  }
  bool dehors = false;  // une moitié au-dessus de la grille est perdue
  for (int k = 0; k < 2; k++) {
    int c, r;
    piece_.moitie(k, c, r);
    if (r < 0) {
      dehors = true;
      continue;
    }
    grille_[r][c].type = Type::LED;
    grille_[r][c].couleur = piece_.couleurs[k];
    grille_[r][c].lien = piece_.lien(k);
  }
  if (dehors)
    for (int k = 0; k < 2; k++) {
      int c, r;
      piece_.moitie(k, c, r);
      if (r >= 0) grille_[r][c].lien = Lien::SEUL;
    }
  apresMouvement();
}

// Plus rien ne bouge : des alignements grillent, sinon le tour est fini
void Partie::apresMouvement() {
  temps_ = 0;
  if (chercherAlignements()) {
    chaine_++;
    evenements_ |= EVT_GRILLE;
    if (chaine_ > 1) evenements_ |= EVT_CHAINE;
    etat_ = Etat::GRILLADE;
  } else {
    finDeTour();
  }
}

bool Partie::chercherAlignements() {
  bool trouve = false;
  auto colore = [&](int c, int r) { return grille_[r][c].type == Type::BUG || grille_[r][c].type == Type::LED; };
  // Sens 0 : en ligne, 1 : en colonne
  for (int sens = 0; sens < 2; sens++) {
    const int lignes = sens ? COLONNES : RANGEES, longueur = sens ? RANGEES : COLONNES;
    for (int a = 0; a < lignes; a++) {
      int debut = 0;
      for (int b = 1; b <= longueur; b++) {
        const int c0 = sens ? a : debut, r0 = sens ? debut : a;
        const bool suite = b < longueur && colore(c0, r0) && colore(sens ? a : b, sens ? b : a) &&
                           grille_[sens ? b : a][sens ? a : b].couleur == grille_[r0][c0].couleur;
        if (suite) continue;
        if (b - debut >= ALIGNEMENT && colore(c0, r0)) {
          for (int k = debut; k < b; k++) marquees_[sens ? k : a][sens ? a : k] = true;
          alignements_++;
          trouve = true;
        }
        debut = b;
      }
    }
  }
  if (!trouve) return false;
  // Les résistances voisines d'une case colorée qui grille grillent aussi
  bool voisines[RANGEES][COLONNES] = {};
  for (int r = 0; r < RANGEES; r++)
    for (int c = 0; c < COLONNES; c++) {
      if (grille_[r][c].type != Type::RESISTANCE) continue;
      voisines[r][c] = (c > 0 && marquees_[r][c - 1]) || (c < COLONNES - 1 && marquees_[r][c + 1]) ||
                       (r > 0 && marquees_[r - 1][c]) || (r < RANGEES - 1 && marquees_[r + 1][c]);
    }
  for (int r = 0; r < RANGEES; r++)
    for (int c = 0; c < COLONNES; c++) marquees_[r][c] |= voisines[r][c];
  return true;
}

void Partie::detruire() {
  const uint32_t facteur = (uint32_t)((chaine_ > 1 ? chaine_ : 1) * (vitesse_ + 1));
  for (int r = 0; r < RANGEES; r++)
    for (int c = 0; c < COLONNES; c++) {
      if (!marquees_[r][c]) continue;
      marquees_[r][c] = false;
      Cellule& x = grille_[r][c];
      if (x.type == Type::VIDE) continue;
      // L'autre moitié de la paire reste seule
      switch (x.lien) {
        case Lien::HAUT: grille_[r - 1][c].lien = Lien::SEUL; break;
        case Lien::BAS: grille_[r + 1][c].lien = Lien::SEUL; break;
        case Lien::GAUCHE: grille_[r][c - 1].lien = Lien::SEUL; break;
        case Lien::DROITE: grille_[r][c + 1].lien = Lien::SEUL; break;
        default: break;
      }
      if (x.type == Type::BUG) bugs_--;
      score_ += (x.type == Type::BUG ? 50 : 10) * facteur;
      if (!piece_.eclair && x.type != Type::RESISTANCE) charge_++;  // l'éclair ne recharge pas
      x = Cellule();
    }
}

// Tout ce qui n'est pas soutenu descend d'une rangée (une paire reste ensemble)
bool Partie::tomberUneRangee() {
  bool bouge = false;
  auto vide = [&](int c, int r) { return r < RANGEES && grille_[r][c].type == Type::VIDE; };
  auto descendre = [&](int c, int r) {
    grille_[r + 1][c] = grille_[r][c];
    grille_[r][c] = Cellule();
    bouge = true;
  };
  for (int r = RANGEES - 2; r >= 0; r--)
    for (int c = 0; c < COLONNES; c++) {
      const Cellule& x = grille_[r][c];
      if (x.type != Type::LED && x.type != Type::RESISTANCE) continue;
      if (!vide(c, r + 1)) continue;
      if (x.lien == Lien::DROITE) {
        if (!vide(c + 1, r + 1)) continue;
        descendre(c, r);
        descendre(c + 1, r);
      } else if (x.lien == Lien::SEUL || x.lien == Lien::HAUT) {
        // Debout : la moitié du haut suit, traitée à la rangée suivante (sa place est libre)
        descendre(c, r);
      } else if (x.lien == Lien::BAS) {
        descendre(c, r);
      }
    }
  return bouge;
}

void Partie::finDeTour() {
  if (alignements_ >= 2) attaque_ += alignements_ > ATTAQUE_MAX ? ATTAQUE_MAX : alignements_;
  alignements_ = 0;
  if (attente_ > 0) {
    // Résistances reçues : en haut de colonnes différentes, elles tombent avant la pièce suivante
    int n = attente_ > ATTAQUE_MAX ? ATTAQUE_MAX : attente_;
    int place = (int)(tirer(hasardChute_) % COLONNES);
    for (int k = 0; k < COLONNES && n > 0; k++, place = (place + 2) % COLONNES) {  // 9 impair : toutes les colonnes
      if (grille_[0][place].type != Type::VIDE) continue;
      grille_[0][place].type = Type::RESISTANCE;
      n--;
    }
    attente_ -= attente_ > ATTAQUE_MAX ? ATTAQUE_MAX : attente_;
    evenements_ |= EVT_RESISTANCES;
    temps_ = 0;
    etat_ = Etat::TOMBE;
    return;
  }
  entrerPiece();
}

void Partie::actualiser(float dt) {
  if (finie()) return;
  if (dt > 0.1f) dt = 0.1f;  // image très longue : on ne rattrape pas
  temps_ += dt;
  switch (etat_) {
    case Etat::CHUTE: {
      if (gauche_ != droite_) {
        repetition_ += dt;
        while (repetition_ >= DELAI_REPETITION_S) {
          repetition_ -= PERIODE_REPETITION_S;
          if (!deplacer(gauche_ ? -1 : 1)) break;
        }
      }
      const float bas = basBloque_ ? 0 : bas_;
      float s = periode();
      if (bas > 0 && CHUTE_RAPIDE_S / bas < s) s = CHUTE_RAPIDE_S / bas;
      Piece p = piece_;
      p.rangee++;
      if (!tient(p)) {
        // En bas : encore un instant pour la déplacer ou la tourner
        contact_ += dt;
        temps_ = 0;
        if (contact_ >= (bas >= 1 ? CHUTE_RAPIDE_S : DELAI_POSE_S)) poser();
        break;
      }
      while (temps_ >= s && tient(p)) {
        temps_ -= s;
        piece_ = p;
        p.rangee++;
      }
      break;
    }
    case Etat::GRILLADE:
      if (temps_ < DUREE_GRILLADE_S) break;
      detruire();
      temps_ = 0;
      if (bugs_ == 0) {
        etat_ = Etat::GAGNE;
        evenements_ |= EVT_GAGNE;
      } else {
        etat_ = Etat::TOMBE;
      }
      break;
    case Etat::TOMBE:
      while (etat_ == Etat::TOMBE && temps_ >= PERIODE_TOMBE_S) {
        temps_ -= PERIODE_TOMBE_S;
        if (!tomberUneRangee()) apresMouvement();
      }
      break;
    default:
      break;
  }
}

int Partie::bugs(int couleur) const {
  int n = 0;
  for (const auto& rangee : grille_)
    for (const Cellule& c : rangee) n += c.type == Type::BUG && c.couleur == couleur;
  return n;
}

bool Partie::finProche() const {
  if (bugs_ <= bugsFin(niveau_)) return true;
  for (int r = 0; r < rangeesDanger(niveau_); r++)
    for (int c = 0; c < COLONNES; c++)
      if (grille_[r][c].type == Type::LED && !marquees_[r][c]) return true;
  return false;
}

int Partie::prendreAttaque() {
  const int n = attaque_;
  attaque_ = 0;
  return n;
}

void Partie::recevoir(int nombre) {
  attente_ += nombre;
  if (attente_ > 2 * ATTAQUE_MAX) attente_ = 2 * ATTAQUE_MAX;
}

uint16_t Partie::prendreEvenements() {
  const uint16_t e = evenements_;
  evenements_ = 0;
  return e;
}

void Partie::poserCellule(int c, int r, const Cellule& cellule) {
  if (grille_[r][c].type == Type::BUG) bugs_--;
  grille_[r][c] = cellule;
  if (cellule.type == Type::BUG) bugs_++;
}

}  // namespace courtcircuit

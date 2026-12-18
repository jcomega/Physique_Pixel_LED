#include "robot.h"

namespace courtcircuit {

void Robot::choisir(const Partie& partie) {
  int meilleur = -1000000;
  for (int o = 0; o < 4; o++)
    for (int c = 0; c < COLONNES; c++) {
      Piece p = partie.piece();
      p.orientation = (uint8_t)o;
      p.colonne = c;
      if (!partie.tient(p)) continue;
      while (partie.tient(p)) p.rangee++;
      p.rangee--;
      int note = p.rangee * 3;  // plutôt en bas
      for (int k = 0; k < 2; k++) {
        int x, y;
        p.moitie(k, x, y);
        if (y < 0) {
          note -= 500;
          continue;
        }
        if (p.eclair) {  // le plus de bugs autour
          for (int b = y - 1; b <= y + 1; b++)
            for (int a = x - 1; a <= x + 1; a++)
              if (a >= 0 && a < COLONNES && b < RANGEES && b >= 0 && partie.cellule(a, b).type == Type::BUG) note += 20;
          continue;
        }
        // Suite de la même couleur en dessous, au-dessus de laquelle la moitié se pose
        int ax, ay;
        p.moitie(1 - k, ax, ay);
        const uint8_t couleur = p.couleurs[k];
        int n = 1, bugs = 0;
        if (ax == x && ay == y + 1) {
          if (p.couleurs[1 - k] != couleur) {
            note -= 8;  // couvre l'autre moitié d'une autre couleur
            continue;
          }
          continue;  // compté avec l'autre moitié
        }
        if (ax == x && ay == y - 1 && p.couleurs[1 - k] == couleur) n++;
        for (int b = y + 1; b < RANGEES; b++) {
          const Cellule& d = partie.cellule(x, b);
          if (d.type != Type::BUG && d.type != Type::LED) break;
          if (d.couleur != couleur) break;
          n++;
          bugs += d.type == Type::BUG;
        }
        if (n >= ALIGNEMENT) note += 120 + 60 * bugs;
        else if (n > 1) note += 14 * n + 12 * bugs;
        else if (y + 1 < RANGEES) note -= partie.cellule(x, y + 1).type == Type::BUG ? 45 : 25;  // couvre une autre couleur
        // En ligne
        int l = 1;
        for (int s = -1; s <= 1; s += 2)
          for (int a = x + s; a >= 0 && a < COLONNES; a += s) {
            const Cellule& d = partie.cellule(a, y);
            if ((d.type != Type::BUG && d.type != Type::LED) || d.couleur != couleur) break;
            l++;
          }
        if (l >= ALIGNEMENT) note += 150;
      }
      if (note > meilleur) {
        meilleur = note;
        colonne_ = c;
        orientation_ = o;
      }
    }
}

void Robot::jouer(Partie& partie, float dt, float periode) {
  temps_ += dt;
  if (partie.etat() != Etat::CHUTE || temps_ < periode) return;
  temps_ = 0;
  if (partie.pieces() != piece_) {
    piece_ = partie.pieces();
    essais_ = 0;
    choisir(partie);
  }
  const Piece& p = partie.piece();
  if (++essais_ > 24) partie.action(Action::LACHER);  // passage bouché : tant pis
  else if (p.orientation != orientation_) partie.action(Action::TOURNER);
  else if (p.colonne != colonne_) partie.action(p.colonne < colonne_ ? Action::DROITE : Action::GAUCHE);
  else partie.action(Action::LACHER);
}

}  // namespace courtcircuit

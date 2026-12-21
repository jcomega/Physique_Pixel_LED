#pragma once
// Meilleur score de LAVE RUSH (un seul record, sans nom : les joueurs n'ont qu'un numéro J1-J4).
// Logique pure, testée en native ; gardé dans la NVS de la carte par le jeu (src/jeux/laverush/).

namespace laverush {

struct Record {
  int score = 0;      // 0 = pas encore de record
  float duree = 0;    // secondes de survie de ce tour

  // Valeurs lues dans la mémoire : absurdes (négatives, trop grandes) = pas de record
  void fixer(int s, float d);
  // Tour terminé (pas un abandon) : vrai si le score bat le record, qui est alors remplacé
  bool proposer(int s, float d);
};

}  // namespace laverush

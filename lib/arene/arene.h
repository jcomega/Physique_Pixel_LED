#pragma once
// Arène mémoire des jeux (module du noyau, dans une lib à part pour être testée sur le Mac :
// C++ pur, sans Arduino).
//
// Principe : un grand bloc réservé UNE fois au démarrage (en PSRAM, par le programme avec
// heap_caps_malloc(..., MALLOC_CAP_SPIRAM)) ; chaque allocation est prise à la suite de la
// précédente (rapide, pas de fragmentation) ; pas de libération une par une : vider() libère
// tout d'un coup à la sortie du jeu.
//
// Règles d'utilisation :
//   - allouer au chargement du jeu, jamais dans la boucle de rendu ;
//   - depuis un seul cœur (celui du jeu) : l'arène n'est pas protégée contre les accès
//     simultanés ; un tampon pour l'audio est fourni par le jeu à son chargement ;
//   - la mémoire n'est pas remise à zéro (ni à l'allocation, ni par vider()).
#include <cstddef>
#include <cstdint>

namespace noyau {

class Arene {
 public:
  Arene() = default;
  Arene(void* debut, size_t taille) { initialiser(debut, taille); }

  // Bloc de travail (nullptr ou taille 0 : arène inutilisable, allouer() renvoie nullptr)
  void initialiser(void* debut, size_t taille);
  bool estPrete() const { return debut_ != nullptr && capacite_ > 0; }

  // taille octets alignés sur alignement (puissance de 2). nullptr si l'arène est pleine,
  // si taille vaut 0 ou si l'alignement est invalide.
  void* allouer(size_t taille, size_t alignement = 8);

  // Tableau de nombre éléments de type T (non initialisés). nullptr si pas assez de place.
  template <typename T>
  T* allouer(size_t nombre) {
    if (nombre == 0 || nombre > SIZE_MAX / sizeof(T)) return nullptr;
    return static_cast<T*>(allouer(nombre * sizeof(T), alignof(T)));
  }

  // Libère tout (sortie du jeu). Le pic est conservé.
  void vider() { position_ = 0; }

  size_t utilise() const { return position_; }
  size_t libre() const { return capacite_ - position_; }
  size_t capacite() const { return capacite_; }
  size_t pic() const { return pic_; }  // maximum utilisé depuis initialiser()

 private:
  uint8_t* debut_ = nullptr;
  size_t capacite_ = 0;
  size_t position_ = 0;
  size_t pic_ = 0;
};

}  // namespace noyau

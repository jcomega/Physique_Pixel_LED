#include "menu.h"

#include <Preferences.h>

#include "ini.h"

namespace noyau {

namespace {
constexpr size_t TAILLE_INI_MAX = 2048;
constexpr int16_t TAILLE_ICONE = 64;  // à l'écran (icône 32 x 32 agrandie x 2)
constexpr int16_t ICONE_X = (Ecran::LARGEUR - TAILLE_ICONE) / 2, ICONE_Y = 16;
const char* const NVS_ESPACE = "pixel";
const char* const NVS_DERNIER = "dernier";

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html)
const uint8_t COULEURS_JOUEURS[Reseau::MAX_JOUEURS][3] = {{255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};

// Lit tout le fichier dans l'arène (+ '\0' final) ; nullptr s'il est absent ou trop gros
char* lireTexte(Stockage& stockage, Arene& arene, const char* chemin) {
  const size_t taille = stockage.taille(chemin);
  if (taille == 0 || taille > TAILLE_INI_MAX) return nullptr;
  char* texte = arene.allouer<char>(taille + 1);
  if (!texte) return nullptr;
  const size_t lus = stockage.lire(chemin, reinterpret_cast<uint8_t*>(texte), taille);
  texte[lus] = '\0';
  return texte;
}
}  // namespace

void Menu::preparer(const DescriptionJeu* jeux, size_t nombre, Stockage& stockage, Arene& arene, Reseau& reseau) {
  jeux_ = jeux;
  nombre_ = nombre < MAX_JEUX ? nombre : MAX_JEUX;
  reseau_ = &reseau;

  Preferences nvs;
  char dernier[24] = "";
  if (nvs.begin(NVS_ESPACE, true)) {
    nvs.getString(NVS_DERNIER, dernier, sizeof(dernier));
    nvs.end();
  }

  selection_ = 0;
  for (size_t i = 0; i < nombre_; i++) {
    const DescriptionJeu& jeu = jeux_[i];
    if (strcmp(jeu.id, dernier) == 0) selection_ = i;
    strlcpy(noms_[i], jeu.nom, sizeof(noms_[i]));
    icones_[i] = formats::ImageRaw{};
    if (!stockage.estMontee()) continue;

    char chemin[64];
    const char* fichierIcone = "icone.raw";
    snprintf(chemin, sizeof(chemin), "/jeux/%s/jeu.ini", jeu.id);
    char* texte = lireTexte(stockage, arene, chemin);
    formats::LecteurIni ini;
    if (texte && ini.analyser(texte)) {
      strlcpy(noms_[i], ini.texte("nom", jeu.nom), sizeof(noms_[i]));
      fichierIcone = ini.texte("icone", fichierIcone);
    }
    snprintf(chemin, sizeof(chemin), "/jeux/%s/%s", jeu.id, fichierIcone);
    const size_t taille = stockage.taille(chemin);
    if (taille > formats::TAILLE_ENTETE_RAW && taille <= formats::TAILLE_ENTETE_RAW + 64 * 64 * 2) {
      uint8_t* donnees = static_cast<uint8_t*>(arene.allouer(taille, 4));
      formats::ImageRaw image;
      if (donnees && stockage.lire(chemin, donnees, taille) == taille &&
          formats::analyserRaw(donnees, taille, image) && image.largeur <= 64 && image.hauteur <= 64) {
        icones_[i] = image;
      }
    }
  }
  annoncer();
}

void Menu::memoriser(size_t indice) {
  if (indice >= nombre_) return;
  Preferences nvs;
  if (nvs.begin(NVS_ESPACE, false)) {
    nvs.putString(NVS_DERNIER, jeux_[indice].id);
    nvs.end();
  }
}

void Menu::annoncer() {
  if (!reseau_ || nombre_ == 0) return;
  char texte[64];
  snprintf(texte, sizeof(texte), "Menu : %s (%u/%u) — ◀ ▶ puis Valider", noms_[selection_],
           (unsigned)(selection_ + 1), (unsigned)nombre_);
  reseau_->texteTous(texte);
}

int Menu::evenement(const Evenement& e) {
  if (nombre_ == 0) return -1;
  switch (e.type) {
    case TypeEvenement::Gauche:
    case TypeEvenement::Haut:
      selection_ = (selection_ + nombre_ - 1) % nombre_;
      annoncer();
      break;
    case TypeEvenement::Droite:
    case TypeEvenement::Bas:
      selection_ = (selection_ + 1) % nombre_;
      annoncer();
      break;
    case TypeEvenement::Valider:
      return (int)selection_;
    case TypeEvenement::Connexion:
      annoncer();  // le nouveau téléphone voit tout de suite où en est le menu
      break;
    default:
      break;
  }
  return -1;
}

void Menu::dessiner(Ecran& ecran) {
  auto& g = ecran.gfx();
  const uint16_t jaune = g.color565(255, 200, 0), blanc = g.color565(255, 255, 255), gris = g.color565(90, 90, 90);
  g.setTextSize(1);
  g.setTextColor(jaune);
  g.setCursor(37, 3);
  g.print("PIXEL LED");
  if (nombre_ == 0) {
    g.setTextColor(blanc);
    g.setCursor(22, 60);
    g.print("AUCUN JEU");
    return;
  }

  // Icône agrandie (chaque pixel -> carré), ou carré coloré avec l'initiale
  const formats::ImageRaw& icone = icones_[selection_];
  if (icone.pixels) {
    const int16_t echelle = TAILLE_ICONE / (icone.largeur > icone.hauteur ? icone.largeur : icone.hauteur);
    const int16_t x0 = ICONE_X + (TAILLE_ICONE - icone.largeur * echelle) / 2;
    const int16_t y0 = ICONE_Y + (TAILLE_ICONE - icone.hauteur * echelle) / 2;
    for (int16_t y = 0; y < icone.hauteur; y++) {
      for (int16_t x = 0; x < icone.largeur; x++) {
        const uint16_t c = icone.pixels[y * icone.largeur + x];
        if (c) g.fillRect(x0 + x * echelle, y0 + y * echelle, echelle, echelle, c);  // noir = fond déjà effacé
      }
    }
  } else {
    const uint8_t teinte = (selection_ * 70) % 256;  // une couleur par jeu
    g.fillRoundRect(ICONE_X, ICONE_Y, TAILLE_ICONE, TAILLE_ICONE, 8,
                    g.color565(80 + teinte / 2, 60 + (255 - teinte) / 3, 160));
    g.setTextSize(5);
    g.setTextColor(blanc);
    g.setCursor(ICONE_X + 18, ICONE_Y + 15);
    g.print((char)toupper(noms_[selection_][0]));
    g.setTextSize(1);
  }

  // Flèches (s'il y a plusieurs jeux), nom centré, position
  if (nombre_ > 1) {
    const int16_t ym = ICONE_Y + TAILLE_ICONE / 2;
    g.fillTriangle(6, ym, 14, ym - 8, 14, ym + 8, blanc);
    g.fillTriangle(Ecran::LARGEUR - 7, ym, Ecran::LARGEUR - 15, ym - 8, Ecran::LARGEUR - 15, ym + 8, blanc);
  }
  const int16_t largeurNom = (int16_t)strlen(noms_[selection_]) * 6;
  g.setTextColor(blanc);
  g.setCursor((Ecran::LARGEUR - largeurNom) / 2, 88);
  g.print(noms_[selection_]);
  char position[12];
  snprintf(position, sizeof(position), "%u/%u", (unsigned)(selection_ + 1), (unsigned)nombre_);
  g.setTextColor(gris);
  g.setCursor((Ecran::LARGEUR - (int16_t)strlen(position) * 6) / 2, 100);
  g.print(position);

  // Wi-Fi de la maison, en haut à droite : vert = reliée, orange = connexion ou nouvel essai prévu,
  // rouge = box sur un autre canal ; rien si aucun réseau n'est enregistré
  if (reseau_) {
    uint16_t couleurWifi = 0;
    switch (reseau_->etatMaison()) {
      case wifimaison::Etat::RELIE: couleurWifi = g.color565(64, 255, 64); break;
      case wifimaison::Etat::CONNEXION:
      case wifimaison::Etat::ATTENTE: couleurWifi = g.color565(255, 140, 0); break;
      case wifimaison::Etat::MAUVAIS_CANAL: couleurWifi = g.color565(255, 40, 40); break;
      case wifimaison::Etat::AUCUN: break;
    }
    if (couleurWifi) {
      static const char* const ICONE_WIFI[] = {".#######.", "#.......#", "..#####..", ".#.....#.",
                                               "...###...", ".........", "....#...."};
      for (int16_t y = 0; y < 7; y++)
        for (int16_t x = 0; x < 9; x++)
          if (ICONE_WIFI[y][x] == '#') g.drawPixel(117 + x, 2 + y, couleurWifi);
    }
  }

  // Joueurs : pastille pleine = connecté
  for (uint8_t j = 1; j <= Reseau::MAX_JOUEURS; j++) {
    const uint8_t* rvb = COULEURS_JOUEURS[j - 1];
    const uint16_t c = g.color565(rvb[0], rvb[1], rvb[2]);
    const int16_t x = 4 + (j - 1) * 10;
    if (reseau_ && reseau_->connecte(j)) {
      g.fillRect(x, 117, 7, 7, c);
    } else {
      g.drawRect(x, 117, 7, 7, c);
    }
  }
  g.setTextColor(gris);
  g.setCursor(50, 117);
  g.print("WIFI PixelLED");
}

}  // namespace noyau

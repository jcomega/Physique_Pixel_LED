// Tests unitaires de lib/formats (WAV, réglages .ini, niveaux texte, images .raw).
// Sur le Mac : pio test -e native   |   Sur la carte : pio test -e diag_capteurs
#include <unity.h>
#include "texte.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include "ini.h"
#include "melangeur.h"
#include "niveau.h"
#include "raw.h"
#include "wav.h"

using namespace formats;

void setUp() {}
void tearDown() {}

// ---------- Fabrication d'en-têtes de test ----------
namespace {
void ecrire16(std::vector<uint8_t>& v, uint16_t x) {
  v.push_back(x & 0xFF);
  v.push_back(x >> 8);
}
void ecrire32(std::vector<uint8_t>& v, uint32_t x) {
  for (int i = 0; i < 4; i++) v.push_back((x >> (8 * i)) & 0xFF);
}
void ecrireTexte(std::vector<uint8_t>& v, const char* t) { v.insert(v.end(), t, t + 4); }

void blocFmt(std::vector<uint8_t>& v, uint16_t format, uint16_t canaux, uint32_t freq, uint16_t bits) {
  ecrireTexte(v, "fmt ");
  ecrire32(v, 16);
  ecrire16(v, format);
  ecrire16(v, canaux);
  ecrire32(v, freq);
  ecrire32(v, freq * canaux * bits / 8);  // octets par seconde
  ecrire16(v, canaux * bits / 8);         // octets par trame
  ecrire16(v, bits);
}
void blocData(std::vector<uint8_t>& v, uint32_t taille) {
  ecrireTexte(v, "data");
  ecrire32(v, taille);
}
std::vector<uint8_t> entete() {
  std::vector<uint8_t> v;
  ecrireTexte(v, "RIFF");
  ecrire32(v, 0);  // taille totale : non vérifiée
  ecrireTexte(v, "WAVE");
  return v;
}
}  // namespace

// ---------- En-tête ----------
void test_wav_mono_valide() {
  auto v = entete();
  blocFmt(v, 1, 1, 22050, 16);
  blocData(v, 44100);
  InfoWav info;
  TEST_ASSERT_TRUE(analyserWav(v.data(), v.size(), info));
  TEST_ASSERT_EQUAL_UINT32(22050, info.frequence);
  TEST_ASSERT_EQUAL_UINT16(1, info.canaux);
  TEST_ASSERT_EQUAL_UINT16(16, info.bits);
  TEST_ASSERT_EQUAL_UINT32(44, info.debutDonnees);  // en-tête classique : 44 octets
  TEST_ASSERT_EQUAL_UINT32(44100, info.tailleDonnees);
  TEST_ASSERT_EQUAL_UINT32(22050, info.trames());
}

void test_wav_stereo_avec_bloc_list() {
  auto v = entete();
  blocFmt(v, 1, 2, 44100, 16);
  ecrireTexte(v, "LIST");  // bloc d'informations (titre…) ajouté par certains logiciels
  ecrire32(v, 5);          // taille impaire : un octet de remplissage suit
  for (int i = 0; i < 6; i++) v.push_back('x');
  blocData(v, 4000);
  InfoWav info;
  TEST_ASSERT_TRUE(analyserWav(v.data(), v.size(), info));
  TEST_ASSERT_EQUAL_UINT16(2, info.canaux);
  TEST_ASSERT_EQUAL_UINT32(44 + 14, info.debutDonnees);
  TEST_ASSERT_EQUAL_UINT32(1000, info.trames());
}

void test_wav_gros_bloc_de_remplissage() {
  // Cas des fichiers exportés sur Mac : bloc FLLR qui place les échantillons à 4096 octets
  auto v = entete();
  blocFmt(v, 1, 1, 22050, 16);
  const uint32_t remplissage = 4096 - (uint32_t)v.size() - 8 - 8;
  ecrireTexte(v, "FLLR");
  ecrire32(v, remplissage);
  v.resize(v.size() + remplissage, 0);
  blocData(v, 18478);
  InfoWav info;
  TEST_ASSERT_TRUE(analyserWav(v.data(), v.size(), info));
  TEST_ASSERT_EQUAL_UINT32(4096, info.debutDonnees);
  TEST_ASSERT_EQUAL_UINT32(9239, info.trames());
}

void test_wav_taille_de_bloc_aberrante() {
  // Taille de bloc énorme : refus propre, sans boucle infinie
  auto v = entete();
  blocFmt(v, 1, 1, 22050, 16);
  ecrireTexte(v, "JUNK");
  ecrire32(v, 0xFFFFFFF0u);
  InfoWav info;
  TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
}

void test_wav_refuses() {
  InfoWav info;
  {
    auto v = entete();
    blocFmt(v, 3, 1, 22050, 32);  // flottant
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 1, 22050, 8);  // 8 bits
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 1, 96000, 16);  // fréquence trop haute
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 3, 22050, 16);  // 3 canaux
    blocData(v, 100);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocFmt(v, 1, 1, 22050, 16);  // pas de bloc data
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    auto v = entete();
    blocData(v, 100);  // data avant fmt
    blocFmt(v, 1, 1, 22050, 16);
    TEST_ASSERT_FALSE(analyserWav(v.data(), v.size(), info));
  }
  {
    const uint8_t mp3[16] = {'I', 'D', '3', 3, 0};  // autre format
    TEST_ASSERT_FALSE(analyserWav(mp3, sizeof(mp3), info));
  }
}

// ---------- Conversion de fréquence ----------
void test_48k_stereo_identique() {
  Reechantillonneur r;
  r.configurer(48000, 2);
  int16_t entree[2 * 10], sortie[2 * 20];
  for (int i = 0; i < 20; i++) entree[i] = (int16_t)(i * 100 - 900);
  const size_t n = r.convertir(entree, 10, sortie, 20);
  TEST_ASSERT_EQUAL(9, n);  // la dernière trame attend le bloc suivant
  TEST_ASSERT_EQUAL_INT16_ARRAY(entree, sortie, 2 * 9);
}

void test_16k_vers_48k() {
  Reechantillonneur r;
  r.configurer(16000, 1);
  int16_t entree[300];
  for (int i = 0; i < 300; i++) entree[i] = 1234;  // signal constant
  std::vector<int16_t> sortie(2 * r.tramesSortieMax(300));
  const size_t n = r.convertir(entree, 300, sortie.data(), sortie.size() / 2);
  TEST_ASSERT_INT_WITHIN(3, 3 * 299, (int)n);  // trois fois plus de trames
  for (size_t i = 0; i < 2 * n; i++) TEST_ASSERT_EQUAL_INT16(1234, sortie[i]);
}

void test_44k1_vers_48k_nombre_de_trames() {
  Reechantillonneur r;
  r.configurer(44100, 2);
  std::vector<int16_t> entree(2 * 4410, 0);
  std::vector<int16_t> sortie(2 * r.tramesSortieMax(4410));
  size_t total = 0;
  for (int bloc = 0; bloc < 10; bloc++)  // 1 seconde en 10 blocs
    total += r.convertir(entree.data(), 441, sortie.data(), sortie.size() / 2);
  TEST_ASSERT_INT_WITHIN(2, 48000 / 10, (int)total);
}

void test_mono_copie_sur_les_deux_voies() {
  Reechantillonneur r;
  r.configurer(48000, 1);
  const int16_t entree[5] = {100, -200, 300, -400, 500};
  int16_t sortie[2 * 8];
  const size_t n = r.convertir(entree, 5, sortie, 8);
  TEST_ASSERT_EQUAL(4, n);
  for (size_t i = 0; i < n; i++) {
    TEST_ASSERT_EQUAL_INT16(entree[i], sortie[2 * i]);
    TEST_ASSERT_EQUAL_INT16(entree[i], sortie[2 * i + 1]);
  }
}

void test_decoupage_en_blocs_sans_effet() {
  // Une rampe convertie d'un coup ou par blocs de tailles variées donne le même résultat
  std::vector<int16_t> entree(1000);
  for (int i = 0; i < 1000; i++) entree[i] = (int16_t)(i * 30 - 15000);

  Reechantillonneur r1;
  r1.configurer(22050, 1);
  std::vector<int16_t> d1(2 * r1.tramesSortieMax(1000));
  const size_t n1 = r1.convertir(entree.data(), 1000, d1.data(), d1.size() / 2);

  Reechantillonneur r2;
  r2.configurer(22050, 1);
  std::vector<int16_t> d2(2 * r2.tramesSortieMax(1000));
  std::vector<int16_t> tampon(2 * r2.tramesSortieMax(400));
  const size_t tailles[] = {1, 7, 400, 92, 250, 250};  // total 1000
  size_t pos = 0, n2 = 0;
  for (size_t t : tailles) {
    const size_t n = r2.convertir(entree.data() + pos, t, tampon.data(), tampon.size() / 2);
    memcpy(d2.data() + 2 * n2, tampon.data(), n * 4);
    n2 += n;
    pos += t;
  }
  TEST_ASSERT_EQUAL(n1, n2);
  TEST_ASSERT_EQUAL_INT16_ARRAY(d1.data(), d2.data(), 2 * n1);
}

void test_sortie_jamais_debordee() {
  Reechantillonneur r;
  r.configurer(8000, 1);
  int16_t entree[100] = {0};
  int16_t sortie[2 * 10 + 2] = {0};
  sortie[20] = 77;  // sentinelle juste après la place autorisée
  sortie[21] = 77;
  const size_t n = r.convertir(entree, 100, sortie, 10);
  TEST_ASSERT_EQUAL(10, n);
  TEST_ASSERT_EQUAL_INT16(77, sortie[20]);
  TEST_ASSERT_EQUAL_INT16(77, sortie[21]);
}

// ---------- Réglages .ini ----------
void test_ini_lecture() {
  char texte[] =
      "\xEF\xBB\xBF# Réglages de la table\r\n"
      "nom = Labyrinthe  \r\n"
      "\r\n"
      "  volume=70\r\n"
      "; autre commentaire\r\n"
      "luminosite=200\r\n"
      "sons = oui\r\n"
      "ligne sans egal\r\n"
      "titre=Le jeu = super";  // dernière ligne sans retour à la ligne, « = » dans la valeur
  LecteurIni ini;
  TEST_ASSERT_TRUE(ini.analyser(texte));
  TEST_ASSERT_EQUAL(5, ini.nombre());
  TEST_ASSERT_EQUAL_STRING("Labyrinthe", ini.texte("nom"));
  TEST_ASSERT_EQUAL_STRING("Labyrinthe", ini.texte("NOM"));  // sans tenir compte des majuscules
  TEST_ASSERT_EQUAL(70, ini.entier("volume", 0));
  TEST_ASSERT_EQUAL(200, ini.entier("luminosite", 0));
  TEST_ASSERT_TRUE(ini.booleen("sons", false));
  TEST_ASSERT_EQUAL_STRING("Le jeu = super", ini.texte("titre"));
}

void test_ini_valeurs_par_defaut() {
  char texte[] = "volume=fort\nactif=peut-etre\nvide=\n";
  LecteurIni ini;
  TEST_ASSERT_TRUE(ini.analyser(texte));
  TEST_ASSERT_EQUAL_STRING("?", ini.texte("absente", "?"));
  TEST_ASSERT_EQUAL(70, ini.entier("volume", 70));     // pas un nombre
  TEST_ASSERT_EQUAL(-5, ini.entier("absente", -5));
  TEST_ASSERT_TRUE(ini.booleen("actif", true));        // ni oui ni non
  TEST_ASSERT_FALSE(ini.booleen("absente", false));
  TEST_ASSERT_EQUAL_STRING("", ini.texte("vide", "?"));  // présente mais vide
  TEST_ASSERT_EQUAL(3, ini.entier("vide", 3));
}

void test_ini_derniere_valeur_et_limite() {
  char texte[] = "volume=10\nvolume=-20\n";
  LecteurIni ini;
  TEST_ASSERT_TRUE(ini.analyser(texte));
  TEST_ASSERT_EQUAL(-20, ini.entier("volume", 0));  // la dernière l'emporte

  char gros[40 * 8 + 1] = {};
  for (int i = 0; i < 40; i++) {
    char ligne[9];
    snprintf(ligne, sizeof(ligne), "c%02d=%02d\n", i, i);
    strcat(gros, ligne);
  }
  TEST_ASSERT_FALSE(ini.analyser(gros));  // 40 clés > 32
  TEST_ASSERT_EQUAL(LecteurIni::MAX_CLES, ini.nombre());
  TEST_ASSERT_EQUAL(31, ini.entier("c31", -1));
  TEST_ASSERT_EQUAL(-1, ini.entier("c32", -1));
}

// ---------- Niveaux texte ----------
void test_niveau_lecture() {
  char texte[] =
      "# légende: # mur, . vide, S départ, E arrivée (a=b dans un commentaire)\r\n"
      "\r\n"
      "largeur=5 hauteur=3 case=8\r\n"
      "#####\r\n"
      "#S.E#\r\n"
      "#####\r\n"
      "suite ignoree\n";
  Niveau n;
  TEST_ASSERT_TRUE(n.analyser(texte));
  TEST_ASSERT_EQUAL(5, n.largeur());
  TEST_ASSERT_EQUAL(3, n.hauteur());
  TEST_ASSERT_EQUAL(8, n.entier("case", 0));
  TEST_ASSERT_EQUAL(-1, n.entier("absente", -1));
  TEST_ASSERT_EQUAL_CHAR('#', n.cellule(0, 0));
  TEST_ASSERT_EQUAL_CHAR('S', n.cellule(1, 1));
  TEST_ASSERT_EQUAL_CHAR('E', n.cellule(3, 1));
  TEST_ASSERT_EQUAL_CHAR('#', n.cellule(4, 2));
  TEST_ASSERT_EQUAL_CHAR('\0', n.cellule(5, 0));  // hors grille
  TEST_ASSERT_EQUAL_CHAR('\0', n.cellule(0, -1));
}

void test_niveau_en_tete_sur_plusieurs_lignes() {
  char texte[] = "largeur=2\nhauteur=2\nab\ncd";  // dernière ligne sans retour à la ligne
  Niveau n;
  TEST_ASSERT_TRUE(n.analyser(texte));
  TEST_ASSERT_EQUAL_CHAR('d', n.cellule(1, 1));
}

void test_niveau_refuses() {
  Niveau n;
  {
    char t[] = "largeur=3 hauteur=2\n###\n##\n";  // ligne trop courte
    TEST_ASSERT_FALSE(n.analyser(t));
  }
  {
    char t[] = "largeur=3 hauteur=3\n###\n###\n";  // grille trop courte
    TEST_ASSERT_FALSE(n.analyser(t));
  }
  {
    char t[] = "hauteur=1\n###\n";  // largeur manquante
    TEST_ASSERT_FALSE(n.analyser(t));
  }
  {
    char t[] = "largeur=200 hauteur=1\nx\n";  // trop grand
    TEST_ASSERT_FALSE(n.analyser(t));
  }
  {
    char t[] = "bonjour\nlargeur=1 hauteur=1\nx\n";  // texte avant l'en-tête
    TEST_ASSERT_FALSE(n.analyser(t));
  }
  {
    char t[] = "largeur=1 hauteur=1 mot\nx\n";  // mot sans « = » dans l'en-tête
    TEST_ASSERT_FALSE(n.analyser(t));
  }
  TEST_ASSERT_EQUAL(0, n.largeur());  // niveau vide après un refus
}

// ---------- Images .raw ----------
void test_raw_lecture() {
  alignas(2) uint8_t f[4 + 2 * 3 * 2] = {2, 0, 3, 0};  // 2 x 3 pixels
  f[4] = 0x00;
  f[5] = 0xF8;  // premier pixel rouge pur (0xF800)
  f[14] = 0x1F;
  f[15] = 0x00;  // dernier pixel bleu pur (0x001F)
  ImageRaw img;
  TEST_ASSERT_TRUE(analyserRaw(f, sizeof(f), img));
  TEST_ASSERT_EQUAL(2, img.largeur);
  TEST_ASSERT_EQUAL(3, img.hauteur);
  TEST_ASSERT_EQUAL_HEX16(0xF800, img.pixels[0]);
  TEST_ASSERT_EQUAL_HEX16(0x001F, img.pixels[5]);
}

void test_raw_refuses() {
  alignas(2) uint8_t f[4 + 32 * 32 * 2 + 2] = {32, 0, 32, 0};
  ImageRaw img;
  TEST_ASSERT_TRUE(analyserRaw(f, 2052, img));        // icône 32 x 32
  TEST_ASSERT_FALSE(analyserRaw(f, 2048, img));       // sans en-tête (taille fausse)
  TEST_ASSERT_FALSE(analyserRaw(f, 2054, img));       // octets en trop
  TEST_ASSERT_FALSE(analyserRaw(f, 3, img));          // trop court
  f[0] = 0;
  f[1] = 0;
  TEST_ASSERT_FALSE(analyserRaw(f, 4, img));          // largeur nulle
  TEST_ASSERT_FALSE(analyserRaw(f + 1, 4, img));      // tampon mal aligné
  TEST_ASSERT_NULL(img.pixels);
}

// ---------- Lancement ----------
// ---------- Mélangeur ----------
// Position de lecture (bouche de l'assistant) : en échantillons du son, même quand il arrive petit à petit
void test_melangeur_position() {
  Melangeur m;
  int16_t son[100] = {};
  int16_t sortie[2 * 40];
  TEST_ASSERT_EQUAL_UINT32(0, m.position(0));  // rien ne joue
  m.jouer(0, son, 20, 24000, 1, 1, false);      // 24 kHz : 1 échantillon pour 2 trames de sortie
  m.allonger(0, 20, true);                      // la suite viendra
  m.remplir(sortie, 20);
  TEST_ASSERT_EQUAL_UINT32(10, m.position(0));
  m.remplir(sortie, 40);                        // rattrapée : attend en silence au bout
  TEST_ASSERT_TRUE(m.active(0));
  TEST_ASSERT_EQUAL_UINT32(20, m.position(0));
  m.allonger(0, 100, false);                    // la fin est arrivée
  m.remplir(sortie, 40);
  TEST_ASSERT_EQUAL_UINT32(40, m.position(0));
  TEST_ASSERT_EQUAL_UINT32(0, m.position(3));   // autre voix : rien
  for (int k = 0; k < 4; k++) m.remplir(sortie, 40);
  TEST_ASSERT_FALSE(m.active(0));
  TEST_ASSERT_EQUAL_UINT32(0, m.position(0));   // finie
}

void test_melangeur_silence_et_son_simple() {
  Melangeur m;
  int16_t sortie[16];
  memset(sortie, 0x55, sizeof(sortie));
  m.remplir(sortie, 8);
  for (int k = 0; k < 16; k++) TEST_ASSERT_EQUAL_INT16(0, sortie[k]);  // rien : silence
  TEST_ASSERT_FALSE(m.actif());
  const int16_t son[4] = {100, -200, 300, -400};  // mono 48 kHz : recopié sur les 2 canaux
  m.jouer(0, son, 4, 48000, 1);
  TEST_ASSERT_TRUE(m.actif());
  m.remplir(sortie, 2);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, m.progression(0));
  m.remplir(sortie + 4, 6);
  const int16_t attendu[16] = {100, 100, -200, -200, 300, 300, -400, -400, 0, 0, 0, 0, 0, 0, 0, 0};
  TEST_ASSERT_EQUAL_INT16_ARRAY(attendu, sortie, 16);
  TEST_ASSERT_FALSE(m.actif());  // fini tout seul
}

void test_melangeur_frequence_et_vitesse() {
  Melangeur m;
  const int16_t son[4] = {0, 100, 200, 300};
  int16_t sortie[16];
  m.jouer(1, son, 4, 24000, 1);  // 24 kHz : 2 trames de sortie par trame, interpolées
  m.remplir(sortie, 4);
  TEST_ASSERT_EQUAL_INT16(0, sortie[0]);
  TEST_ASSERT_EQUAL_INT16(50, sortie[2]);
  TEST_ASSERT_EQUAL_INT16(100, sortie[4]);
  TEST_ASSERT_EQUAL_INT16(150, sortie[6]);
  m.jouer(1, son, 4, 48000, 1);
  m.regler(1, 1, 2);  // vitesse 2 : une trame sur deux, fini en 2 trames
  m.remplir(sortie, 3);
  TEST_ASSERT_EQUAL_INT16(0, sortie[0]);
  TEST_ASSERT_EQUAL_INT16(200, sortie[2]);
  TEST_ASSERT_EQUAL_INT16(0, sortie[4]);
  TEST_ASSERT_FALSE(m.active(1));
}

void test_melangeur_boucle_volume_stereo() {
  Melangeur m;
  const int16_t son[3] = {1000, 2000, 3000};
  int16_t sortie[16];
  m.jouer(2, son, 3, 48000, 1, 0.5f, true);  // en boucle, moitié du volume
  m.remplir(sortie, 7);
  const int16_t attendu[7] = {500, 1000, 1500, 500, 1000, 1500, 500};
  for (int k = 0; k < 7; k++) TEST_ASSERT_EQUAL_INT16(attendu[k], sortie[k * 2]);
  TEST_ASSERT_TRUE(m.active(2));  // une boucle ne s'arrête pas seule
  m.arreter(2);
  TEST_ASSERT_FALSE(m.actif());
  const int16_t stereo[4] = {10, -10, 20, -20};  // 2 trames stéréo : canaux séparés
  m.jouer(3, stereo, 2, 48000, 2);
  m.remplir(sortie, 2);
  const int16_t attenduStereo[4] = {10, -10, 20, -20};
  TEST_ASSERT_EQUAL_INT16_ARRAY(attenduStereo, sortie, 4);
}

void test_melangeur_somme_bornee() {
  Melangeur m;
  const int16_t fort[2] = {30000, -30000};
  int16_t sortie[4];
  m.jouer(0, fort, 2, 48000, 1);
  m.jouer(1, fort, 2, 48000, 1);
  m.remplir(sortie, 2);
  TEST_ASSERT_EQUAL_INT16(32767, sortie[0]);  // pas de retournement
  TEST_ASSERT_EQUAL_INT16(-32768, sortie[2]);
  m.jouer(0, nullptr, 0, 48000, 1);  // son vide : voix arrêtée
  TEST_ASSERT_FALSE(m.active(0));
  m.jouer(9, fort, 2, 48000, 1);  // voix inexistante : ignorée
  m.regler(-1, 1, 1);
}

void test_champ_texte() {
  char t[40];
  TEST_ASSERT_TRUE(formats::champTexte("{\"model\":\"text\", \"text\" : \" Qu\\u00e9bec \\\"ici\\\"\\n\",\"x\":1}", "text", t, sizeof(t)));
  TEST_ASSERT_EQUAL_STRING(" Qu\xC3\xA9" "bec \"ici\" ", t);
  TEST_ASSERT_FALSE(formats::champTexte("{\"texte\":\"a\"}", "text", t, sizeof(t)));
  TEST_ASSERT_FALSE(formats::champTexte("{\"text\":12}", "text", t, sizeof(t)));
  char court[4];
  TEST_ASSERT_TRUE(formats::champTexte("{\"text\":\"abcdef\"}", "text", court, sizeof(court)));
  TEST_ASSERT_EQUAL_STRING("abc", court);
}

// Listes du quiz : le n-ième champ d'un nom donné, et les champs vrai / faux
void test_champ_texte_rang() {
  const char* json = "{\"questions\": [{\"question\": \"Un ?\", \"reponse\": \"un\"},"
                     " {\"question\":\"Deux ?\",\"reponse\":\"deux\"}]}";
  char t[16];
  TEST_ASSERT_TRUE(formats::champTexte(json, "question", t, sizeof(t), 0));
  TEST_ASSERT_EQUAL_STRING("Un ?", t);
  TEST_ASSERT_TRUE(formats::champTexte(json, "question", t, sizeof(t), 1));
  TEST_ASSERT_EQUAL_STRING("Deux ?", t);
  TEST_ASSERT_TRUE(formats::champTexte(json, "reponse", t, sizeof(t), 1));
  TEST_ASSERT_EQUAL_STRING("deux", t);
  TEST_ASSERT_FALSE(formats::champTexte(json, "question", t, sizeof(t), 2));  // il n'y en a que 2
  TEST_ASSERT_EQUAL_STRING("", t);
  TEST_ASSERT_EQUAL(2, formats::compterChamps(json, "question"));
  TEST_ASSERT_EQUAL(0, formats::compterChamps(json, "questions_"));
}

void test_champ_booleen() {
  const char* json = "{\"verdicts\":[{\"numero\":1,\"ok\": true},{\"numero\":2,\"ok\" :false,\"raison\":\"ok\"}]}";
  bool v = false;
  TEST_ASSERT_TRUE(formats::champBooleen(json, "ok", v, 0));
  TEST_ASSERT_TRUE(v);
  TEST_ASSERT_TRUE(formats::champBooleen(json, "ok", v, 1));  // « ok » en valeur de « raison » : ignoré
  TEST_ASSERT_FALSE(v);
  TEST_ASSERT_FALSE(formats::champBooleen(json, "ok", v, 2));
  TEST_ASSERT_FALSE(formats::champBooleen("{\"ok\":\"true\"}", "ok", v, 0));  // texte, pas un booléen
}

void test_echapper_json() {
  char t[32];
  TEST_ASSERT_EQUAL(13, formats::echapperJson("dit \"a\\b\"\n", t, sizeof(t)));
  TEST_ASSERT_EQUAL_STRING("dit \\\"a\\\\b\\\" ", t);
  char court[4];
  TEST_ASSERT_EQUAL(2, formats::echapperJson("ab\"cd", court, sizeof(court)));  // pas d'échappement coupé
  TEST_ASSERT_EQUAL_STRING("ab", court);
}

void test_flux_base64_en_morceaux() {
  // « Pixel » puis « LED » (chaque champ a son remplissage), « audio_data » en valeur ignoré
  const char* flux = "event: audio_data\ndata: {\"type\":\"audio_data\",\"audio_data\":\"UGl4ZWw=\"}\n\n"
                     "data: {\"audio_data\" : \"IExF\\/w==\"}\n";
  for (size_t pas = 1; pas <= 7; pas++) {
    formats::FluxBase64 f("audio_data");
    uint8_t o[32];
    size_t n = 0;
    for (size_t i = 0; i < strlen(flux); i += pas)
      n = f.donner(flux + i, strlen(flux) - i < pas ? strlen(flux) - i : pas, o, n, sizeof(o));
    TEST_ASSERT_EQUAL(9, n);  // « Pixel » + « LE » + 0xFF
    TEST_ASSERT_EQUAL_MEMORY("Pixel LE\xFF", o, 9);
  }
  formats::FluxBase64 f("audio_data");
  uint8_t court[3];
  TEST_ASSERT_EQUAL(3, f.donner(flux, strlen(flux), court, 0, sizeof(court)));
}

void test_melangeur_attend_la_suite() {
  static const int16_t son[4] = {100, 200, 300, 400};
  Melangeur m;
  int16_t sortie[8];
  m.jouer(0, son, 2, 48000, 1);
  m.allonger(0, 2, true);  // la suite arrivera
  m.remplir(sortie, 4);
  TEST_ASSERT_TRUE(m.active(0));
  TEST_ASSERT_EQUAL_INT16(200, sortie[2]);
  TEST_ASSERT_EQUAL_INT16(0, sortie[4]);  // rattrapé : silence
  m.allonger(0, 4, false);  // le reste est arrivé, c'est tout
  m.remplir(sortie, 4);
  TEST_ASSERT_EQUAL_INT16(300, sortie[0]);
  TEST_ASSERT_EQUAL_INT16(400, sortie[2]);
  TEST_ASSERT_FALSE(m.active(0));
}

void test_sans_accents() {
  char t[64];
  formats::sansAccents("\xC3\x87\x61 co\xC3\xBBte l\xE2\x80\x99\xC5\x93uf\xE2\x80\xA6 \xF0\x9F\x98\x80!", t, sizeof(t));
  TEST_ASSERT_EQUAL_STRING("Ca coute l'oeuf... !", t);
}

void test_couper_lignes() {
  char l[4][11];
  TEST_ASSERT_EQUAL(4, formats::couperLignes("  Le ciel est bleu   aujourd'hui", l, 4));
  TEST_ASSERT_EQUAL_STRING("Le ciel", l[0]);
  TEST_ASSERT_EQUAL_STRING("est bleu", l[1]);
  TEST_ASSERT_EQUAL_STRING("aujourd'hu", l[2]);
  TEST_ASSERT_EQUAL_STRING("i", l[3]);
  TEST_ASSERT_EQUAL(1, formats::couperLignes("abcde fghij", l, 1));
}

void test_entete_wav_relu() {
  uint8_t f[ENTETE_WAV + 8] = {};
  ecrireEnteteWav(f, 16000, 1, 8);
  InfoWav info;
  TEST_ASSERT_TRUE(analyserWav(f, sizeof(f), info));
  TEST_ASSERT_EQUAL_UINT32(16000, info.frequence);
  TEST_ASSERT_EQUAL_UINT16(1, info.canaux);
  TEST_ASSERT_EQUAL_UINT32(ENTETE_WAV, info.debutDonnees);
  TEST_ASSERT_EQUAL_UINT32(8, info.tailleDonnees);
}

int lancerTests() {
  UNITY_BEGIN();
  RUN_TEST(test_champ_texte);
  RUN_TEST(test_champ_texte_rang);
  RUN_TEST(test_champ_booleen);
  RUN_TEST(test_echapper_json);
  RUN_TEST(test_flux_base64_en_morceaux);
  RUN_TEST(test_melangeur_attend_la_suite);
  RUN_TEST(test_sans_accents);
  RUN_TEST(test_couper_lignes);
  RUN_TEST(test_entete_wav_relu);
  RUN_TEST(test_wav_mono_valide);
  RUN_TEST(test_wav_stereo_avec_bloc_list);
  RUN_TEST(test_wav_gros_bloc_de_remplissage);
  RUN_TEST(test_wav_taille_de_bloc_aberrante);
  RUN_TEST(test_wav_refuses);
  RUN_TEST(test_48k_stereo_identique);
  RUN_TEST(test_16k_vers_48k);
  RUN_TEST(test_44k1_vers_48k_nombre_de_trames);
  RUN_TEST(test_mono_copie_sur_les_deux_voies);
  RUN_TEST(test_decoupage_en_blocs_sans_effet);
  RUN_TEST(test_sortie_jamais_debordee);
  RUN_TEST(test_ini_lecture);
  RUN_TEST(test_ini_valeurs_par_defaut);
  RUN_TEST(test_ini_derniere_valeur_et_limite);
  RUN_TEST(test_niveau_lecture);
  RUN_TEST(test_niveau_en_tete_sur_plusieurs_lignes);
  RUN_TEST(test_niveau_refuses);
  RUN_TEST(test_raw_lecture);
  RUN_TEST(test_raw_refuses);
  RUN_TEST(test_melangeur_silence_et_son_simple);
  RUN_TEST(test_melangeur_frequence_et_vitesse);
  RUN_TEST(test_melangeur_boucle_volume_stereo);
  RUN_TEST(test_melangeur_somme_bornee);
  RUN_TEST(test_melangeur_position);
  return UNITY_END();
}

#ifdef ARDUINO
// Sur la carte : les tests tournent au démarrage, résultat sur le port série
#include <Arduino.h>
void setup() {
  delay(2000);  // laisse le temps au port série USB de s'ouvrir
  lancerTests();
}
void loop() {}
#else
// Sur le Mac : programme normal
int main() { return lancerTests(); }
#endif

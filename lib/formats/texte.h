#pragma once
// Textes échangés avec un service en ligne et affichés à l'écran, sans allocation :
// lecture d'un champ JSON, retrait des accents (la police n'en a pas), découpe en lignes.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace formats {

namespace detail {
inline int chiffreHexa(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
// Ajoute le caractère (code < 0x10000) en UTF-8 s'il tient en entier
inline void ajouterUtf8(char* sortie, size_t taille, size_t& n, unsigned code) {
  const size_t l = code < 0x80 ? 1 : (code < 0x800 ? 2 : 3);
  if (n + l >= taille) return;
  if (l == 1) {
    sortie[n++] = (char)code;
  } else if (l == 2) {
    sortie[n++] = (char)(0xC0 | (code >> 6));
    sortie[n++] = (char)(0x80 | (code & 0x3F));
  } else {
    sortie[n++] = (char)(0xE0 | (code >> 12));
    sortie[n++] = (char)(0x80 | ((code >> 6) & 0x3F));
    sortie[n++] = (char)(0x80 | (code & 0x3F));
  }
}
}  // namespace detail

namespace detail {
// Début de la valeur du champ « "nom": … » numéro rang (0 = le premier), espaces sautés ; nullptr si absent
inline const char* valeurChamp(const char* json, const char* nom, int rang) {
  const size_t longueur = strlen(nom);
  for (const char* p = json; (p = strchr(p, '"')) != nullptr; p++) {
    if (strncmp(p + 1, nom, longueur) != 0 || p[1 + longueur] != '"') continue;
    const char* v = p + longueur + 2;
    while (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t') v++;
    if (*v != ':') continue;  // « nom » était une valeur
    v++;
    while (*v == ' ' || *v == '\n' || *v == '\r' || *v == '\t') v++;
    if (rang-- == 0) return v;
  }
  return nullptr;
}
}  // namespace detail

// Valeur texte du champ « "nom": "…" » numéro rang (0 = le premier ; listes du quiz), échappements
// décodés, \uXXXX en UTF-8, coupée à taille - 1 octets. false si le champ est absent ou n'est pas un texte.
inline bool champTexte(const char* json, const char* nom, char* sortie, size_t taille, int rang = 0) {
  if (taille == 0) return false;
  sortie[0] = '\0';
  const char* v = detail::valeurChamp(json, nom, rang);
  if (!v || *v != '"') return false;
  size_t n = 0;
  for (v++; *v && *v != '"'; v++) {
    if (*v != '\\') {
      if (n + 1 < taille) sortie[n++] = *v;
      continue;
    }
    v++;
    if (!*v) break;
    if (*v == 'u') {
      unsigned code = 0;
      int i = 0;
      for (; i < 4 && detail::chiffreHexa(v[1]) >= 0; i++) code = code * 16 + detail::chiffreHexa(*++v);
      if (i == 4 && (code < 0xD800 || code > 0xDFFF)) detail::ajouterUtf8(sortie, taille, n, code);
    } else if (n + 1 < taille) {
      sortie[n++] = (*v == 'n' || *v == 't' || *v == 'r') ? ' ' : *v;
    }
  }
  sortie[n] = '\0';
  return true;
}

// Champ « "nom": true / false » numéro rang. false si absent ou si ce n'est pas un booléen.
inline bool champBooleen(const char* json, const char* nom, bool& valeur, int rang = 0) {
  const char* v = detail::valeurChamp(json, nom, rang);
  if (!v) return false;
  if (strncmp(v, "true", 4) == 0) valeur = true;
  else if (strncmp(v, "false", 5) == 0) valeur = false;
  else return false;
  return true;
}

// Nombre de champs « "nom": … » (éléments d'une liste)
inline int compterChamps(const char* json, const char* nom) {
  int n = 0;
  while (detail::valeurChamp(json, nom, n)) n++;
  return n;
}

// UTF-8 -> ASCII : lettres accentuées sans accent, guillemets et apostrophes simples, le reste retiré
inline void sansAccents(const char* utf8, char* sortie, size_t taille) {
  if (taille == 0) return;
  size_t n = 0;
  auto ajouter = [&](const char* s) {
    while (*s && n + 1 < taille) sortie[n++] = *s++;
  };
  const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8);
  while (*p) {
    unsigned code = *p;
    int suite = 0;
    if (code >= 0xF0) code &= 0x07, suite = 3;
    else if (code >= 0xE0) code &= 0x0F, suite = 2;
    else if (code >= 0xC0) code &= 0x1F, suite = 1;
    for (p++; suite > 0 && (*p & 0xC0) == 0x80; suite--) code = (code << 6) | (*p++ & 0x3F);
    if (code < 0x80) {
      const char c[2] = {(char)code, '\0'};
      ajouter(c);
    } else if (code >= 0xC0 && code <= 0xFF) {
      // À Á Â Ã Ä Å Æ Ç È É Ê Ë Ì Í Î Ï Ð Ñ Ò Ó Ô Õ Ö × Ø Ù Ú Û Ü Ý Þ ß, puis les minuscules
      static const char MAJ[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs";
      static const char MIN[] = "aaaaaaaceeeeiiiidnooooo/ouuuuyty";
      const char c[2] = {code < 0xE0 ? MAJ[code - 0xC0] : MIN[code - 0xE0], '\0'};
      ajouter(c);
    } else if (code == 0x152) {
      ajouter("OE");
    } else if (code == 0x153) {
      ajouter("oe");
    } else if (code == 0x2018 || code == 0x2019) {
      ajouter("'");
    } else if (code == 0x201C || code == 0x201D || code == 0xAB || code == 0xBB) {
      ajouter("\"");
    } else if (code == 0x2013 || code == 0x2014) {
      ajouter("-");
    } else if (code == 0x2026) {
      ajouter("...");
    } else if (code == 0xA0 || code == 0x202F) {
      ajouter(" ");
    }
  }
  sortie[n] = '\0';
}

// Décode au fil de l'eau tous les champs « "nom":"<base64>" » d'un flux JSON reçu en morceaux
// quelconques (événements d'une réponse envoyée petit à petit). Les autres caractères (« \/ » du
// JSON, « = ») sont sautés.
class FluxBase64 {
 public:
  explicit FluxBase64(const char* nom) : nom_(nom) {}
  void recommencer() { *this = FluxBase64(nom_); }

  // Ajoute à sortie (déjà `n` octets sur `taille`) ce que contient le morceau ; retourne le nouveau n
  size_t donner(const char* morceau, size_t longueur, uint8_t* sortie, size_t n, size_t taille) {
    for (size_t k = 0; k < longueur; k++) {
      const char c = morceau[k];
      if (dedans_) {
        if (c == '"') {
          dedans_ = false;
          vus_ = 0;
          continue;
        }
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+') v = 62;
        else if (c == '/') v = 63;
        else continue;
        bits_ = (bits_ << 6) | v;
        nbBits_ += 6;
        if (nbBits_ >= 8) {
          nbBits_ -= 8;
          if (n < taille) sortie[n++] = (uint8_t)(bits_ >> nbBits_);
        }
        continue;
      }
      chercher(c);
    }
    return n;
  }

 private:
  // Automate : "nom" puis : puis " (espaces permis autour des deux-points)
  void chercher(char c) {
    const size_t l = strlen(nom_);
    if (vus_ == 0) {
      if (c == '"') vus_ = 1;
    } else if (vus_ <= l) {
      if (c == nom_[vus_ - 1]) vus_++;
      else vus_ = c == '"' ? 1 : 0;
    } else if (vus_ == l + 1) {
      vus_ = c == '"' ? l + 2 : 0;
    } else if (c == ' ') {
      return;
    } else if (vus_ == l + 2) {
      vus_ = c == ':' ? l + 3 : (c == '"' ? 1 : 0);
    } else if (c == '"') {
      dedans_ = true;
      bits_ = 0;
      nbBits_ = 0;
    } else {
      vus_ = 0;
    }
  }

  const char* nom_;
  size_t vus_ = 0;  // caractères du début de champ reconnus
  bool dedans_ = false;
  uint32_t bits_ = 0;
  int nbBits_ = 0;
};

// Texte -> contenu d'une chaîne JSON (guillemets, barres obliques et caractères de contrôle
// échappés), coupé à taille - 1. Retourne le nombre d'octets écrits.
inline size_t echapperJson(const char* texte, char* sortie, size_t taille) {
  if (taille == 0) return 0;
  size_t n = 0;
  for (; *texte; texte++) {
    const char c = (unsigned char)*texte < 0x20 ? ' ' : *texte;
    const bool echappe = c == '"' || c == '\\';
    if (n + (echappe ? 2 : 1) >= taille) break;
    if (echappe) sortie[n++] = '\\';
    sortie[n++] = c;
  }
  sortie[n] = '\0';
  return n;
}

// Range le texte dans lignes[] (L - 1 caractères par ligne), coupé entre les mots ; un mot plus
// long qu'une ligne est coupé. Retourne le nombre de lignes (maxLignes au plus, la suite ignorée).
template <size_t L>
int couperLignes(const char* texte, char (*lignes)[L], int maxLignes) {
  constexpr size_t largeur = L - 1;
  int n = 0;
  while (n < maxLignes) {
    while (*texte == ' ') texte++;
    if (!*texte) break;
    size_t fin = 0;
    while (texte[fin] && fin < largeur) fin++;
    if (texte[fin] && texte[fin] != ' ') {  // au milieu d'un mot : on recule à l'espace précédent
      size_t espace = fin;
      while (espace > 0 && texte[espace] != ' ') espace--;
      if (espace > 0) fin = espace;
    }
    size_t longueur = fin;
    while (longueur > 0 && texte[longueur - 1] == ' ') longueur--;
    memcpy(lignes[n], texte, longueur);
    lignes[n][longueur] = '\0';
    n++;
    texte += fin;
  }
  return n;
}

}  // namespace formats

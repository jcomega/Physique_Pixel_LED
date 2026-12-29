// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "aventure_partie.h"

#include <cmath>
#include <initializer_list>

namespace aventure {

using namespace pixelroad;

namespace {
constexpr float ECART_LIEUX = 40;  // px : un autre lieu devient actif quand il est nettement plus proche
}

float vitesseTank(Sol sol) {
  switch (sol) {
    case Sol::GRANDE_ROUTE: return 54;
    case Sol::ROUTE:
    case Sol::PONT: return 52;
    case Sol::CHEMIN:
    case Sol::BETON: return 50;
    case Sol::SABLE:
    case Sol::NEIGE: return 43;
    default: return 46;
  }
}

void Partie::commencer(const Monde& monde, uint32_t graine, const Lieu* lieux, int nb, uint8_t gagnes, const Base& base) {
  monde_ = &monde;
  lieux_ = lieux;
  postes_ = nullptr;
  nb_ = nb;
  gagnes_ = gagnes;
  nbGardiens_ = -1;
  base_ = base;
  sorti_ = -1;
  etatCristal_ = EtatCristal::EN_PLACE;
  decor_.murs(base.x, base.y, BASE_DEMI_L, BASE_DEMI_H);
  volcan_ = volcanEteint_ = grotte_ = false;
  versCratere_ = false;
  cratere_ = nullptr;
  decor_.cratere(nullptr);
  decor_.sansMontagne();
  graine_ = graine;
  duree_ = 0;
  retours_ = -1;
  decor_.reconstruire();
  chercherMagasins();
  butin_.commencer(monde, base.x, base.y, lieux_, nb_);
  pieces_ = 0;
  bouclier_ = false;
  tirage_ = graine * 2654435761u | 1;
  repartir();
}

void Partie::commencer(const Monde& monde, uint32_t graine, const Lieu& cristal, const Base& base, int nbGardiens) {
  unique_ = cristal;
  commencer(monde, graine, &unique_, 1, 0, base);
  nbGardiens_ = nbGardiens > MAX_GARDIENS ? MAX_GARDIENS : nbGardiens;
  combat_.retirerGardiens();
  gardiens_[0] = tours_[0] = 0xFF;
  activer(0);
}

void Partie::viserVolcan(const Lieu& volcan, bool versCratere) {
  versCratere_ = versCratere;
  unique_ = volcan;
  lieux_ = &unique_;
  nb_ = 1;
  volcan_ = true;
  volcanEteint_ = surSeuil_ = false;
  combat_.retirerGardiens();
  gardiens_[0] = tours_[0] = 0xFF;
  actif_ = sorti_ = -1;
  etatCristal_ = EtatCristal::EN_PLACE;
  chercherMagasins();  // loin du volcan
  butin_.eviter(lieux_, nb_);
  for (int k = 0; postes_ && k < postes_->nb(); k++)  // l'île les recouvre
    if (hypotf(postes_->poste(k).x - volcan.x, postes_->poste(k).y - volcan.y) < ILE_RAYON + 30) postes_->ouvrir(k);
  decor_.montagne(volcan.x, volcan.y, grotte_ = false);
  choisirLieu();
}

void Partie::entrerCratere(Cratere& cratere) {
  cratere_ = &cratere;
  cratere.relever();
  boss_.commencer();
  for (auto& c : coffresBoss_) c = {};
  coffrePris_ = 0;
  avantBouclier_ = PREMIER_BOUCLIER_S;
  volcan_ = volcanEteint_ = grotte_ = surSeuil_ = false;
  lieux_ = nullptr;
  nb_ = 0;
  actif_ = sorti_ = -1;
  etatCristal_ = EtatCristal::EN_PLACE;
  etat_ = Etat::COURSE;
  ameliorations_ = ameliorations(gagnes_);
  vies_ = ameliorations_.limites.vies;
  reste_ = ralenti_ = recul_ = 0;
  renforts_ = 0;
  pontLeve_ = contactConnu_ = dansLaLave_ = glisse_ = false;
  depuisBrulure_ = depuisCoup_ = depuisDepannage_ = 100;
  depannages_ = 0;
  evenements_ = 0;
  quitterPoste();
  postes_ = nullptr;
  decor_.forteresse(nullptr);
  decor_.sansMontagne();
  decor_.cratere(&cratere, &boss_);
  lave_.remplir(CENTRE_CRATERE, CENTRE_CRATERE, CASES_CRATERE, [&](int i, int j) { return cratere.lave(i, j); });
  lave_.dansCratere(&cratere);
  combat_.commencer(graine_ + retours_);
  combat_.limites(ameliorations_.limites);
  combat_.affronter(&boss_);
  police_.commencer(*monde_);
  region_ = Region::DESERT;
  tank_.vx = tank_.vy = 0;
  placer(ENTREE_CRATERE_X, ENTREE_CRATERE_Y, 0);
}

void Partie::continuer() {
  if (etat_ != Etat::GAGNEE) return;
  etat_ = Etat::COURSE;
  etatCristal_ = EtatCristal::EN_PLACE;
  depuisDepart_ = 0;
  combat_.retirerGardiens();  // ceux du cristal gagné
  combat_.poursuite(false);
  combat_.zone(0, 0, 0);
  actif_ = -1;
  combat_.retirerTours();
  pontLeve_ = false;
  decor_.forteresse(nullptr);
  lave_.commencer(graine_ + retours_, tank_.x, tank_.y);
  choisirLieu();
}

float Partie::distanceCristal() const { return hypotf(tank_.x - cristal_.x, tank_.y - cristal_.y); }
float Partie::distanceBase() const { return hypotf(tank_.x - base_.dx, tank_.y - base_.dy); }

void Partie::repartir() {
  retours_++;
  if (cratere_) return entrerCratere(*cratere_);
  if (cristalPorte()) {
    if (enFuite()) {
      sorti_ = -1;
      etatCristal_ = EtatCristal::EN_PLACE;
    } else {
      etatCristal_ = EtatCristal::TOMBE;
      cristal_.x = tank_.x;
      cristal_.y = tank_.y;
    }
  }
  ameliorations_ = ameliorations(gagnes_);
  etat_ = Etat::ATTENTE;
  vies_ = ameliorations_.limites.vies;
  reste_ = depuisDepart_ = 0;
  avantEmbuscade_ = PREMIERE_EMBUSCADE_S;
  depuisBrulure_ = depuisCoup_ = 100;
  depuisDepannage_ = 100;
  depannages_ = 0;
  contactConnu_ = false;
  dansLaLave_ = false;
  evenements_ = 0;
  decor_.forteresse(nullptr);
  placer(base_.dx, base_.dy, 3.14159265f);  // dos au château
  lave_.commencer(graine_ + retours_, tank_.x, tank_.y);
  combat_.commencer(graine_ + retours_);
  combat_.paix(base_.dx, base_.dy, RAYON_PAIX);
  combat_.limites(ameliorations_.limites);
  police_.commencer(*monde_);
  combat_.surveiller(&police_);
  combat_.recolter(&butin_);
  entree_.armee = true;
  enVille_ = 0;
  for (auto& x : pontsX_) x = 1e9f;
  quitterPoste();
  for (auto& g : gardiens_) g = 0xFF;
  for (auto& t : tours_) t = 0xFF;
  actif_ = -1;
  choisirLieu();
}

// Les deux derniers : le genre le plus récent, et un autre selon le lieu. Au volcan : un tireur et un kamikaze. Jamais de gros
Genre Partie::genreGardien(int lieu, int g, int nb) const {
  const int n = nbCristaux(gagnes_), genres = n < (int)Genre::TIREUR ? n : (int)Genre::TIREUR, rang = nb - 1 - g;
  if (rang >= 2 || rang >= genres) return Genre::TANK;
  return rang == 0 ? (Genre)genres : (Genre)(1 + (volcan_ ? 2 : lieu) % (genres - 1));
}

// Ils s'arrêtent dès que le joueur est sorti ; une porte prise par la lave ou un tank : la suivante
void Partie::envoyerRenforts(float dt) {
  if (renforts_ <= 0) return;
  const Parcours& p = lieux_[actif_].parcours;
  if (!p.enceinteEn(tank_.x, tank_.y)) {
    renforts_ = 0;
    return;
  }
  if ((avantRenfort_ -= dt) > 0) return;
  for (int k = 0; k < MAX_RENFORTS; k++) {
    const Point& s = p.sorties[(prochaineSortie_ + k) % MAX_RENFORTS];
    if (lave_.etat(Lave::caseDe(s.x), Lave::caseDe(s.y)) >= Lave::ANNONCEE || !combat_.degage(s.x, s.y) ||
        hypotf(s.x - tank_.x, s.y - tank_.y) < 24)
      continue;
    combat_.ajouterGardien(MAX_GARDIENS, s.x, s.y, p.postes[1][0].x, p.postes[1][0].y);
    prochaineSortie_ = (prochaineSortie_ + k + 1) % MAX_RENFORTS;
    renforts_--;
    avantRenfort_ = ENTRE_RENFORTS_S;
    evenements_ |= EVT_RENFORT;
    return;
  }
}

void Partie::chercherMagasins() {
  magasins_.commencer(*monde_, base_.x, base_.y, lieux_, nb_, postes_);
  decor_.batiments(nullptr, nullptr, 0, 0, 0);
}

void Partie::suivreMagasins() {
  if (!magasins_.suivre(tank_.x, tank_.y)) butin_.suivre(tank_.x, tank_.y);  // une seule recherche par image
  Magasin m[Decor::MAX_BATIMENTS];
  const int n = magasins_.proches(tank_.x, tank_.y, BLOC_MAGASIN / 2, m, Decor::MAX_BATIMENTS);
  float x[Decor::MAX_BATIMENTS], y[Decor::MAX_BATIMENTS];
  int nb = 0;
  for (int k = 0; k < n; k++) {
    // Trouvé sous le tank (rare : après un dépannage) : pas de murs tant qu'il y est
    if (sousLeTank(m[k], tank_.x, tank_.y, RAYON_TANK)) continue;
    x[nb] = m[k].x;
    y[nb++] = m[k].y;
  }
  decor_.batiments(x, y, nb, MAGASIN_DEMI_L, MAGASIN_DEMI_H);
}

void Partie::quitterPoste() {
  poste_ = -1;
  coupsBarriere_ = 0;
  decor_.barriere(0, 0, 0, 0);
  combat_.retirerSentinelle();
}

void Partie::minerPonts() {
  constexpr int COTE = 5, PAS = 16;  // cases autour du tank ; points le long d'une route
  caseMinee_ = (caseMinee_ + 1) % (COTE * COTE);
  const int32_t i = (int32_t)floorf(tank_.x / CASE) - COTE / 2 + caseMinee_ % COTE;
  const int32_t j = (int32_t)floorf(tank_.y / CASE) - COTE / 2 + caseMinee_ / COTE;
  for (Axe axe : {HORIZONTALE, VERTICALE}) {
    Route r;
    if (!monde_->route(i, j, axe, r)) continue;
    bool avant = false;
    float ax = 0, ay = 0;
    for (int n = 0; n <= PAS; n++) {
      float x, y;
      Monde::point(r, (float)n / PAS, x, y);
      const bool pont = monde_->sol(x, y) == Sol::PONT;
      if (n && pont != avant) {  // une entrée, entre les deux points
        const float ex = (x + ax) / 2, ey = (y + ay) / 2, d = hypotf(x - ax, y - ay) * (pont ? -1 : 1);
        const float ux = (x - ax) / d, uy = (y - ay) / d;  // en s'éloignant du pont
        const float cote = ((n ^ i ^ j) & 1) ? MINE_COTE : -MINE_COTE;
        const float mx = ex + ux * MINE_AVANT_PONT - uy * cote, my = ey + uy * MINE_AVANT_PONT + ux * cote;
        const float loin = hypotf(mx - tank_.x, my - tank_.y);
        bool connu = false;
        for (int k = 0; k < PONTS_CONNUS; k++) connu |= hypotf(ex - pontsX_[k], ey - pontsY_[k]) < 12;
        const Sol s = monde_->sol(mx, my);
        if (!connu && loin > MINE_PONT_MIN && loin < MINE_PONT_MAX && s != Sol::EAU && s != Sol::PONT && combat_.miner(mx, my)) {
          pontsX_[prochainPont_] = ex;
          pontsY_[prochainPont_] = ey;
          prochainPont_ = (prochainPont_ + 1) % PONTS_CONNUS;
        }
      }
      avant = pont;
      ax = x;
      ay = y;
    }
  }
}

// En ville, sauf dans la zone du cristal et près de la base ; ailleurs, les patrouilles s'en vont
void Partie::suivrePolice(float dt, bool calme) {
  if (region_ == Region::VILLE && !calme) {
    enVille_ += dt;
  } else {
    enVille_ = 0;
    if (police_.nombre() == 0) return;
    police_.abandonner();
  }
  police_.actualiser(dt, tank_, enVille_ > 0 ? enVille_ + PREMIERE_PATROUILLE_S - POLICE_ARRIVE_S : 0);
  if (depuisCoup_ < INTOUCHABLE_S || etat_ != Etat::COURSE || !police_.capture(tank_)) return;
  depuisCoup_ = 0;
  evenements_ |= EVT_ARRETE;
  encaisser();
}

// Le poste fermé le plus proche : sa barrière et sa sentinelle n'existent que quand le tank approche. Sentinelle
// détruite : la barrière s'ouvre. Barrière détruite : la sentinelle quitte son poste et poursuit le joueur
void Partie::suivrePoste() {
  if (!postes_) return;
  if (poste_ < 0) {
    const int k = postes_->proche(tank_.x, tank_.y, POSTE_ACTIF);
    if (k < 0) return;
    const Poste& p = postes_->poste(k);
    if (!combat_.ajouterSentinelle(p.tx, p.ty, atan2f(p.x - p.tx, p.ty - p.y))) return;
    decor_.barriere(p.x, p.y, p.demiL(), p.demiH());
    poste_ = k;
    return;
  }
  const Poste& p = postes_->poste(poste_);
  coupsBarriere_ += combat_.coupsBarriere();
  const bool cassee = coupsBarriere_ >= VIES_BARRIERE;
  if (cassee || !combat_.sentinelle()) {
    if (cassee) {
      combat_.libererSentinelle();
      combat_.eclater(p.x, p.y);
    }
    postes_->ouvrir(poste_);
    evenements_ |= EVT_POSTE;
    quitterPoste();
  } else if (hypotf(tank_.x - p.x, tank_.y - p.y) > POSTE_OUBLIE) {
    quitterPoste();
  }
}

bool Partie::dansZone() const {
  return actif_ >= 0 && hypotf(tank_.x - lieux_[actif_].x, tank_.y - lieux_[actif_].y) <= RAYON_ZONE;
}

void Partie::choisirLieu() {
  if (cristalPorte() && !horsZone_) return;  // il s'enfuit
  auto loin = [this](int k) { return hypotf(tank_.x - lieux_[k].x, tank_.y - lieux_[k].y); };
  int meilleur = -1;
  for (int k = 0; k < nb_; k++)
    if ((volcan_ || !(gagnes_ >> (int)lieux_[k].region & 1)) && (meilleur < 0 || loin(k) < loin(meilleur))) meilleur = k;
  if (meilleur < 0 || meilleur == actif_ || (actif_ >= 0 && loin(meilleur) > loin(actif_) - ECART_LIEUX)) return;
  activer(meilleur);
}

void Partie::activer(int k) {
  if (actif_ >= 0 && actif_ != k) {
    gardiens_[actif_] &= combat_.retirerGardiens();
    if (lieux_[actif_].parcours.forteresse) tours_[actif_] &= combat_.retirerTours();
  }
  combat_.retirerTours();
  actif_ = k;
  const Lieu& l = lieux_[k];
  pontLeve_ = false;
  renforts_ = 0;
  if (l.parcours.forteresse)
    for (int t = 0; t < MAX_TOURS; t++) {
      if (k == sorti_ || !(tours_[k] >> t & 1)) continue;
      combat_.ajouterTour(t, l.parcours.tours[t].x, l.parcours.tours[t].y);
      pontLeve_ = true;
    }
  lave_.garder(l.x, l.y, l.parcours, pontLeve_);
  decor_.forteresse(&l.parcours, pontLeve_);
  combat_.zone(l.x, l.y, RAYON_GARDE);
  combat_.poursuite(k == sorti_);
  if (k == sorti_) {  // cristal pris : la lave y reste réveillée
    lave_.eveiller();
    return;
  }
  if (sorti_ < 0) cristal_ = l;
  const int nb = volcan_ ? MAX_GARDIENS : nbGardiens_ >= 0 ? nbGardiens_ : gardiensPour(gagnes_);
  for (int g = 0; g < nb; g++) {
    const Point* p = l.parcours.postes[g];
    if (gardiens_[k] >> g & 1) combat_.ajouterGardien(g, p[0].x, p[0].y, p[1].x, p[1].y, genreGardien(k, g, nb));
  }
  if (volcan_) {
    combat_.ajouterChef(l.x - RONDE_CHEF, l.y + DEVANT_CHEF, l.x + RONDE_CHEF, l.y + DEVANT_CHEF);
    grotte_ = false;
    decor_.montagne(l.x, l.y, false);
  }
}

void Partie::placer(float x, float y, float angle) {
  tank_ = Voiture();
  tank_.x = x;
  tank_.y = y;
  tank_.angle = angle;
  vitesse_ = 0;
  decor_.commencer(*monde_, x, y);
  sol_ = decor_.sol(x, y);
}

void Partie::perdreVie() {
  if (--vies_ > 0) return;
  etat_ = Etat::FINI;
  evenements_ |= EVT_FIN;
  tank_.vx = tank_.vy = vitesse_ = 0;
}

void Partie::encaisser() {
  if (cratere_ && boss_.actif() && boss_.zone() == ZoneBoss::DETRUIT) return;  // il explose : c'est gagné
  if (!bouclier_) return perdreVie();
  bouclier_ = false;
  evenements_ |= EVT_BOUCLIER;
}

bool Partie::entreBoutique() {
  Magasin m[4];
  const int n = magasins_.proches(tank_.x, tank_.y, 2 * MAGASIN_DEMI_L, m, 4);
  bool dedans = false;
  for (int k = 0; k < n; k++) dedans |= surZone(m[k], tank_.x, tank_.y);
  if (!entree_.entre(dedans) || etat_ != Etat::COURSE) return false;
  tank_.vx = tank_.vy = vitesse_ = 0;
  return true;
}

Achat Partie::acheter(Article a) {
  const int prix = prixArticle(a);
  if (pieces_ < prix) return Achat::PAS_ASSEZ;
  const bool coeur = vies_ < ameliorations_.limites.vies, munitions = combat_.manque();
  const bool special = !combat_.mega() && !combat_.rafale();
  switch (a) {
    case Article::COEUR:
      if (!coeur) return Achat::INUTILE;
      vies_++;
      break;
    case Article::MUNITIONS:
      if (!munitions) return Achat::INUTILE;
      combat_.recharger();
      break;
    case Article::MEGA:
      if (!combat_.donnerMega()) return Achat::INUTILE;
      break;
    case Article::BOUCLIER:
      if (bouclier_) return Achat::INUTILE;
      bouclier_ = true;
      break;
    case Article::MYSTERE: {
      // Seulement ce qui sert ; des pièces (2 à 8) toujours possibles
      Surprise choix[5];
      int n = 0;
      if (coeur) choix[n++] = Surprise::COEUR;
      if (munitions) choix[n++] = Surprise::MUNITIONS;
      if (special) choix[n++] = Surprise::MEGA;
      if (!bouclier_) choix[n++] = Surprise::BOUCLIER;
      choix[n++] = Surprise::PIECES;
      auto hasard = [this](uint32_t max) {
        tirage_ ^= tirage_ << 13;
        tirage_ ^= tirage_ >> 17;
        tirage_ ^= tirage_ << 5;
        return tirage_ % max;
      };
      surprise_ = choix[hasard(n)];
      if (surprise_ == Surprise::COEUR) vies_++;
      else if (surprise_ == Surprise::MUNITIONS) combat_.recharger();
      else if (surprise_ == Surprise::MEGA) combat_.donnerMega();
      else if (surprise_ == Surprise::BOUCLIER) bouclier_ = true;
      else pieces_ += 2 + (int)hasard(7);
      break;
    }
  }
  pieces_ -= prix;
  return Achat::OK;
}

bool Partie::tirer() { return etat_ == Etat::COURSE && combat_.tirer(tank_); }
bool Partie::poserMine() { return etat_ == Etat::COURSE && combat_.poser(tank_, decor_, lave_); }

bool Partie::memeCote(float x, float y) const {
  const float dx = x - tank_.x, dy = y - tank_.y, d = hypotf(dx, dy);
  for (float r = 8; r < d; r += 4)  // le tank peut être au bord de la lave
    if (lave_.brule(tank_.x + dx * r / d, tank_.y + dy * r / d)) return false;
  return true;
}

bool Partie::sur(float x, float y, int marge) {
  // Dans un parcours : ne fait pas passer un mur
  if ((cratere_ || (lave_.mode() == ModeLave::GARDE && dansZone())) && !memeCote(x, y)) return false;
  if (enFuite() && hypotf(x - lieux_[actif_].x, y - lieux_[actif_].y) > RAYON_ZONE - 16) return false;  // pas pour s'enfuir
  if (actif_ >= 0 && lieux_[actif_].parcours.enceinteEn(x, y) != lieux_[actif_].parcours.enceinteEn(tank_.x, tank_.y))
    return false;  // ne fait ni entrer dans la forteresse ni en sortir
  if (decor_.surIle(x, y) != decor_.surIle(tank_.x, tank_.y)) return false;  // l'île : seulement par le pont
  if (poste_ >= 0 && !postes_->poste(poste_).memeCote(tank_.x, tank_.y, x, y)) return false;  // ne fait pas passer la barrière
  const int32_t ci = Lave::caseDe(x), cj = Lave::caseDe(y);
  for (int32_t j = -marge; j <= marge; j++)
    for (int32_t i = -marge; i <= marge; i++)
      if (lave_.etat(ci + i, cj + j) >= Lave::ANNONCEE) return false;
  if (!combat_.degage(x, y)) return false;
  constexpr float D = 4;  // la place de repartir
  return libre(x, y) && libre(x + D, y) && libre(x - D, y) && libre(x, y + D) && libre(x, y - D);
}

bool Partie::depanner() {
  if (etat_ != Etat::COURSE || !contactConnu_ || depuisDepannage_ < DELAI_DEPANNAGE_S) return false;
  if (depuisContact_ > DEPANNAGE_APRES_CONTACT_S &&
      hypotf(tank_.x - xContact_, tank_.y - yContact_) >= DEPANNAGE_PRES_DU_CHOC)
    return false;
  // Redemandé peu après : plus loin du point précédent à chaque fois
  const bool encore = depannages_ > 0 && depuisDepannage_ < DEPANNAGE_REPETE_S;
  const float ecart = encore ? fminf(depannages_ * ECART_DEPANNAGES, ECART_DEPANNAGES_MAX) : 0;
  auto tropPres = [&](float x, float y) { return ecart > 0 && hypotf(x - xDepannage_, y - yDepannage_) < ecart; };
  auto poser = [this, encore](float x, float y, float angle) {
    const float ecart = remainderf(angle - tank_.angle, 2 * 3.14159265f);  // sens de la route le plus proche du sien
    if (fabsf(ecart) > 1.5707963f) angle += 3.14159265f;
    placer(x, y, angle);
    xDepannage_ = x;
    yDepannage_ = y;
    depannages_ = encore ? depannages_ + 1 : 1;
    depuisDepannage_ = 0;
    contactConnu_ = false;
  };
  const int32_t ci = (int32_t)floorf(tank_.x / CASE), cj = (int32_t)floorf(tank_.y / CASE);
  constexpr int POINTS = 8;  // par route : environ tous les 8 px
  // Du plus proche au plus loin, par anneaux de 8 px : d'abord le milieu d'une route (pas un pont)
  auto surRoute = [&](float debut, float fin) {
    if (cratere_) return false;
    const int32_t rayon = (int32_t)ceilf(fin / CASE);
    for (float r = debut; r < fin; r += 8)
      for (int32_t j = cj - rayon; j <= cj + rayon; j++)
        for (int32_t i = ci - rayon; i <= ci + rayon; i++)
          for (Axe axe : {HORIZONTALE, VERTICALE}) {
            Route route;
            if (!monde_->route(i, j, axe, route)) continue;
            for (int n = 0; n <= POINTS; n++) {
              const float u = (float)n / POINTS;
              float x, y, ax, ay, bx, by;
              Monde::point(route, u, x, y);
              const float d = hypotf(x - tank_.x, y - tank_.y);
              if (d < r || d >= r + 8 || tropPres(x, y)) continue;
              const Sol s = monde_->sol(x, y);
              if (!estRoute(s) || s == Sol::PONT || !sur(x, y, MARGE_LAVE_DEPANNAGE)) continue;
              Monde::point(route, fmaxf(0, u - 0.03f), ax, ay);
              Monde::point(route, fminf(1, u + 0.03f), bx, by);
              poser(x, y, atan2f(bx - ax, ay - by));
              return true;
            }
          }
    return false;
  };
  auto partout = [&](float debut, float fin, int marge) {  // n'importe quel endroit sûr
    for (float r = debut; r < fin; r += 8)
      for (int k = 0; k < 16; k++) {
        const float a = k * 3.14159265f / 8, x = tank_.x + r * sinf(a), y = tank_.y - r * cosf(a);
        if (tropPres(x, y) || !sur(x, y, marge)) continue;
        poser(x, y, a);
        return true;
      }
    return false;
  };
  return surRoute(DEPANNAGE_MIN, DEPANNAGE_MAX) || partout(DEPANNAGE_MIN, DEPANNAGE_MAX, MARGE_LAVE_DEPANNAGE) ||
         surRoute(DEPANNAGE_MAX, DEPANNAGE_LOIN) || partout(DEPANNAGE_MAX, DEPANNAGE_LOIN, MARGE_LAVE_DEPANNAGE) ||
         partout(DEPANNAGE_MIN, DEPANNAGE_LOIN, 1);
}

void Partie::pas(const Commande& c) {
  if (etat_ == Etat::FINI || etat_ == Etat::GAGNEE) return;
  if (etat_ == Etat::ATTENTE) {
    if (fabsf(c.gaz) <= 0.1f && fabsf(c.volant) <= 0.1f) return;
    etat_ = Etat::COURSE;
    evenements_ |= EVT_DEPART;
  }
  duree_ += PAS_S;
  depuisDepart_ += PAS_S;
  depuisBrulure_ += PAS_S;
  depuisCoup_ += PAS_S;
  depuisContact_ += PAS_S;
  depuisDepannage_ += PAS_S;
  ralenti_ = fmaxf(0, ralenti_ - PAS_S);
  sol_ = decor_.surDalles(tank_.x, tank_.y) ? Sol::ROUTE : decor_.sol(tank_.x, tank_.y);
  dansLaLave_ = lave_.brule(tank_.x, tank_.y);
  if (dansLaLave_ && depuisBrulure_ >= ameliorations_.brulure) {
    depuisBrulure_ = 0;
    evenements_ |= EVT_BRULE;
    perdreVie();
    if (etat_ == Etat::FINI) return;
  }
  tank_.angle = fmodf(tank_.angle + c.volant * ROTATION_TANK * PAS_S, 2 * 3.14159265f);
  const float voulue = c.gaz * vitesseTank(sol_) * ameliorations_.vitesse * (dansLaLave_ ? LAVE_RALENTIT : 1) * (ralenti_ > 0 ? ARBRE_RALENTIT : 1) * (c.gaz < 0 ? RECUL_TANK : 1);
  const float dv = ACCELERATION_TANK * PAS_S;
  vitesse_ += fmaxf(-dv, fminf(dv, voulue - vitesse_));
  const float suit = !glisse_ ? 1 : fminf(1, PAS_S * (estRoute(sol_) ? ADHERENCE_VERGLAS : ADHERENCE_NEIGE));
  tank_.vx += (vitesse_ * sinf(tank_.angle) - tank_.vx) * suit;
  tank_.vy += (-vitesse_ * cosf(tank_.angle) - tank_.vy) * suit;
  if (tank_.vx * tank_.vx + tank_.vy * tank_.vy < 0.25f) return;
  float nx = tank_.x + tank_.vx * PAS_S, ny = tank_.y + tank_.vy * PAS_S;
  auto passe = [this](float x, float y) { return !combat_.gene(tank_.x, tank_.y, x, y) && decor_.libre(x, y, lave_, true); };
  if (!passe(nx, ny)) {  // glisse le long de l'obstacle, en x ou en y
    xContact_ = tank_.x;
    yContact_ = tank_.y;
    depuisContact_ = 0;
    contactConnu_ = true;
    if (passe(nx, tank_.y)) {
      ny = tank_.y;
      tank_.vy = 0;
    } else if (passe(tank_.x, ny)) {
      nx = tank_.x;
      tank_.vx = 0;
    } else {
      tank_.vx = tank_.vy = vitesse_ = 0;
      return;
    }
  }
  tank_.x = nx;
  tank_.y = ny;
}

// Cactus, arbres et buissons sous le tank (x, y) : écrasés, gardés pour le dessin (ecrases())
bool Partie::ecraser(float x, float y) {
  bool arbre = false;
  decor_.ecraser(x, y, [this, &arbre](float cx, float cy, TypeObjet type) {
    arbre |= type == TypeObjet::ARBRE || type == TypeObjet::SAPIN;
    if (nbEcrases_ == MAX_ECRASES_IMAGE) return;
    ecrasesType_[nbEcrases_] = type;
    ecrasesX_[nbEcrases_] = cx;
    ecrasesY_[nbEcrases_++] = cy;
  });
  return arbre;
}

void Partie::actualiser(float dt, const Commande& commande) {
  evenements_ = 0;
  nbEcrases_ = 0;
  gain_ = 0;
  coffre_ = false;
  coffrePris_ = 0;
  heurte_ = false;
  decor_.viderChutes();
  if (!monde_) return;
  if (etat_ != Etat::COURSE) ralenti_ = 0;
  if (dt > 0.1f) dt = 0.1f;
  if (!cratere_) {
    region_ = monde_->region(tank_.x, tank_.y);
    glisse_ = region_ == Region::NEIGE && !dansZone();
  }
  reste_ += dt;
  while (reste_ >= PAS_S) {
    pas(commande);
    reste_ -= PAS_S;
  }
  if (cratere_) {
    if (etat_ != Etat::COURSE) return;
    lave_.actualiser(dt, *monde_, tank_.x, tank_.y, tank_.vx, tank_.vy);
    combat_.actualiser(dt, *monde_, decor_, lave_, tank_, vies_, 0, 0, depuisCoup_ < INTOUCHABLE_S);
    suivreBoss(dt);
    return subir();
  }
  decor_.suivre(tank_.x, tank_.y);
  suivreMagasins();
  if (ecraser(tank_.x, tank_.y)) {
    if (ralenti_ <= 0) {
      vitesse_ *= ARBRE_RALENTIT;
      tank_.vx *= ARBRE_RALENTIT;
      tank_.vy *= ARBRE_RALENTIT;
    }
    ralenti_ = RALENTI_ARBRE_S;
    evenements_ |= EVT_ARBRE;
  }
  if (etat_ == Etat::GAGNEE) lave_.actualiser(dt, *monde_, tank_.x, tank_.y, 0, 0);
  if (etat_ != Etat::COURSE) return;
  lave_.actualiser(dt, *monde_, tank_.x, tank_.y, tank_.vx, tank_.vy);
  if ((gain_ = butin_.ramasser(tank_.x, tank_.y, &coffre_))) pieces_ += gain_;
  choisirLieu();
  const float dBase = distanceBase();
  if (volcan_ && distanceCristal() < RAYON_ZONE)  // les boules de feu
    lave_.jaillir(dt, *monde_, tank_.x, tank_.y, tank_.vx, tank_.vy, true);
  else if (region_ == Region::DESERT && dBase > RAYON_PAIX + JET_MAX)
    lave_.jaillir(dt, *monde_, tank_.x, tank_.y, tank_.vx, tank_.vy);
  if (volcan_ && actif_ >= 0) {
    if (!grotte_ && !combat_.chefVivant()) decor_.montagne(cristal_.x, cristal_.y, grotte_ = true);
    const float dy = tank_.y - cristal_.y;
    const bool seuil = fabsf(tank_.x - cristal_.x) < GROTTE_DEMI_L && dy < RAYON_TANK + 3 && dy > -GROTTE_FOND;
    if (seuil && !surSeuil_ && !grotte_) evenements_ |= EVT_GROTTE_FERMEE;
    surSeuil_ = seuil;
  }
  if (volcan_ && grotte_ && surSeuil_ && tank_.y < cristal_.y - GROTTE_ATTEINTE) {
    tank_.vx = tank_.vy = vitesse_ = 0;
    evenements_ |= EVT_VOLCAN;
    if (versCratere_) return;
    etat_ = Etat::GAGNEE;
    volcanEteint_ = true;
    lave_.eteindre();
    combat_.retirerGardiens();
    return;
  }
  const auto touche = [this](const Lieu& l) { return hypotf(tank_.x - l.x, tank_.y - l.y) < RAYON_TANK + TOUCHE_CRISTAL; };
  if (etatCristal_ == EtatCristal::TOMBE && touche(cristal_)) {
    etatCristal_ = EtatCristal::PORTE;
    cristal_ = lieux_[sorti_];
    horsZone_ = true;
    evenements_ |= EVT_CRISTAL_PRIS;
  } else if (!volcan_ && !cristalPorte() && actif_ >= 0 && enPlace(actif_) && touche(lieux_[actif_])) {
    sorti_ = actif_;
    cristal_ = lieux_[actif_];
    etatCristal_ = EtatCristal::PORTE;
    horsZone_ = false;
    lave_.eveiller();
    combat_.poursuite(true);
    renforts_ = lieux_[actif_].parcours.forteresse ? renfortsPour(gagnes_) : 0;
    avantRenfort_ = PREMIER_RENFORT_S;
    prochaineSortie_ = 0;
    evenements_ |= EVT_CRISTAL_PRIS;
  } else if (cristalPorte() && !horsZone_ && !dansZone()) {  // la lave reste réveillée derrière lui
    horsZone_ = true;
    evenements_ |= EVT_SORTI;
  }
  if (dBase < RAYON_DEPOT) {
    if (cristalPorte()) {
      etatCristal_ = EtatCristal::DEPOSE;
      etat_ = Etat::GAGNEE;
      gagnes_ |= 1 << (int)cristal_.region;
      sorti_ = -1;
      ameliorations_ = ameliorations(gagnes_);
      combat_.limites(ameliorations_.limites);
      vies_ = 0;  // rechargées juste après
      lave_.eteindre();
      tank_.vx = tank_.vy = vitesse_ = 0;
      evenements_ |= EVT_CRISTAL_GAGNE;
    }
    if (vies_ < ameliorations_.limites.vies || combat_.manque()) {
      vies_ = ameliorations_.limites.vies;
      combat_.recharger();
      evenements_ |= EVT_RECHARGE;
    }
    if (etat_ == Etat::GAGNEE) return;
  }
  const bool paix = dBase < RAYON_PAIX;
  const bool calme = paix || dansZone() || depuisDepart_ < PREMIER_ENNEMI_S;
  const int ennemis = calme ? 0 : 1 + cristalPorte() + (nbCristaux(gagnes_) >= 3);  // porté : on veut le lui reprendre
  if (region_ == Region::FORET && !calme && (avantEmbuscade_ -= dt) <= 0 && combat_.nbArrives() <= 1) {
    avantEmbuscade_ = ENTRE_EMBUSCADES_S;
    combat_.embuscade();
    evenements_ |= EVT_EMBUSCADE;
  }
  combat_.varier(nbCristaux(gagnes_));
  combat_.actualiser(dt, *monde_, decor_, lave_, tank_, vies_, ennemis, 0, paix || depuisCoup_ < INTOUCHABLE_S);
  if (pontLeve_ && combat_.nbTours() == 0) {
    pontLeve_ = false;
    lave_.baisserPont();
    decor_.forteresse(&lieux_[actif_].parcours);
    evenements_ |= EVT_PONT;
  }
  // Un obus du joueur couche les arbres qu'il traverse, comme le tank qui les écrase
  combat_.tirsJoueur([this](float x, float y) {
    if (ecraser(x, y)) evenements_ |= EVT_ARBRE;
  });
  envoyerRenforts(dt);
  suivrePoste();
  suivrePolice(dt, calme);
  if (region_ == Region::LACS && !calme) minerPonts();
  for (int k = 0; k < MAX_ENNEMIS; k++)
    if (combat_.ennemi(k).actif && ecraser(combat_.ennemi(k).tank.x, combat_.ennemi(k).tank.y)) combat_.freiner(k);
  subir();
}

void Partie::suivreBoss(float dt) {
  boss_.actualiser(dt, *cratere_, tank_.x, tank_.y);
  for (int k = 0; k < boss_.nbTirs(); k++) combat_.tirerBoss(boss_.tir(k).x, boss_.tir(k).y, boss_.tir(k).angle, boss_.tir(k).vitesse);
  if (boss_.bouleDeFeu()) lave_.jaillir(dt, *monde_, tank_.x, tank_.y, tank_.vx, tank_.vy);
  if (boss_.actif() && boss_.zone() == ZoneBoss::COEUR && boss_.rayonLave() < LAVE_BORD) lave_.monter(dt, boss_.rayonLave());
  if (boss_.heurte(tank_.x, tank_.y) && depuisCoup_ >= INTOUCHABLE_S) {
    const float dx = tank_.x - boss_.x(), dy = tank_.y - boss_.y(), d = fmaxf(1, hypotf(dx, dy));
    xRecul_ = dx / d;
    yRecul_ = dy / d;
    recul_ = RECUL_BOSS_S;
    vitesse_ = 0;
    depuisCoup_ = 0;
    heurte_ = true;
    encaisser();
    if (etat_ != Etat::COURSE) return;
  }
  if (recul_ > 0) {  // ni dans la lave, ni dans un mur
    recul_ -= dt;
    const float x = tank_.x + xRecul_ * VITESSE_RECUL * dt, y = tank_.y + yRecul_ * VITESSE_RECUL * dt;
    if (libre(x, y) && !lave_.brule(x + xRecul_ * RAYON_TANK, y + yRecul_ * RAYON_TANK)) {
      tank_.x = x;
      tank_.y = y;
    }
  }
  if ((boss_.evenements() & BOSS_ZONE) && boss_.zone() != ZoneBoss::DETRUIT) poserCoffreBoss((int)boss_.zone() - 1);
  const CoffreBoss& b = coffresBoss_[COFFRE_BOUCLIER];
  if (boss_.zone() == ZoneBoss::CHENILLES && !bouclier_ && (!b.pose || b.pris) && (avantBouclier_ -= dt) <= 0) {
    poserCoffreBoss(COFFRE_BOUCLIER);
    avantBouclier_ = ENTRE_BOUCLIERS_S;
  }
  if (boss_.actif() && boss_.zone() == ZoneBoss::DETRUIT && (avantEclat_ -= dt) <= 0) {
    avantEclat_ = 0.12f;
    const float a = fmodf(duree_ * 37, 6.2831853f), d = fmodf(duree_ * 91, 40);
    combat_.eclater(boss_.x() + d * cosf(a), boss_.y() + d * sinf(a));
  }
  for (int k = 0; k < COFFRES_BOSS; k++) {
    CoffreBoss& c = coffresBoss_[k];
    if (!c.pose || c.pris || hypotf(tank_.x - c.x, tank_.y - c.y) > RAYON_TANK + 8) continue;
    c.pris = true;
    coffrePris_ = k + 1;
    if (k == COFFRE_BOUCLIER) {
      bouclier_ = true;
      continue;
    }
    if (vies_ < ameliorations_.limites.vies) vies_++;
    combat_.recharger();
    if (k != 1) bouclier_ = true;
    if (k != 0) combat_.donnerMega();
  }
}

// Le plus près du joueur, mais pas sur lui, ni contre le boss ou un autre coffre, loin de la lave
void Partie::poserCoffreBoss(int k) {
  float meilleur = 1e9f;
  for (float r = k == COFFRE_BOUCLIER ? 56 : 24; r <= 160; r += 8)  // le bouclier se mérite
    for (int n = 0; n < 24; n++) {
      const float a = n * 0.2617994f, x = tank_.x + r * cosf(a), y = tank_.y + r * sinf(a);
      if (r >= meilleur || !decor_.libre(x, y, lave_) || boss_.contact(x, y, 14)) continue;
      const float d = lave_.distance(x, y, Lave::BRULANTE, 2);
      if (d >= 0 && d < 12) continue;
      if (k == COFFRE_BOUCLIER - 1 && hypotf(x - CENTRE_CRATERE, y - CENTRE_CRATERE) > 90) continue;  // la lave va monter
      bool pris = false;
      for (int m = 0; m < COFFRES_BOSS; m++) pris |= m != k && coffresBoss_[m].pose && hypotf(x - coffresBoss_[m].x, y - coffresBoss_[m].y) < 32;
      if (pris) continue;
      meilleur = r;
      coffresBoss_[k] = {x, y, true, false};
    }
}

void Partie::subir() {
  if ((combat_.evenements() & EVT_COEUR) && vies_ < ameliorations_.limites.vies) vies_++;
  if (combat_.evenements() & EVT_COUP) {
    depuisCoup_ = 0;
    encaisser();
  }
}

}  // namespace aventure

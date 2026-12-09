// Registre des jeux : ajouter un jeu = une ligne ici (identifiant = dossier /jeux/<id>/ de
// la SD, nom affiché si jeu.ini est absent, fabrique) + son dossier src/jeux/<id>/.
#include "registre.h"

#include "balles/jeu_balles.h"
#include "evasion/jeu_evasion.h"
#include "fluidite/jeu_fluidite.h"
#include "labyrinthe/jeu_labyrinthe.h"
#include "plateau/jeu_plateau.h"
#include "reglages/jeu_reglages.h"
#include "test/jeu_test.h"

const noyau::DescriptionJeu JEUX[] = {
    {"labyrinthe", "Labyrinthe", noyau::fabriquer<JeuLabyrinthe>},
    {"plateau", "Plateau", noyau::fabriquer<JeuPlateau>},
    {"evasion", "Evasion", noyau::fabriquer<JeuEvasion>},
    {"balles", "Balles", noyau::fabriquer<JeuBalles>},
    {"test", "Test", noyau::fabriquer<JeuTest>},
    {"reglages", "Reglages", noyau::fabriquer<JeuReglages>},
    {"fluidite", "Fluidite", noyau::fabriquer<JeuFluidite>},  // temporaire (Aventure)
};
const size_t NB_JEUX = sizeof(JEUX) / sizeof(JEUX[0]);

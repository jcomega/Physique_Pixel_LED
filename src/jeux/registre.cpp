// Registre des jeux : ajouter un jeu = une ligne ici (identifiant = dossier /jeux/<id>/ de
// la SD, nom affiché si jeu.ini est absent, fabrique) + son dossier src/jeux/<id>/.
#include "registre.h"

#include "arenecombat/jeu_arenecombat.h"
#include "assistant/jeu_assistant.h"
#include "aventure/jeu_aventure.h"
#include "balles/jeu_balles.h"
#include "courtcircuit/jeu_courtcircuit.h"
#include "evasion/jeu_evasion.h"
#include "labyrinthe/jeu_labyrinthe.h"
#include "laverush/jeu_laverush.h"
#include "menu.h"
#include "pixelroad/jeu_pixelroad.h"
#include "plateau/jeu_plateau.h"
#include "quiz/jeu_quiz.h"
#include "reglages/jeu_reglages.h"
#include "test/jeu_test.h"

const noyau::DescriptionJeu JEUX[] = {
    {"labyrinthe", "Labyrinthe", noyau::fabriquer<JeuLabyrinthe>},
    {"plateau", "Plateau", noyau::fabriquer<JeuPlateau>},
    {"evasion", "Evasion", noyau::fabriquer<JeuEvasion>},
    {"pixelroad", "Pixel Road", noyau::fabriquer<JeuPixelRoad>},
    {"arenecombat", "Arene Combat", noyau::fabriquer<JeuAreneCombat>},
    {"laverush", "LAVE RUSH", noyau::fabriquer<JeuLaveRush>},
    {"aventure", "AVENTURE", noyau::fabriquer<JeuAventure>},
    {"courtcircuit", "COURT-CIRCUIT", noyau::fabriquer<JeuCourtCircuit>},
    {"assistant", "ASSISTANT", noyau::fabriquer<JeuAssistant>},
    {"quiz", "QUIZ", noyau::fabriquer<JeuQuiz>},
    {"balles", "Balles", noyau::fabriquer<JeuBalles>},
    {"test", "Test", noyau::fabriquer<JeuTest>},
    {"reglages", "Reglages", noyau::fabriquer<JeuReglages>},
};
const size_t NB_JEUX = sizeof(JEUX) / sizeof(JEUX[0]);
static_assert(sizeof(JEUX) / sizeof(JEUX[0]) <= noyau::Menu::MAX_JEUX, "Trop de jeux pour le menu : augmenter Menu::MAX_JEUX");

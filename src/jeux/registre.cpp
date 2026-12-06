// Registre des jeux : ajouter un jeu = une ligne ici (identifiant = dossier /jeux/<id>/ de
// la SD, nom affiché si jeu.ini est absent, fabrique) + son dossier src/jeux/<id>/.
#include "registre.h"

#include "balles/jeu_balles.h"
#include "test/jeu_test.h"

const noyau::DescriptionJeu JEUX[] = {
    {"balles", "Balles", noyau::fabriquer<JeuBalles>},
    {"test", "Test", noyau::fabriquer<JeuTest>},
};
const size_t NB_JEUX = sizeof(JEUX) / sizeof(JEUX[0]);

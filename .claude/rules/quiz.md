---
paths:
  - "src/jeux/quiz/**"
  - "lib/quiz/**"
  - "test/test_quiz/**"
  - "sdcard/jeux/quiz/**"
---
# QUIZ
- QUIZ (assistant vocal, étape 17 de PLAN.md ; règles dans PLAN.md) : quiz parlé, 1 à 4 joueurs, questions de l'IA. Logique pure dans
  lib/quiz (namespace quiz, testée en native : Partie = choix thème/niveau, tours chacun son tour, rienEntendu, rang ; consignes
  de préparation, de vérification et de jugement ; lireProposees, lireVerdict). Jeu src/jeux/quiz/ : LED de l'assistant
  (src/jeux/assistant/dessin_led.h), appels Mistral par noyau::mistral::Demande (consigne propre, texte ou voix, json, champDit,
  repondre = false pour dire un texte tel quel, jetons, température ; tampons de texte en PSRAM, 429 réessayé 3 fois ; le mode
  de l'assistant garde sa conversation, pas les autres). Une demande à la fois : préparation (10 questions, température 0,9), vérification
  (température 0), question dite, jugement (voix -> JSON verdict + phrase dite, température 0,2). Rien entendu = silence du
  détecteur OU transcription vide de Mistral (« RIEN ENTENDU ») : question redite une fois (par un appel normal) puis fausse.
  Prénoms : liste joueurs.txt de /jeux/quiz sur la SD (hors git, modèle joueurs.exemple.txt ; quiz::Noms, quiz::lireNoms), étape
  « QUI ES-TU ? » (Partie::choixNom, nomJoueur ; nullptr = invité = « Joueur <couleur> ») ; la voix et le juge reçoivent le prénom
  (texteQuestion(appel, …) : « Alice, à toi ! »), l'écran le montre sans accent en majuscules ; le journal garde les couleurs.
  Mémoire des questions : quiz::Historique (60 au plus), fichier historique_<thème>_<âge>.txt par choix dans /jeux/quiz (SD, hors
  git), lu avant chaque préparation et écrit après chaque préparation réussie ; ecarterDejaPosees() retire les questions déjà vues
  (forme comparée : sans accent, minuscules, lettres et chiffres). Fin de partie : Valider = retour à l'accueil (plus de rejouer ;
  Partie::rejouer existe encore dans la logique, non utilisée par le jeu). Contenu (consignePreparation) : 9 ans et adulte =
  au moins deux multiplications par série, les deux nombres entre 6 et 9 (maths) et grammaire sujet/verbe/complément avec la phrase dans la question (français) ;
  lireProposees écarte une proposition sans « ? ». Consigne du juge : verdict en premier (Bravo / Félicitations / Bonne réponse ou
  Faux), bienveillance, bêtises et « je ne sais pas » traités, répéter toute la phrase = faux. Noms de couleur des joueurs : ROUGE, BLEU,
  VERT, JAUNE. Champs JSON à rang : formats/texte.h (champTexte, champBooleen,
  compterChamps). Les questions et verdicts sont dans le journal (« Quiz : … »). Icône dans sdcard/jeux/quiz/

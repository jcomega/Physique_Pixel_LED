---
paths:
  - "src/jeux/assistant/**"
  - "lib/noyau/mistral.*"
---
# ASSISTANT
- ASSISTANT (assistant vocal, étape 16 de PLAN.md) : jeu src/jeux/assistant/ + lib/noyau/mistral.h (namespace
  noyau::mistral) : la carte appelle Mistral en HTTPS (esp_http_client + esp_crt_bundle, connexion gardée ouverte entre
  les appels, ~60 Ko de mémoire interne) dans une tâche du cœur 0 : transcription, réponse (10 échanges en mémoire,
  oubliés au retour au menu), voix WAV 24 kHz en « stream » (événements base64 décodés au fil de l'eau,
  formats::FluxBase64 ; lue par Audio::jouerFlux / allongerFlux, le mélangeur attend la suite). Tampons en PSRAM
  propres au module (quitter pendant un appel est sans risque). Clé mistral_cle de secrets.ini intégrée à la compilation
  (-DMISTRAL_CLE, platformio.ini) : jamais dans git, jamais dans le journal. Micros : Audio::enregistrer (16 kHz mono,
  gain 37,5 dB le temps de l'enregistrement, 30 sinon) ; fin de la question par calculs::DetecteurParole (blocs de
  100 ms, seuil = bruit de fond + 8 dB, borné à -70..-55 ; 1,5 s de silence, 10 s au plus, rien après 5 s ; validé
  2026-12-21 en pièce calme, seuil ~-52 dBFS). Champs JSON, accents et lignes : lib/formats/texte.h.
  Assistant nommé PixelLED (CONSIGNE de mistral.cpp), voix fr_marie_happy. Écran (validé 2026-12-21) : LED à visage
  sur circuit animé (src/jeux/assistant/dessin_led.h, plein écran, reprise du prototype HTML validé), bande de texte
  en bas (consignes et erreurs seulement ; question et réponse dans le journal). Bouche : Audio::positionFlux()
  (Melangeur::position de la voix 0, recopiée après chaque bloc) - 40 ms (tampons I2S), calculs::volumeAutour
  (40 ms) puis calculs::Bouche (0 à 3, seuils -35/-26/-19 dBFS, ouverte d'un coup, refermée d'un cran par image).
  Mesuré : ~50 images/s au repos, 44-48 pendant la voix ; une image de 64 à 152 ms à l'envoi de chaque question

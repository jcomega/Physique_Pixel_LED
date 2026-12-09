# Copie modifiée de la bibliothèque HUB75

Copie de **ESP32 HUB75 LED MATRIX PANEL DMA Display v3.1.3** (mrcodetastic, licence MIT :
LICENSE.txt), retirée de `lib_deps` dans platformio.ini et gardée ici pour y ajouter :

- `MatrixPanel_I2S_DMA::writeRowPair565()` : écrit d'un coup les deux lignes de pixels RGB565 qui
  partagent une ligne de balayage (y et y + 32), chaque case du tampon n'étant lue et écrite
  qu'une fois : bien plus rapide que pixel par pixel. Utilisée par `noyau::Ecran::envoyerImage()`.

Les ajouts sont marqués « Ajout PixelLED » dans le code. Pour passer à une nouvelle version de la
bibliothèque : recopier son dossier src/ ici et reporter ces ajouts.

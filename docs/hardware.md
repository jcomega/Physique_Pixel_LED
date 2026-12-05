# Matériel

| Élément | Détail |
|---|---|
| Panneaux | 2 × HUB75 128×64, scan 1/32 (AliExpress), chaînés. Écran logique 128×128 |
| Carte | Waveshare ESP32-S3-RGB-Matrix (Wi-Fi 2.4 GHz, BLE 5) |
| IMU | QMI8658 (I2C, adresse 0x6B ou 0x6A) |
| Temp./humidité | SHTC3 |
| Audio | 2 micros via ES7210, codec ES8311 (sortie haut-parleur) |
| RTC | PCF85063 |
| Boutons | RST, BOOT (GPIO0, programmable) |
| I2C | SDA = GPIO47, SCL = GPIO48, 400 kHz (source : doc Waveshare, page Arduino) |
| Alimentation | Mean Well LRS-100-5 (5 V, 100 W) |

Sources : https://docs.waveshare.com/ESP32-S3-RGB-Matrix (Arduino, ESP-IDF, Resources).

## À vérifier sur le matériel (rien n'a encore été testé)
- [ ] Broches HUB75 : la bibliothèque `ESP32-HUB75-MatrixPanel-DMA` utilise le mappage S3 par défaut, comme les exemples Waveshare.
- [ ] Pilote des panneaux (FM6126A / SHIFTREG / par défaut) ; si noir ou bruit : `cfg.driver`.
- [ ] Ordre de chaînage des 2 panneaux et orientation (`CHAIN_TOP_LEFT_DOWN` dans `DisplayHub75.h`).
- [ ] Adresse I2C et registres du QMI8658 (`InputsEsp32.h`).
- [ ] Broches I2S ES7210 / ES8311 (schéma dans « Resources and Documents »), puis implémenter `readMicLevel()`.
- [ ] Variante flash/PSRAM de la carte (`platformio.ini`: `memory_type`, `flash_size`).
- [ ] Consommation réelle à luminosité max.

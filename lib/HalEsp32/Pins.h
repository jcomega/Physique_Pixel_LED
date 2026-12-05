#pragma once
// Brochages de la Waveshare ESP32-S3-RGB-Matrix.
// Source : https://docs.waveshare.com/ESP32-S3-RGB-Matrix (page Arduino) + schéma.
// ⚠ NON VÉRIFIÉ sur le matériel : confirmer avec le schéma avant de câbler/flasher.
#define PIN_I2C_SDA 47   // IMU QMI8658, SHTC3, ES8311, ES7210 (400 kHz) — source Waveshare
#define PIN_I2C_SCL 48
#define PIN_BTN_BOOT 0   // bouton BOOT (GPIO0 sur ESP32-S3)
// HUB75 : on garde le mappage par défaut de la bibliothèque ESP32-HUB75-MatrixPanel-DMA
// pour ESP32-S3 (comme les exemples Waveshare). Pas de broches redéfinies ici.
// TODO : I2S micro (ES7210) et codec (ES8311) — broches à relever dans le schéma.

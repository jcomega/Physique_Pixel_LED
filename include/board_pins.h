#pragma once
// ===== Waveshare ESP32-S3-RGB-Matrix : brochage =====

// --- HUB75 (doc Waveshare) ---
#define HUB75_R1   4
#define HUB75_G1   5
#define HUB75_B1   6
#define HUB75_R2   7
#define HUB75_G2   15
#define HUB75_B2   16
#define HUB75_A    18
#define HUB75_B    8
#define HUB75_C    3
#define HUB75_D    42
#define HUB75_E    9    // obligatoire pour les panneaux 1/32 scan (64 lignes)
#define HUB75_LAT  40
#define HUB75_OE   2
#define HUB75_CLK  41

// --- I2C partagé : IMU, SHTC3, RTC, codecs audio ---
#define PIN_I2C_SDA 47
#define PIN_I2C_SCL 48

#define ADDR_ES8311   0x18  // codec haut-parleur
#define ADDR_ES7210   0x40  // convertisseur des 2 micros
#define ADDR_PCF85063 0x51  // horloge RTC
#define ADDR_QMI8658  0x6B  // accéléromètre + gyroscope
#define ADDR_SHTC3    0x70  // température / humidité

// --- Audio I2S (horloges partagées ES8311 / ES7210) ---
#define PIN_I2S_MCLK 12
#define PIN_I2S_BCLK 43
#define PIN_I2S_WS   38
#define PIN_I2S_DIN  39  // micros (ES7210) -> ESP32
#define PIN_I2S_DOUT 21  // ESP32 -> haut-parleur (ES8311)
#define PIN_PA_EN    11  // ampli haut-parleur

// --- Bouton ---
#define PIN_BTN_BOOT 0   // appuyé = LOW

// --- Carte TF (SD_MMC en mode 1 bit, d'après les exemples Waveshare) ---
#define PIN_SD_CLK 1
#define PIN_SD_CMD 44
#define PIN_SD_D0  17

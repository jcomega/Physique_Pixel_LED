// Diagnostic des capteurs de la carte (sans panneau LED) :
// scan I2C, QMI8658 (accéléro + gyro), SHTC3, RTC PCF85063, bouton BOOT.
// Régler l'horloge : envoyer sur le port série « T AAAA-MM-JJ HH:MM:SS » (heure locale).
#include <Arduino.h>
#include <Wire.h>
#include <SensorQMI8658.hpp>
#include <Adafruit_SHTC3.h>
#include "board_pins.h"
#include "calculs.h"   // lib/calculs : testé par test/test_calculs
#include "pcf85063.h"  // lib/rtc

SensorQMI8658 imu;
Adafruit_SHTC3 shtc3;
PCF85063 rtc(ADDR_PCF85063);
bool imuOk = false, shtOk = false;

static const char *const JOURS[7] = {"dim", "lun", "mar", "mer", "jeu", "ven", "sam"};

// ---------- Scan I2C : liste les puces présentes ----------
void scanI2C() {
  Serial.println("\n--- Scan I2C ---");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) Serial.printf("  Trouve : 0x%02X\n", addr);
  }
  Serial.println("Attendu : 0x18 0x40 0x51 0x6B 0x70\n");
}

// ---------- RTC PCF85063 ----------
void afficherRTC() {
  calculs::DateHeure d;
  bool perdue;
  if (!rtc.lire(d, perdue)) {
    Serial.println("RTC   : ECHEC de lecture");
    return;
  }
  Serial.printf("RTC   : %s %04u-%02u-%02u %02u:%02u:%02u%s\n",
                JOURS[calculs::jourSemaine(d.annee, d.mois, d.jour)],
                d.annee, d.mois, d.jour, d.heure, d.minute, d.seconde,
                perdue ? "  (HEURE PERDUE : a regler)" : "");
}

// Commande série « T AAAA-MM-JJ HH:MM:SS » : règle l'horloge
void lireCommande() {
  static char ligne[32];
  static size_t n = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (n < sizeof(ligne) - 1) ligne[n++] = c;
      continue;
    }
    ligne[n] = '\0';
    if (n > 0) {
      calculs::DateHeure d;
      if (ligne[0] == 'T' && ligne[1] == ' ' && calculs::analyserDateHeure(ligne + 2, d)) {
        Serial.printf(">>> Reglage RTC : %s\n", rtc.regler(d) ? "OK" : "ECHEC");
        afficherRTC();
      } else {
        Serial.println(">>> Commande inconnue. Format : T AAAA-MM-JJ HH:MM:SS");
      }
    }
    n = 0;
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("=== Diagnostic capteurs ESP32-S3-RGB-Matrix ===");

  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
  pinMode(PIN_PA_EN, OUTPUT);
  digitalWrite(PIN_PA_EN, LOW);           // ampli coupé : pas de bruit dans le HP

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  scanI2C();

  // IMU QMI8658
  // Wire est déjà démarré : ne pas repasser SDA/SCL (sinon erreurs « bus already initialized »)
  imuOk = imu.begin(Wire, ADDR_QMI8658);
  if (imuOk) {
    imu.configAccelerometer(SensorQMI8658::ACC_RANGE_4G,
                            SensorQMI8658::ACC_ODR_250Hz,
                            SensorQMI8658::LPF_MODE_0);
    imu.configGyroscope(SensorQMI8658::GYR_RANGE_512DPS,
                        SensorQMI8658::GYR_ODR_224_2Hz,
                        SensorQMI8658::LPF_MODE_3);
    imu.enableAccelerometer();
    imu.enableGyroscope();
  }
  Serial.printf("QMI8658 : %s\n", imuOk ? "OK" : "ECHEC");

  // SHTC3
  shtOk = shtc3.begin(&Wire);
  Serial.printf("SHTC3   : %s\n", shtOk ? "OK" : "ECHEC");
  afficherRTC();
}

void loop() {
  lireCommande();
  static uint32_t t0 = 0;
  if (millis() - t0 < 200) return;        // 5 mesures par seconde
  t0 = millis();

  if (imuOk && imu.getDataReady()) {
    float ax, ay, az, gx, gy, gz;
    imu.getAccelerometer(ax, ay, az);
    imu.getGyroscope(gx, gy, gz);
    float roulis  = calculs::roulis(ax, ay, az);
    float tangage = calculs::tangage(ax, ay, az);
    Serial.printf("ACC g [%5.2f %5.2f %5.2f]  GYR dps [%6.1f %6.1f %6.1f]  "
                  "Incl. roulis %5.1f  tangage %5.1f\n",
                  ax, ay, az, gx, gy, gz, roulis, tangage);
  }

  static uint32_t t1 = 0;
  if (millis() - t1 > 2000) {             // toutes les 2 s
    t1 = millis();
    if (shtOk) {
      sensors_event_t hum, temp;
      shtc3.getEvent(&hum, &temp);
      Serial.printf("SHTC3 : %.1f C  %.0f %%\n", temp.temperature, hum.relative_humidity);
    }
    afficherRTC();
  }

  if (digitalRead(PIN_BTN_BOOT) == LOW) Serial.println(">>> Bouton BOOT appuye");
}

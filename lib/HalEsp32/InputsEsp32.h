#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Inputs.h>
#include "Pins.h"

// Entrées matérielles : IMU QMI8658 (I2C brut), bouton BOOT, micro (à faire).
// ⚠ Registres écrits d'après la datasheet QMI8658C, non testés sur la carte.
class InputsEsp32 : public IInputs {
public:
    void begin() override {
        Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
        pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
        imuOk_ = initImu();
        Serial.printf("IMU QMI8658: %s (adresse 0x%02X)\n", imuOk_ ? "ok" : "ABSENT", addr_);
    }
    void update() override {
        if (imuOk_) readImu();
        const uint8_t prev = s_.buttons;
        uint8_t b = 0;
        if (digitalRead(PIN_BTN_BOOT) == LOW) b |= (1u << BTN_BOOT);
        s_.buttons = b;
        s_.pressed = b & ~prev;
        s_.micLevel = readMicLevel();
    }
    const InputState& state() const override { return s_; }

private:
    InputState s_;
    bool imuOk_ = false;
    uint8_t addr_ = 0x6B;  // 0x6A ou 0x6B selon le câblage de SA0

    bool write8(uint8_t reg, uint8_t v) {
        Wire.beginTransmission(addr_); Wire.write(reg); Wire.write(v);
        return Wire.endTransmission() == 0;
    }
    bool read(uint8_t reg, uint8_t* buf, size_t n) {
        Wire.beginTransmission(addr_); Wire.write(reg);
        if (Wire.endTransmission(false) != 0) return false;
        return Wire.requestFrom((int)addr_, (int)n) == (int)n && Wire.readBytes(buf, n) == n;
    }
    bool initImu() {
        for (uint8_t a : {0x6B, 0x6A}) {
            addr_ = a;
            uint8_t id = 0;
            if (read(0x00, &id, 1) && id == 0x05) {   // WHO_AM_I = 0x05
                write8(0x02, 0x40);                    // CTRL1 : adresse auto-incrément
                write8(0x03, 0x16);                    // CTRL2 : accéléro ±4 g, 125 Hz
                write8(0x04, 0x56);                    // CTRL3 : gyro ±512 dps, 125 Hz
                write8(0x08, 0x03);                    // CTRL7 : active accéléro + gyro
                return true;
            }
        }
        return false;
    }
    void readImu() {
        uint8_t b[12];
        if (!read(0x35, b, 12)) return;                // AX_L .. GZ_H
        auto i16 = [&](int k) { return (int16_t)(b[k] | (b[k + 1] << 8)); };
        s_.ax = i16(0) / 8192.0f;  s_.ay = i16(2) / 8192.0f;  s_.az = i16(4) / 8192.0f;   // ±4 g
        s_.gx = i16(6) / 64.0f;    s_.gy = i16(8) / 64.0f;    s_.gz = i16(10) / 64.0f;    // ±512 dps
    }
    float readMicLevel() { return 0.0f; }  // TODO : I2S + ES7210 (broches à relever dans le schéma)
};

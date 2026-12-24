#pragma once
#include <Arduino.h>
namespace FakeTEF {
void command(const uint8_t *data, size_t length);   // Bytes die de ESP32 naar de tuner schrijft
void answer(uint8_t *data, size_t length);          // Antwoord op het laatste commando
}

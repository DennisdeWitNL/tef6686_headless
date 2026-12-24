#include "Wire.h"
#include "FakeTEF.h"

TwoWire Wire(0);
TwoWire Wire1(1);
static const int TUNER = 0x64;      // Alle andere adressen (klok, toetsenbord, converter) antwoorden niet

size_t TwoWire::write(uint8_t value) { return write(&value, 1); }

size_t TwoWire::write(const uint8_t *data, size_t length) {
  length = min(length, sizeof(tx) - txLength);
  memcpy(tx + txLength, data, length);
  txLength += length;
  return length;
}

uint8_t TwoWire::endTransmission(bool) {
  if (address != TUNER) return 2;   // NACK op het adres
  if (txLength) FakeTEF::command(tx, txLength);
  return 0;
}

size_t TwoWire::requestFrom(int a, int length, int) {
  rxIndex = rxLength = 0;
  if (a != TUNER || length <= 0) return 0;
  rxLength = min((size_t)length, sizeof(rx));
  memset(rx, 0, rxLength);
  FakeTEF::answer(rx, rxLength);
  return rxLength;
}

// QEMU bootst de analoge ingangen niet na: een echte meting komt nooit klaar. 0 = geen batterij, kristal 9,216 MHz.
extern "C" uint16_t __wrap_analogRead(uint8_t) { return 0; }
extern "C" uint32_t __wrap_analogReadMilliVolts(uint8_t) { return 0; }

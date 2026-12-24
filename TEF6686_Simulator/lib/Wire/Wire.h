#pragma once
// Vervangt de Wire-bibliotheek van Arduino. Op deze "bus" zit alleen een nagebootste TEF6686 (FakeTEF.cpp).
#include <Arduino.h>
#include <Stream.h>

#define WIRE_HAS_BUFFER_SIZE 1
#define WIRE_HAS_END 1
#ifndef I2C_BUFFER_LENGTH
#define I2C_BUFFER_LENGTH 128
#endif

class TwoWire : public Stream {
  public:
    explicit TwoWire(uint8_t) {}
    bool setPins(int, int) { return true; }
    bool begin() { return true; }
    bool begin(int, int, uint32_t = 0) { return true; }
    bool end() { return true; }
    size_t setBufferSize(size_t size) { return size; }
    bool setClock(uint32_t value) { clock = value; return true; }
    uint32_t getClock() { return clock; }
    void beginTransmission(int a) { address = a; txLength = 0; }
    uint8_t endTransmission(bool stop = true);
    size_t requestFrom(int a, int length, int stop = 1);
    size_t write(uint8_t value) override;
    size_t write(const uint8_t *data, size_t length) override;
    size_t write(int value) { return write((uint8_t)value); }
    size_t write(unsigned int value) { return write((uint8_t)value); }
    using Print::write;
    int available() override { return rxLength - rxIndex; }
    int read() override { return rxIndex < rxLength ? rx[rxIndex++] : -1; }
    int peek() override { return rxIndex < rxLength ? rx[rxIndex] : -1; }
    void flush() override {}
  private:
    uint8_t tx[I2C_BUFFER_LENGTH], rx[I2C_BUFFER_LENGTH];
    size_t txLength = 0, rxLength = 0, rxIndex = 0;
    int address = 0;
    uint32_t clock = 100000;
};
extern TwoWire Wire;
extern TwoWire Wire1;

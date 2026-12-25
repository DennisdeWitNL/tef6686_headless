#ifndef REMOTE_H
#define REMOTE_H
#include "config.h"
#ifdef HEADLESS
#include <Arduino.h>

// The screen and the controls of the headless build, over the serial port or Wi-Fi. A client that sends s1 gets everything
// that is drawn (lines that start with #) and works the keys, the knob and the touch screen. See remote.cpp for the format.

bool RemoteActive();                                 // A client shows the screen
void RemoteTick();                                   // Top of loop(): input, output, start and stop
bool RemoteRead(char &c);                            // The other commands of the client, for XDRGTKRoutine()
void RemoteLine(bool open);                          // DataPrint(): the line it sends goes on, so nothing may come in between
void RemoteEnd();                                    // The client is gone, or a new one starts

int RemoteButton(uint8_t pin);
bool RemoteTouch(uint16_t &x, uint16_t &y);
void RemoteDelay(uint32_t ms);                       // delay() that keeps input and output going
void RemotePwm(uint8_t pin, int value);              // analogWrite(), the brightness goes to the client

void RemoteInvert(bool on);
void RemotePixel(int x, int y, uint16_t color);      // Screen coordinates, already inside the screen
void RemoteFill(int x, int y, int w, int h, uint16_t color);
void RemoteRow(int x, int y, int w, const uint16_t *data, const uint16_t *above, bool swapped);   // above: the row over it in the same picture

// In comms.cpp and TEF6686_ESP32.ino
void RemoteSend(const uint8_t *data, size_t length);
int RemoteReceive();                                 // A byte from the client, -1 for none
bool RemoteTurn(int &clicks);                        // Turns the knob, above 0 is up
#endif
#endif

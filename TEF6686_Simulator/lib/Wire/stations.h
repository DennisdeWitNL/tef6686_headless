#pragma once
// The made-up stations. Feel free to change them, then rebuild with: python3 setup.py
struct FmStation {
  uint16_t frequency;   // x 10 kHz
  int16_t level;        // x 0.1 dBuV
  uint16_t pi;          // 0 = no RDS
  uint8_t pty;          // Programme type, European list
  bool stereo, tp;
  const char *ps;       // 8 characters
  const char *rt;       // At most 64 characters
};
static const FmStation fmStations[] = {
  // Outside the regular FM band; the firmware receives FM from 46 to 327.1 MHz
  { 5050, 300, 0,       0, false, false, "",         ""},
  { 6980, 420, 0x830A, 10, true,  false, "SIM OIRT", "A station in the Eastern European FM band"},
  {14550, 350, 0,       0, false, false, "",         ""},
  {22540, 380, 0,       0, false, false, "",         ""},
  { 8800, 520, 0x8301, 10, true,  false, "SIM POP ", "Welcome to Sim Pop - this station only exists in the simulator"},
  { 8930, 310, 0x8302,  1, false, true,  "SIM NWS ", "Sim News: the latest news from the emulator"},
  { 9160, 640, 0x8303, 11, true,  true,  "SIM ROCK", "Now: The Virtual Tuners - Hello TEF6686"},
  { 9420, 180, 0x8304, 14, true,  false, "SIMCLASS", "Weak station: here you can see RDS reception errors"},
  { 9680, 580, 0x8305, 10, true,  false, "SIM  FM ", "Radio text from Sim FM"},
  { 9800, 610, 0x8306, 15, true,  true,  "RADIOSIM", "Radio Simulator - live from the ESP32 emulator on your computer"},
  {10070, 450, 0x8307, 12, true,  false, "SIM EASY", "Relaxing music without an antenna"},
  {10210, 250, 0,       0, false, false, "",         ""},
  {10430, 560, 0x8308, 24, true,  false, "SIM JAZZ", "Now: Fake Quartet - Blue in I2C"},
  {10660, 370, 0x8309, 13, true,  false, "SIM GOLD", "The greatest hits of the past"},
};
struct AmStation { uint16_t frequency; int16_t level; };   // kHz, 0.1 dBuV
static const AmStation amStations[] = {
  {3630, 380}, {7074, 410}, {14200, 430},   // Amateur bands, for SSB and CW
  {198, 480}, {225, 390}, {648, 520}, {747, 560}, {1008, 450}, {1395, 330},
  {3955, 420}, {6070, 510}, {7300, 380}, {9410, 540}, {11780, 400}, {15400, 360},
};
// Above 108 MHz with AM, NFM, SSB or CW
struct AirStation { uint32_t frequency; int16_t level; };   // kHz, 0.1 dBuV
static const AirStation airStations[] = { {118100, 300}, {121500, 420}, {145500, 350}, {225400, 380} };

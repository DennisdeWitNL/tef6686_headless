#pragma once
// De verzonnen zenders. Pas ze gerust aan en bouw opnieuw met: python3 setup.py
struct FmStation {
  uint16_t frequency;   // x 10 kHz
  int16_t level;        // x 0,1 dBuV
  uint16_t pi;          // 0 = geen RDS
  uint8_t pty;          // Programmatype, Europese lijst
  bool stereo, tp;
  const char *ps;       // 8 tekens
  const char *rt;       // Hooguit 64 tekens
};
static const FmStation fmStations[] = {
  // Buiten de gewone FM-band; de firmware ontvangt FM van 46 tot 327,1 MHz
  { 5050, 300, 0,       0, false, false, "",         ""},
  { 6980, 420, 0x830A, 10, true,  false, "SIM OIRT", "Een zender in de Oost-Europese FM-band"},
  {14550, 350, 0,       0, false, false, "",         ""},
  {22540, 380, 0,       0, false, false, "",         ""},
  { 8800, 520, 0x8301, 10, true,  false, "SIM POP ", "Welkom bij Sim Pop - deze zender bestaat alleen in de simulator"},
  { 8930, 310, 0x8302,  1, false, true,  "SIM NWS ", "Sim Nieuws: het laatste nieuws uit de emulator"},
  { 9160, 640, 0x8303, 11, true,  true,  "SIM ROCK", "Nu: The Virtual Tuners - Hello TEF6686"},
  { 9420, 180, 0x8304, 14, true,  false, "SIMKLASS", "Zwakke zender: hier zie je leesfouten in de RDS"},
  { 9680, 580, 0x8305, 10, true,  false, "SIM  FM ", "Radiotekst van Sim FM"},
  { 9800, 610, 0x8306, 15, true,  true,  "RADIOSIM", "Radio Simulator - live vanuit de ESP32-emulator op je computer"},
  {10070, 450, 0x8307, 12, true,  false, "SIM EASY", "Rustige muziek zonder antenne"},
  {10210, 250, 0,       0, false, false, "",         ""},
  {10430, 560, 0x8308, 24, true,  false, "SIM JAZZ", "Nu: Fake Quartet - Blue in I2C"},
  {10660, 370, 0x8309, 13, true,  false, "SIM GOLD", "De beste hits van toen"},
};
struct AmStation { uint16_t frequency; int16_t level; };   // kHz, 0,1 dBuV
static const AmStation amStations[] = {
  {3630, 380}, {7074, 410}, {14200, 430},   // Amateurbanden, voor SSB en CW
  {198, 480}, {225, 390}, {648, 520}, {747, 560}, {1008, 450}, {1395, 330},
  {3955, 420}, {6070, 510}, {7300, 380}, {9410, 540}, {11780, 400}, {15400, 360},
};
// Boven 108 MHz met AM, NFM, SSB of CW
struct AirStation { uint32_t frequency; int16_t level; };   // kHz, 0,1 dBuV
static const AirStation airStations[] = { {118100, 300}, {121500, 420}, {145500, 350}, {225400, 380} };

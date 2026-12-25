// Een TEF6686 (V205) op het niveau van zijn I2C-commando's: afstemmen, signaalkwaliteit, stereo, RDS als ruwe
// bits en de paar geheugencellen die de firmware leest. Er is geen audio; volume en filters worden aangenomen.
#include "FakeTEF.h"
#include "stations.h"
#include <esp_flash.h>

static const uint8_t FM = 0x20, AM = 0x21, APPL = 0x40, MEMORY = 0xFA;
static const uint16_t CELL_KHZ = 0x1D03, CELL_GAIN = 0x18A0, CELL_RATE = 0x0CA6, CELL_HIGH = 0x1D2E, CELL_LOW = 0x1D2F, CELL_MPX = 0x1D32;
static const uint16_t CELL_STRENGTH = 0x04A8, CELL_PHASE = 0x050F, CELL_LEVEL_AM = 0x0526;

static uint8_t last[8];
static uint8_t state = 0;                 // 0 = opstart, 1 = patch gestart, 2 = klok loopt
static uint8_t type = 0x0E;               // TEF6686; de firmware mag er een TEF6689 (03) van maken
static bool am = false, standby = true;
static bool air = false, ssb = false;     // De patch voor boven 108 MHz (afstemmen per 10 kHz) en die voor SSB
static uint16_t fmFrequency = 9800, amFrequency = 648, bandwidth = 2360, bandwidthAM = 60;
static uint8_t khz = 0, rdsMode = 1;
static uint32_t rdsStart = 0, rdsRead = 0;  // Tijd van afstemmen, en bits die al gelezen zijn

static uint16_t Word(const uint8_t *p) { return p[0] << 8 | p[1]; }
static void Put(uint8_t *data, size_t length, size_t index, uint16_t value) {
  if (index * 2 + 1 < length) { data[index * 2] = value >> 8; data[index * 2 + 1] = value; }
}
static int Noise(int range) { return (int)(esp_random() % (2 * range + 1)) - range; }
static float Gauss() { float s = 0; for (int i = 0; i < 6; i++) s += Noise(1000) / 1000.0f; return s / 1.414f; }

static int Offset(const FmStation &s) { return (int)(fmFrequency - s.frequency) * 10 + khz; }   // kHz naast de zender

static int LevelFM(const FmStation &s) {
  int off = abs(Offset(s));
  return s.level - (off <= 50 ? off : 50 + (off - 50) * 8);
}

static const FmStation *StationFM() {
  const FmStation *best = nullptr;
  for (const FmStation &s : fmStations) if (abs(Offset(s)) <= 100 && (!best || LevelFM(s) > LevelFM(*best))) best = &s;
  return best && LevelFM(*best) > 60 ? best : nullptr;
}

static int Level() {
  int level = 20;                         // Ruis: 2 dBuV
  if (am) {
    // In SSB staat de tuner tot 3 kHz naast de zender; boven 108 MHz is de stap 10 kHz en doet de patch de rest
    if (air) for (const AirStation &s : airStations) level = max(level, s.level - max(0, abs(amFrequency * 10 - (int)s.frequency) - 9) * 70);
    else for (const AmStation &s : amStations) level = max(level, s.level - max(0, abs((int)amFrequency - s.frequency) - (ssb ? 4 : 0)) * 70);
  } else {
    for (const FmStation &s : fmStations) level = max(level, LevelFM(s));
  }
  return level + Noise(6);
}

// ---- RDS ----
static uint32_t Block(uint16_t data, uint16_t offset) {
  uint32_t word = (uint32_t)data << 10, rest = word;
  for (int i = 25; i >= 10; i--) if (rest & (1UL << i)) rest ^= 0x5B9UL << (i - 10);
  return word | (rest ^ offset);
}

// De tijd van de computer: server.mjs zet die bij de start in een ongebruikt stukje flash
static bool Clock(uint32_t &now, int32_t &halfHours) {
  static struct { char mark[4]; uint32_t start; int32_t offset; } stored;
  static bool loaded = false;
  if (!loaded) { esp_flash_read(NULL, &stored, 0xE000, sizeof(stored)); loaded = true; }
  now = stored.start + millis() / 1000;
  halfHours = stored.offset;
  return memcmp(stored.mark, "SIMT", 4) == 0;
}

static void Group(const FmStation &s, uint32_t number, uint16_t *block) {
  uint16_t common = s.tp << 10 | s.pty << 5;
  block[0] = s.pi;
  uint32_t now;
  int32_t offset;
  if (number % 40 == 39 && Clock(now, offset)) {   // 4A: datum en tijd (UTC) met de tijdzone, hier vaker dan elke minuut
    uint32_t day = now / 86400 + 40587, hour = now / 3600 % 24;
    block[1] = 4 << 12 | common | day >> 15;
    block[2] = day << 1 | hour >> 4;
    block[3] = hour << 12 | (now / 60 % 60) << 6 | (offset < 0) << 5 | abs(offset);
    return;
  }
  if (number % 2 == 0) {                  // 0A: zendernaam
    uint8_t part = number / 2 % 4;
    block[1] = common | 1 << 3 | (part == 3 && s.stereo) << 2 | part;
    block[2] = part == 0 ? (225 << 8 | (s.frequency / 10 - 875)) : 0xCDCD;   // 1 AF: de eigen frequentie
    block[3] = s.ps[part * 2] << 8 | s.ps[part * 2 + 1];
  } else {                                // 2A: radiotekst
    size_t length = strlen(s.rt), parts = min((length + 1 + 3) / 4, (size_t)16);
    uint8_t part = number / 2 % parts;
    uint8_t c[4];
    for (int i = 0; i < 4; i++) { size_t at = part * 4 + i; c[i] = at < length ? s.rt[at] : at == length ? '\r' : ' '; }
    block[1] = 2 << 12 | common | part;
    block[2] = c[0] << 8 | c[1];
    block[3] = c[2] << 8 | c[3];
  }
}

static bool RdsBit(const FmStation &s, uint32_t position) {
  static const uint16_t offsets[] = {0x0FC, 0x198, 0x168, 0x1B4};
  static uint32_t cached = UINT32_MAX, words[4];
  static const FmStation *from = nullptr;
  uint32_t number = position / 104, bit = position % 104;
  if (cached != number || from != &s) {
    uint16_t data[4];
    Group(s, number, data);
    for (int i = 0; i < 4; i++) words[i] = Block(data[i], offsets[i]);
    cached = number;
    from = &s;
  }
  return words[bit / 26] >> (25 - bit % 26) & 1;
}

static uint32_t BitsSent() { return (uint64_t)(millis() - rdsStart) * 11875 / 10000; }

static void RdsAnswer(uint8_t *data, size_t length) {
  const FmStation *s = StationFM();
  if (s && !s->pi) s = nullptr;
  uint32_t sent = BitsSent();
  if (rdsMode == 2) {                     // Ruwe bits, 32 per keer
    if (sent - rdsRead < 32) return;
    uint16_t status = 0x8000;
    if (sent - rdsRead > 1200) { status |= 0x4000; rdsRead = sent - 32; }
    int errors = !s ? 0 : LevelFM(*s) < 200 ? 25 : LevelFM(*s) < 280 ? 4 : 0;   // Leesfouten per 1000 bits
    uint32_t bits = 0;
    for (int i = 0; i < 32; i++) {
      bool bit = s ? RdsBit(*s, rdsRead + i) : esp_random() & 1;
      if (errors && (int)(esp_random() % 1000) < errors) bit = !bit;
      bits = bits << 1 | bit;
    }
    rdsRead += 32;
    Put(data, length, 0, status); Put(data, length, 1, bits >> 16); Put(data, length, 2, bits);
  } else if (s && sent - rdsRead >= 104) { // Hele groepen
    uint16_t block[4];
    Group(*s, sent / 104, block);
    rdsRead = sent / 104 * 104;
    Put(data, length, 0, 0x8200);
    for (int i = 0; i < 4; i++) Put(data, length, 1 + i, block[i]);
  }
}

static void QualityAnswer(uint8_t *data, size_t length) {
  int level = Level();
  int bad = constrain((300 - level) * 4, 0, 1000);   // Onder 30 dBuV neemt de storing toe
  const FmStation *s = am ? nullptr : StationFM();
  Put(data, length, 1, level);
  Put(data, length, 2, max(0, bad + 15 + Noise(12)));
  Put(data, length, 3, max(0, bad / 2 + 25 + Noise(15)));
  Put(data, length, 4, am ? Noise(3) : s ? Offset(*s) * 10 + Noise(8) : Noise(600));
  Put(data, length, 5, am ? bandwidthAM : bandwidth);
  Put(data, length, 6, s ? 700 + Noise(250) : 300);
}

// Het MPX-signaal voor het commando p: 512 samples van 8 bits, 168750 per seconde. 56,8 is 75 kHz zwaai
static int8_t mpx[512];

static void SampleMpx() {
  const FmStation *s = StationFM();
  const float t0 = (esp_random() % 1000000) / 1e6f, turn = 2 * PI / 168750, unit = 56.8f / 75;
  const float phase = 2 * PI * t0, bit = esp_random() & 1 ? 1 : -1;
  for (int i = 0; i < 512; i++) {
    const float w = i * turn;
    float v = Noise(100) / (s ? 200.0f : 5.0f);
    if (s) {
      v += 25 * sinf(1000 * w + phase) + 10 * sinf(5000 * w + 2 * phase);
      if (s->stereo) v += 6.75f * sinf(19000 * w + phase) + 12 * sinf(3000 * w + phase) * sinf(38000 * w + 2 * phase);
      if (s->pi) v += 4 * bit * sinf(1187.5f * w + phase) * sinf(57000 * w + 3 * phase);
    }
    mpx[i] = constrain((int)lroundf(v * unit), -128, 127);
  }
}

static uint16_t ReadCell(uint16_t address) {
  static uint16_t phase = 0;
  int level = Level();
  if (address == CELL_GAIN) return 0x7FFF;            // Geluid staat open
  if (address == CELL_RATE) return 0x4B00;
  if (address == CELL_KHZ) return khz;
  if (address == CELL_HIGH || address == CELL_LOW) {  // Pieken van de zwaai: 14540 = 75 kHz
    int peak = StationFM() ? 11500 + Noise(2500) : 6000;
    return address == CELL_HIGH ? peak : -peak;
  }
  if (address >= CELL_STRENGTH && address < CELL_STRENGTH + 8) {
    if (level < 60) return (int16_t)(Gauss() * 600);
    float ratio = constrain(level / 10.0f, 3.0f, 55.0f);
    return (int16_t)(1024 * (1 + Gauss() * powf(10, -ratio / 20) / 1.414f));
  }
  if (address == CELL_PHASE) return phase += level > 80 ? 300 + Noise(40) : esp_random();
  if (address == CELL_LEVEL_AM) return max(1, level) * 16;
  return 0;
}

void FakeTEF::command(const uint8_t *data, size_t length) {
  memset(last, 0, sizeof(last));
  memcpy(last, data, min(length, sizeof(last)));
  if (length < 3) return;
  uint8_t module = data[0], number = data[1];
  if (module == 0x1E && number == 0x5A) { state = 0; type = 0x0E; standby = true; air = ssb = false; }          // Reset
  else if (module == 0x14) state = 1;                                                        // Patch starten
  else if (module == APPL && number == 5) state = 2;
  else if (module == APPL && number == 1 && length >= 5) standby = Word(data + 3) == 1;
  else if (module == MEMORY && number == 1 && length >= 7) type = data[6];
  else if (module == MEMORY && number == 2 && length >= 9) {
    const uint16_t cell = Word(data + 5), value = Word(data + 7);
    if (cell == CELL_KHZ) khz = data[8];
    if (cell == CELL_MPX - 1 && value) SampleMpx();
    // Tuner_Patch_Mode(): de laatste van deze cellen wordt boven 108 MHz overgeslagen
    if (cell == 0x0EA0 + 48) air = true;
    if (cell == 0x0EA0 + 46) ssb = value == 0x824B;
    if (cell == 0x0EA0 + 27) air = false;
  }
  else if ((module == FM || module == AM) && number == 1 && length >= 7) {                   // Tune_To
    if (Word(data + 3) == 5) return;                                                         // Verschuiving van SSB, van de patch
    if (Word(data + 3) == 4) return;                                                         // Korte AF-meting: we blijven waar we zijn
    am = module == AM;
    (am ? amFrequency : fmFrequency) = Word(data + 5);
    rdsStart = millis();
    rdsRead = 0;
  }
  else if (module == FM && number == 10 && length >= 7) bandwidth = Word(data + 3) ? 2360 : Word(data + 5);   // Automatisch: 236 kHz
  else if (module == AM && number == 10 && length >= 7) bandwidthAM = Word(data + 5);
  else if (module == FM && number == 81 && length >= 5) {
    rdsMode = Word(data + 3);
    rdsRead = BitsSent();
  }
}

void FakeTEF::answer(uint8_t *data, size_t length) {
  uint8_t module = last[0], number = last[1];
  if (module == APPL && number == 128) Put(data, length, 0, state < 2 ? state : standby ? 2 : am ? 4 : 3);
  else if (module == APPL && number == 130) {
    Put(data, length, 0, 0x0900 | type); Put(data, length, 1, 0x0200); Put(data, length, 2, 0x0500);          // V205
  }
  else if ((module == FM || module == AM) && (number == 128 || number == 129)) QualityAnswer(data, length);
  else if (module == FM && (number == 130 || number == 131)) RdsAnswer(data, length);
  else if (module == FM && number == 133) {
    const FmStation *s = StationFM();
    Put(data, length, 0, s && s->stereo && LevelFM(*s) > 150 ? 0x8000 : 0);
  }
  else if (module == MEMORY && number == 0x81) {     // 4 woorden tegelijk
    const int at = (Word(last + 5) - CELL_MPX) * 2;
    if (at >= 0 && at + length <= sizeof(mpx)) memcpy(data, mpx + at, length);
  }
  else if (module == MEMORY && number == 0x82) Put(data, length, 0, ReadCell(Word(last + 5)));
}

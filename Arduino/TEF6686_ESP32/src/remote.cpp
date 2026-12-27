// The screen of the headless build on a computer. There is no panel: what is drawn goes to the client as short orders, and
// the client keeps the picture. The ESP32 has no room for a copy of the screen, only for a checksum of the last picture row on
// every line, so what is drawn again without a change costs nothing.
//
// Lines from the tuner: # and then orders in bytes. 0a, 0d and 10 are sent as 10 and the byte with bit 6 turned over.
//   S                      start: black screen, all 256 colours of the table 0
//   C hi lo                colour (565) into the table, at the place RemotePlace() gives
//   P x:2 y c              pixel, c is a place in the table
//   F x:2 y w:2 h c        filled rectangle
//   I x:2 y w:2 ...        a row of a picture, until w pixels are there:
//        00-3f c           n + 1 pixels of one colour
//        40-7f             n + 1 pixels as on the line above
//        80-bf c c ...     n + 1 pixels
//        c0 hi lo          one pixel, and its colour goes into the table
//   M x:2 y w:2 n c c ...  the row that is there moves n pixels to the left, and n pixels come in at the end
//   L n                    brightness, 0 - 255
//   N n                    colours inverted
// A line with only e: all that was drawn so far belongs together, the client can show it. A text that changes is wiped first
// Lines to the tuner: s1 and s0 start and stop, sb asks for 921600 baud (answers sb, then sk at that speed after a k),
//   k<keys>                keys that are down: 1 BAND, 2 MODE, 4 BW, 8 the knob. Again at least every 2 s, as a sign of life (answers k)
//   r<n>                   turn the knob n clicks, above 0 is up
//   q<x>,<y> and q         touch and release
#include "remote.h"
#ifdef HEADLESS
#include "pins.h"
#include "constants.h"
#undef delay
#undef analogWrite

extern bool XDRGTKUSB, XDRGTKTCP, screenmute, screensavertriggered, touch_detect;
extern bool menu, BWtune, freqkeypadtune, freqBandPicker, spectrumvisible, logoView, invertdisplay;
extern unsigned long tottimer;
extern void MuteScreen(bool setting);

static const uint32_t FAST = 921600, NORMAL = 115200;

static bool active = false, wanted = false, leaving = false, lost = false, lineOpen = false;
static uint32_t heard = 0, baudAt = 0, leaveAt = 0;
static bool fast = false;
static uint8_t brightness = 255;
static bool inverted = false;

// ---- Out ----
static uint8_t out[1200];
static size_t used = 0;
static uint16_t table[256];
static uint16_t rowX[240], rowW[240];                // The last picture row on every line, width 0 for none
static const int FIXED = 9;
struct Row { uint32_t sum, head[3], tail; };        // Checksums: all pixels, without the first 1, 2 and 3, and the last FIXED
static Row rows[240];

// Pixels and short lines next to each other, as in the letters of a text: they go out as one row
static const int RUN = 64;
static uint16_t run[RUN];
static int runX = 0, runY = 0, runW = 0;
static bool shown = true;                            // Nothing was sent since the last e

static uint8_t RemotePlace(uint16_t color) { return (uint16_t)(color * 0x9E37) >> 8; }

static void SendOrders() {
  if (!used || lineOpen) return;
  static uint8_t line[256];
  size_t n = 0;
  line[n++] = '#';
  for (size_t i = 0; i < used; i++) {
    const uint8_t b = out[i];
    if (b == 0x0A || b == 0x0D || b == 0x10) {
      line[n++] = 0x10;
      line[n++] = b ^ 0x40;
    } else {
      line[n++] = b;
    }
    if (n >= sizeof(line) - 3) {
      RemoteSend(line, n);
      n = 0;
    }
  }
  line[n++] = '\n';
  used = 0;
  shown = false;
  RemoteSend(line, n);
}

static void EndRun();

static void Flush() {
  EndRun();
  SendOrders();
}

static void Shown() {
  Flush();
  if (shown || used || lineOpen) return;
  RemoteSend((const uint8_t *)"e\n", 2);
  shown = true;
}

static bool Room(size_t n) {
  EndRun();                                          // What was drawn first goes first
  if (used + n > sizeof(out)) SendOrders();
  if (used + n <= sizeof(out)) return true;
  lost = true;                                       // Halfway a line of the protocol: draw it all again later
  return false;
}

static void Put(uint8_t b) { out[used++] = b; }
static void Put2(uint16_t v) { Put(v >> 8); Put(v); }

static uint8_t Color(uint16_t color) {
  const uint8_t place = RemotePlace(color);
  if (table[place] != color) {
    Put('C');
    Put2(color);
    table[place] = color;
  }
  return place;
}

static void Touched(int y, int h) { for (int i = y; i < y + h; i++) rowW[i] = 0; }

bool RemoteActive() { return active; }
void RemoteLine(bool open) { lineOpen = open; }

// The pixels of an I
static void Encode(int w, const uint16_t *data, const uint16_t *above, bool swapped) {
  size_t literal = 0;                                // Place of the open 80-bf
  int literals = 0;
  for (int i = 0; i < w;) {
    int same = 1, copy = 0;
    while (i + same < w && same < 64 && data[i + same] == data[i]) same++;
    if (above) while (i + copy < w && copy < 64 && data[i + copy] == above[i + copy]) copy++;
    if (copy >= 2 && copy >= same) {
      Put(0x40 + copy - 1);
      i += copy;
      literals = 0;
      continue;
    }
    const uint16_t color = swapped ? __builtin_bswap16(data[i]) : data[i];
    const uint8_t place = RemotePlace(color);
    if (table[place] != color) {
      Put(0xC0);
      Put2(color);
      table[place] = color;
      i++;
      literals = 0;
    } else if (same >= 3) {
      Put(same - 1);
      Put(place);
      i += same;
      literals = 0;
    } else {
      if (!literals || literals == 64) {
        literal = used;
        literals = 0;
        Put(0);
      }
      Put(place);
      out[literal] = 0x80 + literals++;
      i++;
    }
  }
}

static void EndRun() {
  const int w = runW;
  if (!w) return;
  runW = 0;                                          // First: Room() comes back here
  bool same = true;
  for (int i = 1; i < w && same; i++) same = run[i] == run[0];
  if (!Room(same ? 11 : 6 + 3 * w + 2)) return;
  if (same) {
    const uint8_t c = Color(run[0]);
    if (w == 1) { Put('P'); Put2(runX); Put(runY); Put(c); }
    else { Put('F'); Put2(runX); Put(runY); Put2(w); Put(1); Put(c); }
  } else {
    Put('I'); Put2(runX); Put(runY); Put2(w);
    Encode(w, run, nullptr, false);
  }
}

static void AddRun(int x, int y, int w, uint16_t color) {
  if (runW && (y != runY || x != runX + runW || runW + w > RUN)) EndRun();
  if (!runW) { runX = x; runY = y; }
  while (w--) run[runW++] = color;
  Touched(y, 1);
}

void RemotePixel(int x, int y, uint16_t color) {
  if (active) AddRun(x, y, 1, color);
}

void RemoteFill(int x, int y, int w, int h, uint16_t color) {
  if (!active) return;
  if (h == 1 && w <= RUN) return AddRun(x, y, w, color);
  if (!Room(11)) return;
  const uint8_t c = Color(color);
  Put('F'); Put2(x); Put(y); Put2(w); Put(h); Put(c);
  Touched(y, h);
}

// The row that is there, n pixels to the left. False if the colours that come in do not fit in the table together
static bool Scroll(int x, int y, int w, int n, const uint16_t *data, bool swapped) {
  uint8_t places[3];
  uint16_t colors[3];
  for (int i = 0; i < n; i++) {
    colors[i] = swapped ? __builtin_bswap16(data[w - n + i]) : data[w - n + i];
    places[i] = Color(colors[i]);
  }
  for (int i = 0; i < n; i++) if (table[places[i]] != colors[i]) return false;
  Put('M'); Put2(x); Put(y); Put2(w); Put(n);
  for (int i = 0; i < n; i++) Put(places[i]);
  return true;
}

void RemoteRow(int x, int y, int w, const uint16_t *data, const uint16_t *above, bool swapped) {
  if (!active) return;
  // sums(k) = the sum of data[k + i] * B^i to the end, so sums(a) - B^(b - a) * sums(b) is that of the pixels a to b
  const uint32_t B = 16777619u;
  uint32_t sum = 0, power = 1, head[4] = {}, tail[13] = {}, powers[13] = {};                    // head[k] = sums(k), tail[k] = sums(w - k), powers[k] = B^(w - k)
  for (int i = w - 1; i >= 0; i--) {
    sum = sum * B + data[i] + 1;
    if (w - i < 13) tail[w - i] = sum;
    if (i < 4) head[i] = sum;
  }
  const bool known = rowW[y] == w && rowX[y] == x;
  Row &row = rows[y];
  if (known && row.sum == sum) return;
  int moved = 0;
  bool fixed = false;                                // The last FIXED pixels stay where they are: the marks behind the radio text
  if (known && w >= 40) {
    for (int i = 0; i < w - 12; i++) power *= B;
    for (int k = 12; k >= 1; k--, power *= B) powers[k] = power;
    for (int n = 1; n <= 3 && !moved; n++) {
      if (sum - powers[n] * tail[n] == row.head[n - 1]) {
        moved = n;
      } else if (tail[FIXED] == row.tail && sum - powers[FIXED + n] * tail[FIXED + n] == row.head[n - 1] - powers[FIXED + n] * row.tail) {
        moved = n;
        fixed = true;
      }
    }
  }
  if (!Room(moved ? 16 : 6 + 3 * w + 2)) return;
  rowX[y] = x;
  rowW[y] = w;
  row.sum = sum;
  row.tail = tail[FIXED];
  memcpy(row.head, head + 1, sizeof(row.head));
  if (moved) {
    if (Scroll(x, y, fixed ? w - FIXED : w, moved, data, swapped)) return;
    if (!Room(6 + 3 * w + 2)) { rowW[y] = 0; return; }
  }
  Put('I'); Put2(x); Put(y); Put2(w);
  Encode(w, data, above, swapped);
}

void RemoteInvert(bool on) {
  inverted = on;
  if (active && Room(2)) { Put('N'); Put(on); }
}

void RemotePwm(uint8_t pin, int value) {
  if (pin != CONTRASTPIN) return analogWrite(pin, value);
  brightness = constrain(value, 0, 255);
  if (active && Room(2)) { Put('L'); Put(brightness); }
}

// ---- In ----
static char line[20];
static uint8_t length = 0;
static char queue[256];                              // Commands for XDRGTKRoutine()
static uint8_t head = 0, tail = 0;
static int turns = 0;

// A short press stays until it is seen: the main loop can be away for a while
struct Contact {
  bool down, released;
  uint32_t since, seen, lasted;                      // lasted: how long it was down, so that a long press that is seen late is still long
  void set(bool on) {
    if (on && (!down || released)) { down = true; released = false; since = millis(); seen = 0; }
    else if (!on && !released) { released = true; lasted = constrain(millis() - since, 80, 6000); }
  }
  bool read() {
    if (!down) return false;
    const uint32_t now = millis();
    if (released && (seen ? now - seen >= lasted : now - since > 3000)) return down = false;
    if (!seen) seen = now | 1;
    return true;
  }
};
static Contact keys[4], finger;
static uint16_t touchX, touchY;

static bool ViewOpen() { return menu || BWtune || freqkeypadtune || freqBandPicker || spectrumvisible || logoView; }

static void Leave() {                                // MODE closes whatever is open, see RemoteButton()
  if (!leaving) leaveAt = millis();
  leaving = true;
}

static void Speed(bool quick) {
  if (fast == quick) return;
  Serial.flush();
  Serial.updateBaudRate(quick ? FAST : NORMAL);
  fast = quick;
}

static void Release() {
  for (Contact &key : keys) key.set(false);
  finger.set(false);
  turns = 0;
}

void RemoteEnd() {
  Release();
  if (active) Leave();
  active = wanted = lost = false;
  used = 0;
  runW = 0;
  baudAt = 0;
}

static void Gone() {                                 // The next client starts with x, at the normal speed
  if (fast) XDRGTKUSB = false;
  RemoteEnd();
  Speed(false);
}

static void Handle() {
  heard = millis();
  if (line[0] == 'x' || line[0] == 'X') RemoteEnd();                                            // Here and not in XDRGTKRoutine(): an s1 can come right after it
  switch (line[0]) {
    case 'k': {
      const int down = atoi(line + 1);
      for (int i = 0; i < 4; i++) keys[i].set(down >> i & 1);
      RemoteSend((const uint8_t *)(baudAt ? "\nsk\n" : "\nk\n"), baudAt ? 4 : 3);                 // The client sees that the tuner is there, also in a menu
      baudAt = 0;
      return;
    }
    case 'r':
      turns = constrain(turns + atoi(line + 1), -50, 50);
      return;
    case 'q':
      if (const char *comma = strchr(line, ',')) {
        touchX = constrain(atoi(line + 1), 0, 319);
        touchY = constrain(atoi(comma + 1), 0, 239);
        finger.set(true);
        touch_detect = true;
      } else {
        finger.set(false);
      }
      return;
    case 's':
      if (line[1] == '1') {
        wanted = true;
        active = false;
        if (ViewOpen()) Leave();
      } else if (line[1] == '0') {
        RemoteEnd();
        RemoteSend((const uint8_t *)"s0\n", 3);
        Speed(false);
      } else if (line[1] == 'b' && XDRGTKUSB) {
        RemoteSend((const uint8_t *)"sb\n", 3);
        Speed(true);
        baudAt = heard | 1;
      }
      return;
  }
  if (menu && line[0] != 'x' && line[0] != 'X') return;                                         // Not handled in the menu, and not wanted anymore after it
  if ((uint8_t)(tail - head - 1) <= length + 1) return;
  for (uint8_t i = 0; i < length; i++) queue[head++] = line[i];
  queue[head++] = '\n';
}

static void Pump() {
  if (!(XDRGTKUSB || XDRGTKTCP) || lineOpen) return;
  for (int c; (c = RemoteReceive()) >= 0;) {
    if (c == '\r') continue;
    if (c != '\n') {
      if (length < sizeof(line)) line[length++] = c;
      continue;
    }
    if (length && length < sizeof(line)) {
      line[length] = 0;
      Handle();
    }
    length = 0;
  }
  if (baudAt && millis() - baudAt > 2000) {          // This speed does not work with the USB chip
    baudAt = 0;
    Speed(false);
    length = 0;
  }
  if (active && millis() - heard > 6000) Gone();     // Here as well, a game has its own loop
  if (turns) RemoteTurn(turns);
}

bool RemoteRead(char &c) {
  if (head == tail) return false;
  c = queue[tail++];
  return true;
}

static bool MainLoop() {                             // Not from the tasks that load the patch or receive RDS2
  static TaskHandle_t loopTask = nullptr;
  if (!loopTask) loopTask = xTaskGetHandle("loopTask");
  return xTaskGetCurrentTaskHandle() == loopTask;
}

void RemoteDelay(uint32_t ms) {
  if (!MainLoop() || !(XDRGTKUSB || XDRGTKTCP)) return delay(ms);
  const uint32_t start = millis();
  Shown();                                           // A pause is there to look at something
  do {
    Pump();
    const uint32_t gone = millis() - start;
    if (gone >= ms) break;
    delay(min<uint32_t>(ms - gone, 10));
  } while (true);
}

int RemoteButton(uint8_t pin) {
  if (leaving) {
    if (!ViewOpen()) leaving = false;
    else return pin == MODEBUTTON && (millis() - leaveAt) % 400 < 150 ? LOW : HIGH;
  }
  if (!active) return HIGH;
  Flush();
  Pump();
  const int key = pin == BANDBUTTON ? 0 : pin == MODEBUTTON ? 1 : pin == BWBUTTON ? 2 : pin == ROTARY_BUTTON ? 3 : -1;
  return key >= 0 && keys[key].read() ? LOW : HIGH;
}

bool RemoteTouch(uint16_t &x, uint16_t &y) {
  if (!active) return false;
  Flush();
  Pump();
  x = touchX;
  y = touchY;
  return finger.read();
}

void RemoteTick() {
  const bool client = XDRGTKUSB || XDRGTKTCP;
  Pump();
  if ((active || wanted || fast) && (!client || millis() - heard > 6000)) Gone();
  if (leaving && !ViewOpen()) leaving = false;
  if (leaving) return;
  if (wanted || (lost && active && !ViewOpen())) {
    RemoteSend((const uint8_t *)"s1\n", 3);
    wanted = lost = false;
    memset(table, 0, sizeof(table));
    memset(rowW, 0, sizeof(rowW));
    used = 0;
    runW = 0;
    active = true;
    Put('S');
    Put('N'); Put(inverted);
    screensavertriggered = false;
    tottimer = millis();
    screenmute = true;
    MuteScreen(0);                                   // Builds the screen that was on
  } else if (!active && !screenmute) {
    MuteScreen(1);                                   // Nobody looks
  }
  Shown();
}
#endif

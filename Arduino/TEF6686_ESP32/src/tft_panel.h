#ifndef TFT_PANEL_H
#define TFT_PANEL_H
#include <TFT_eSPI.h>
#include "config.h"

// Fonts shared by the display and the sprites, see tft_panel.cpp
void LoadSharedFont(TFT_eSPI &target, const uint8_t *font);
void UnloadSharedFont(TFT_eSPI &target);

// The panel size is a runtime setting (Main settings -> Device -> ARS display), so this
// subclass exposes what TFT_eSPI only accepts in its constructor. Standard panels are
// 240 x 320 (landscape at rotation 3 / 1, BGR); the ARS panel is 320 x 240 (landscape
// at rotation 0 / 2, RGB).
class TFTPanel : public TFT_eSPI {
  public:
    using TFT_eSPI::TFT_eSPI;
    void loadFont(const uint8_t *font) { LoadSharedFont(*this, font); }
    void unloadFont() { UnloadSharedFont(*this); }
    void setPanelSize(int16_t w, int16_t h) {
      _init_width = _width = w;
      _init_height = _height = h;
      resetViewport();
    }
#ifdef HEADLESS
    // There is no panel: all that is drawn ends in these, and goes to the client (see remote.cpp)
    using TFT_eSPI::drawPixel;
    using TFT_eSPI::pushImage;
    void drawPixel(int32_t x, int32_t y, uint32_t color) override;
    void drawFastVLine(int32_t x, int32_t y, int32_t h, uint32_t color) override { fillRect(x, y, 1, h, color); }
    void drawFastHLine(int32_t x, int32_t y, int32_t w, uint32_t color) override { fillRect(x, y, w, 1, color); }
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) override;
    void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data) { picture(x, y, w, h, data, w, !_swapBytes); }
    void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t *data) { picture(x, y, w, h, data, w, !_swapBytes); }
    void picture(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data, int32_t stride, bool swapped);
    void invertDisplay(bool on);
    uint16_t getTouchRawZ();
    uint8_t getTouch(uint16_t *x, uint16_t *y, uint16_t threshold = 600);
    void setTouch(uint16_t *) {}
    void calibrateTouch(uint16_t *, uint32_t, uint32_t, uint8_t) {}
  private:
    bool clip(int32_t &x, int32_t &y, int32_t &w, int32_t &h);
#endif
};

// A sprite for the panel. In the headless build it goes to the client; it has to be 16 bits
#ifdef HEADLESS
class PanelSprite : public TFT_eSprite {
  public:
    explicit PanelSprite(TFTPanel *panel) : TFT_eSprite(panel), panel(panel) {}
    void pushSprite(int32_t x, int32_t y) { pushSprite(x, y, 0, 0, _dwidth, _dheight); }
    bool pushSprite(int32_t tx, int32_t ty, int32_t sx, int32_t sy, int32_t sw, int32_t sh);
  private:
    TFTPanel *panel;
};
#else
using PanelSprite = TFT_eSprite;
#endif

// The sprites of the main screen take their memory from one block that is reserved first thing at the start, where
// there is still room in one piece. When they are all given back that block is free as a whole, which a decoder
// that needs 45 kB in one piece (PNG) can then use; plain calloc() puts the sprites in different corners of the heap
class FontSprite : public PanelSprite {
  public:
    using PanelSprite::PanelSprite;
    void loadFont(const uint8_t *font) { LoadSharedFont(*this, font); }
    void unloadFont() { UnloadSharedFont(*this); }
    void *createSpriteArena(int16_t w, int16_t h);                                              // From the block, else from the heap
    void deleteSprite();
    static void ArenaInit(size_t bytes);
    static void *ArenaFree(size_t bytes);                                                       // The block when no sprite is in it, else nullptr
  private:
    bool fromArena = false;
};
#endif

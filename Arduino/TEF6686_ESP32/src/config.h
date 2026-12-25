#ifndef CONFIG_H
#define CONFIG_H

// Compile-time options. This file is included by constants.h, so every source file sees the
// same settings. Uncomment a line to enable the option.

#define DYNAMIC_SPI_SPEED       // Dynamic SPI speed, needs https://github.com/PE5PVB/TFT_eSPI_DynamicSpeed
#define HAS_AIR_BAND            // Air band, AM, SSB, CW and NFM on 108 - 327 MHz.
// #define DEEPELEC_DP_66X      // DEEPELEC DP-66X portable: defaults for that model after a factory reset.
                                // PlatformIO: build the env "dp666", which sets this define. Arduino IDE: uncomment.
// #define ATTAKY               // Attaky Radio series (ESP32-S3 Core + FM/AM module), see src/attaky.h.
                                // PlatformIO: build the env "attaky", which sets this define and the
                                // display settings. Arduino IDE: uncomment, select "ESP32S3 Dev Module"
                                // with 16 MB flash, PSRAM disabled and partitions_attaky.csv, and copy
                                // the TFT_eSPI settings from [env:attaky] in platformio.ini into the
                                // library's User_Setup.h.
#define HEADLESS                // No display, buttons, encoder or squelch knob: the tuner is operated over USB with
                                // the XDR-GTK protocol, see the README. For the classic ESP32 only.
                                // PlatformIO: build the env "headless", which sets this define. Arduino IDE: uncomment.

// #define TUNER_CRYSTAL 9216   // Crystal of the tuner in kHz: 4000, 9216, 12000 or 55467. Without this line GPIO15 (D15)
                                // chooses it at every start, which is chance when nothing is connected to that pin.

#if defined(TUNER_CRYSTAL) && TUNER_CRYSTAL != 4000 && TUNER_CRYSTAL != 9216 && TUNER_CRYSTAL != 12000 && TUNER_CRYSTAL != 55467
#error "TUNER_CRYSTAL has to be 4000, 9216, 12000 or 55467"
#endif

#if defined(HEADLESS) && defined(ATTAKY)
#error "HEADLESS is for the classic ESP32, it can not be combined with ATTAKY"
#endif

#endif

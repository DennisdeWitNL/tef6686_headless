[![contributions welcome](https://img.shields.io/badge/contributions-welcome-brightgreen.svg?style=flat)](https://github.com/PE5PVB/TEF6686_ESP32#contributing)
[![License](https://img.shields.io/badge/license%20-%20GNU_GPLv3-GPLv3?color=blue)](https://github.com/PE5PVB/TEF6686_ESP32/blob/main/LICENSE)

# Note:
The version in the repository is an ongoing development. It could and will contain bugs. To make sure you use the latest fully tested firmware, check the releases!



# TEF6686_ESP32
Advanced Tuner software for NXP TEF668x tuners with ESP32 board\
More information: https://www.pe5pvb.nl/tef6686/

## Wiki
- [About the software & features](https://github.com/PE5PVB/TEF6686_ESP32/wiki)
- [Getting started](https://github.com/PE5PVB/TEF6686_ESP32/wiki#getting-started)
- [How to install the software](https://github.com/PE5PVB/TEF6686_ESP32/wiki/Installing-the-software)
- [How to use memory channels](https://github.com/PE5PVB/TEF6686_ESP32/wiki/How-to-use-memory-channels)
- [How to use the FM DX scanner](https://github.com/PE5PVB/TEF6686_ESP32/wiki/How-to-use-the-FM-DX-scanner)
- [Menu options explained](https://github.com/PE5PVB/TEF6686_ESP32/wiki/Menu-options-explained)

## Contributing
We are open for a new ideas in our project. Feel free to share your thoughts in [Discussions](https://github.com/PE5PVB/TEF6686_ESP32/discussions).\
You can also contribute your own code using [Pull Requests](https://github.com/PE5PVB/TEF6686_ESP32/pulls). We will review it and merge into main branch.

You are using our software and you found a difficulty? Please create new [issue](https://github.com/PE5PVB/TEF6686_ESP32/issues) and describe your problem.

We also would like to invite you to join our Discord community where we share our ideas and help each other with some issues.\
[<img alt="Join the TEF6686 Discord community!" src="https://i.imgur.com/lI9Tuxf.png" height="120">](https://discord.gg/ZAVNdS74mC)  

Special thanks to all [contributors](https://github.com/PE5PVB/TEF6686_ESP32/graphs/contributors). You are awesome! ❤️
## Attaky Radio series
The firmware also runs on the Attaky Core (ESP32-S3) with the FM/AM radio module. Build the PlatformIO env `attaky`, or uncomment `ATTAKY` in `src/config.h` for the Arduino IDE and follow the notes there. Keys: LEFT / RIGHT tune, UP / DOWN volume, SELECT is the encoder push, L1 is MODE, R1 is BAND (L1 + R1 held locks the keys), the ninth key is BW and POWER switches the screen off and on. The key combinations at power-up work as on the other models, with SELECT as the encoder push. Based on the port by [Attaky](https://github.com/Attaky-Module/TEF6686_ESP32).

## Without a display (headless)
The PlatformIO env `headless` (`pio run -e headless -t upload`), or `HEADLESS` in `src/config.h` for the Arduino IDE, builds the firmware for an ESP32 with a TEF668x tuner and nothing else. No display, buttons, encoder or squelch knob is needed: those pins are ignored and can stay open. The tuner is operated over the USB serial port (115200 baud) with the XDR-GTK protocol, for example from XDR-GTK or another program that speaks this protocol.

To try it without a client, open a serial monitor at 115200 baud with a newline as line end:

| Send | Meaning |
|------|---------|
| `x` | Connect, answers `OK`. The tuner then sends the signal level (`S...`) and RDS data (`P...`, `R...`) |
| `T98000` | Tune to 98.000 MHz (in kHz; 144 - 27000 kHz selects LW, MW or SW) |
| `Y100` | Volume, `Y0` mutes |
| `d1` | Also send what the main screen shows (`$...`, 10 times a second): level, ultrasonic noise and multipath (0.1 %), offset, C/N, deviation (0.1 kHz, on AM the modulation in %), bandwidth and its setting, iMS, EQ, tune mode, muted, band, RDS, bad RDS blocks, squelch, modulation (as `m`), 10 Hz steps below the kHz. `d0` stops it |
| `p1` | FM only: also send the MPX spectrum, as BW + BAND shows on a display (`p...`, up to 10 times a second): sample rate (Hz), number of samples, polar stereo, pilot and RDS (0.1 kHz), MPX power (0.1 dBr), then two hex digits for every step of rate / samples from 0 Hz: 200 is 75 kHz deviation, a step is 0.5 dB. Answers `p1`, or `p-1` when it is not possible. `p0` stops it |
| `s1` | Send the screen: everything the firmware would draw on a display, as lines that start with `#` (binary, the format is in `src/remote.cpp`). Answers `s1`. `s0` stops it. Over USB, `sb` first asks for 921600 baud: answers `sb`, then `sk` at the new speed after a `k`; without one within 2 s it goes back to 115200 |
| `k<n>` | The keys that are down, added up: 1 BAND, 2 MODE, 4 BW, 8 the encoder. Repeat it at least every 2 s as a sign of life; answers `k`. Without any `s`, `k`, `r`, `q` or other command for 6 s the screen stops |
| `r<n>` | Turn the encoder n clicks, `r-1` the other way |
| `q<x>,<y>` | Touch the screen at 0 - 319, 0 - 239. `q` releases it |
| `m0` - `m8` | The modulation: AM, USB, LSB, NFM, CW, RTTY, SAM, FM (wide), PSK31. On LW and MW only AM and SAM, on SW all of them, from 108 MHz all but PSK31, below that only FM. Answers `m-1` when it is not possible |
| `t<frequency in 10 Hz>` | Tune below 1 kHz, e.g. `t1420050` for 14200.5 kHz. On SW in USB, LSB, CW, RTTY and PSK31, from 108 MHz also in AM and NFM |
| `i` | How the crystal of the tuner was chosen at the start: `i<reading of GPIO15>,<kHz>,<1 when nothing is connected to GPIO15>`. The reading is -1 when `TUNER_CRYSTAL` in `src/config.h` sets the crystal. An open pin gives a different choice from one start to the next: connect 10k to GND for 9.216 MHz, 10k to 3V3 for 4 MHz, or a divider that gives 1 V for 12 MHz or 2 V for 55.46667 MHz |
| `X` | Disconnect |

When the tuner is not found the serial port shows a line that starts with `ERROR:` three times, and after 6 seconds the ESP32 starts again. The menu can not be reached in this build; settings stored earlier by a normal build stay in use, except for the squelch, the screen saver, the power-off timer and the USB mode.

## Shortwave schedule
The station names shown on LW, MW and SW come from the EiBi shortwave schedule by Eike Bierwirth, http://www.eibispace.de/. The tuner downloads the current schedule on request (Download EiBi schedule under AM settings) and stores a compact copy in its flash. EiBi lists are free to use within third-party software; please report mistakes in the schedule to EiBi, not here.

## License
This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details. 

## If you like this software
[!["Buy Me A Coffee"](https://www.buymeacoffee.com/assets/img/custom_images/orange_img.png)](https://www.buymeacoffee.com/pe5pvb)


# TEF6686 headless

An FM/AM tuner made of a TEF668x and an ESP32, without a display, buttons or encoder. Your computer is the screen and the controls, over a single USB cable.

> [!NOTE]
> The firmware is based on **[TEF6686_ESP32 by PE5PVB](https://github.com/PE5PVB/TEF6686_ESP32)** (v3.0.0). All credit for the original firmware goes to PE5PVB and its contributors. This is a modified version: please report problems with the headless version or TEF6686 Display here, not to the original project. For the radio features and menus, see the [original wiki](https://github.com/PE5PVB/TEF6686_ESP32/wiki).

> [!WARNING]
> **Use this at your own risk.** The author is not liable for bricked or damaged TEF modules, ESP32 boards, computers or other equipment. See the [disclaimer](#disclaimer).

| Folder | Contents |
|---|---|
| [`Arduino/TEF6686_ESP32`](Arduino/TEF6686_ESP32/README.md) | The ESP32 firmware, with a list of all serial commands |
| `Arduino/libraries` | The libraries it needs, already configured, for the Arduino IDE |
| [`TEF6686_Qt`](TEF6686_Qt/README.md) | TEF6686 Display: the screen and controls for macOS and Windows |
| [`TEF6686_Simulator`](TEF6686_Simulator/README.md) | Runs the firmware on a Mac with a simulated tuner, for testing without hardware |

**Contents:** [Read this first](#read-this-first) · [Wiring](#wiring) · [Flashing](#flashing-with-the-arduino-ide) · [First use](#first-use) · [Crystal and D15](#the-crystal-and-d15) · [Simulator](#the-simulator) · [Troubleshooting](#troubleshooting) · [Disclaimer](#disclaimer)

## Read this first

- **Set the crystal.** With nothing connected to D15 the firmware picks a crystal frequency by chance, and reception can be gone after the next start. See [The crystal and D15](#the-crystal-and-d15).
- **Use the source code from this repository.** The ready-made releases of the original project do not contain the headless functions, and flashing one replaces this firmware.
- **Use the `Custom` partition scheme** in the Arduino IDE. The firmware is too large for the default one.
- **Only one program can use the USB port at a time.** Close the Serial Monitor, XDR-GTK and TEF6686 Display before flashing, and the other programs before connecting.

## Wiring

You need a classic ESP32 with at least 4 MB flash (not an S2, S3 or C3) and a module with a TEF668x.

| ESP32 | Tuner module |
|---|---|
| D21 (GPIO21) | SDA |
| D22 (GPIO22) | SCL |
| GND | GND |
| D15 (GPIO15) | Not connected to the module: resistors here select the crystal, see [The crystal and D15](#the-crystal-and-d15) |

Check which supply voltage your module needs. The pins for a display, buttons and encoder can stay open. Disconnect the power before you change the wiring.

## Flashing with the Arduino IDE

### 1. Install the ESP32 boards
1. Under *Preferences → Additional boards manager URLs*, add:

       https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json

2. In *Tools → Board → Boards Manager*, install **esp32 by Espressif Systems**. The original project prescribes version **3.x**.

### 2. Use the included libraries
Set *Preferences → Sketchbook location* to the `Arduino` folder of this repository and restart the IDE. It then uses the libraries in `Arduino/libraries`.

You can also copy those folders to your own `Arduino/libraries`. Do not replace `TFT_eSPI` with the version from the Library Manager: the firmware needs the included [modified version](https://github.com/PE5PVB/TFT_eSPI_DynamicSpeed) and its `User_Setup.h`, even without a display.

### 3. Open the sketch and check the options
Open `Arduino/TEF6686_ESP32/TEF6686_ESP32.ino`. In `src/config.h`:
- `#define HEADLESS` has to be on. It already is.
- Set `TUNER_CRYSTAL` if you do not use resistors on D15, see [below](#option-1-fix-it-in-the-firmware).

### 4. Set the board options
In the *Tools* menu:

| Option | Value |
|---|---|
| Board | **ESP32 Dev Module** |
| Port | The USB port of the ESP32 |
| **Partition Scheme** | **Custom** (uses `partitions.csv` next to the sketch) |
| **Upload Speed** | **921600**; use 115200 if uploading fails |
| Flash Size | 4MB (32Mb) |
| Flash Mode | QIO; try DIO if the board does not start |
| Flash Frequency | 80MHz |
| CPU Frequency | 240MHz (WiFi/BT) |
| PSRAM | Disabled |
| Core Debug Level | None; debug messages would mix with the tuner's data |
| Erase All Flash Before Sketch Upload | Disabled, see below |

The upload speed only applies to flashing. **The tuner itself communicates at 115200 baud**, so that is the speed for the Serial Monitor.

### 5. Upload
Click *Upload*. If it stays at `Connecting...`, hold the **BOOT** button on the ESP32 until writing starts.

**Erase All Flash** deletes everything stored on the ESP32: settings, memory channels, Wi-Fi details, logbook and downloaded schedule. Enable it for one upload if the ESP32 had other firmware with a different partition layout, or to go back to the default settings. Turn it off again afterwards.

### Alternative: PlatformIO
All settings are already in `platformio.ini`:

    cd Arduino/TEF6686_ESP32
    pio run -e headless -t upload

This uses its own fixed version of the ESP32 platform.

## First use

1. **Build TEF6686 Display.** This needs Qt 6.5 or newer with the Qt Serial Port module, CMake and Ninja. From the `TEF6686_Qt` folder run:

       scripts/build-macos-release.sh          (macOS)
       scripts\build-windows-release.cmd       (Windows)

2. **Connect:** choose the USB port and click *Connect*. The program first connects at 115200 baud and then switches to 921600 by itself for a smooth picture.
3. **Check the crystal** with *Tuner → Crystal and D15*, and fix the value once reception is good.

If the port does not appear, you may need the driver for the USB chip on your ESP32 board, usually a CP210x or CH340. A charge-only USB cable does not work either.

### Controls

| Tuner | In TEF6686 Display | Keyboard |
|---|---|---|
| Encoder | Scroll wheel, or drag the edge of the knob | Arrow keys |
| Press the encoder | Click the middle of the knob | Enter or space |
| BAND, MODE, BW | The buttons; hold for a long press | B, M, W |
| Touch | Click on the screen | |

Hold MODE to open the menu, and hold BAND for the advanced RDS screen.

The original button combinations at power-up, such as a factory reset with BW + encoder, do not work without physical buttons. For a reset, flash with *Erase All Flash*.

### Wi-Fi
Wi-Fi is off by default and can be set up in the tuner's menu. Programs then connect to port `7373`. **The default password is `password`: change it**, and do not open this port to the internet.

### Other programs
XDR-GTK also works, at 115200 baud, but does not show the tuner's screen.

## The crystal and D15

### Why this matters
The tuner module has a crystal that provides the clock for the TEF668x. Modules exist with four frequencies: 4, 9.216, 12 and 55.46667 MHz. At every start the firmware has to tell the tuner which one is fitted. If that is wrong there is usually no reception, even though the connection to the computer works.

The firmware cannot detect the crystal itself. It measures the voltage on **D15** (GPIO15) once at start-up, and resistors set that voltage.

**With nothing connected to D15, the reading is chance.** The tuner may then work now and not after the next start.

### Which crystal do I have?
- **Look at the module.** The frequency is often printed on the metal crystal, for example `9.216` or `4.000`.
- **Or look in TEF6686 Display** while reception is good: *Tuner → Crystal and D15* shows the selected crystal. With good reception, that is the right one.
- **No reception and no marking?** Try the four values one by one with option 1.

### Option 1: fix it in the firmware
No soldering needed. In `Arduino/TEF6686_ESP32/src/config.h`, remove the `//` in front of this line and enter your crystal:

```cpp
#define TUNER_CRYSTAL 9216
```

| Crystal | Value |
|---|---|
| 4 MHz | `4000` |
| 9.216 MHz | `9216` |
| 12 MHz | `12000` |
| 55.46667 MHz | `55467` |

Then flash the firmware again. D15 is no longer used. Change the value if you later use a module with a different crystal.

### Option 2: resistors on D15
Useful if you want the same firmware on different tuners. Leave `TUNER_CRYSTAL` commented out.

| Crystal | D15 to 3V3 | D15 to GND | Voltage on D15 | Accepted reading |
|---|---|---|---|---|
| 9.216 MHz | – | 10k | 0 V | below 300 |
| 12 MHz | 22k | 10k | about 1 V | 751 – 1349 |
| 55.46667 MHz | 10k | 15k | about 2 V | 1951 – 2549 |
| 4 MHz | 10k | – | 3.3 V | anything else |

```text
      3V3
       │
    [ 22k ]
       │
       ├───── D15        example: 12 MHz
       │
    [ 10k ]
       │
      GND
```

- Use **3V3, never 5V (VIN)**: the ESP32 pins cannot handle 5 V.
- Do not connect the crystal itself to D15. It stays on the module.
- Restart the ESP32 afterwards, because D15 is only read at start-up.
- With D15 pulled to GND, the ESP32's own boot messages no longer appear in a serial monitor. This is normal.

### Checking it
*Tuner → Crystal and D15* in TEF6686 Display shows the selected crystal, the reading of D15 and whether anything is connected to it. If D15 is open, the program also says so when it connects.

Without the program, use a serial monitor at 115200 baud with newline as the line ending. Send `x`, then `i`. The answer is `i<reading>,<kHz>,<open>`:

| Answer | Meaning |
|---|---|
| `i0,9216,0` | Resistor to GND, 9.216 MHz selected |
| `i-1,9216,0` | Fixed with `TUNER_CRYSTAL` |
| `i412,4000,1` | D15 is open: 4 MHz was selected by chance |

The reading ranges from 0 to 4095.

## The simulator

### What it is for
The simulator lets you try everything on a Mac without an ESP32 or a tuner. It runs the real firmware in an emulated ESP32; only the TEF6686 is simulated, with made-up stations. Use it to:
- get to know the tuner's screen, menus and controls before you build anything;
- try TEF6686 Display or XDR-GTK without hardware;
- test changes to the firmware or the program before flashing a real tuner.

It has no sound, and signal levels and RDS errors are made up, so it says nothing about real reception. It also always uses 9.216 MHz, so you cannot use it to find out which crystal you have.

### Requirements
- A Mac with an Apple chip. It does not run on Windows or on Intel Macs.
- Python 3.12 or newer and Node.js 20.11 or newer.
- A few packages from [Homebrew](https://brew.sh):

      brew install sdl2 pixman glib gettext

### Starting it
1. **Set it up once.** This downloads the emulator and build tools into the simulator's own folder and builds the firmware. It needs an internet connection and takes a few minutes the first time.

       cd TEF6686_Simulator
       python3 setup.py

2. **Start it.** Leave the terminal window open; Ctrl+C stops the simulator.

       node server.mjs

3. **Wait** for `The firmware is running and connected.`, then connect in one or more of these ways:

| Program | How to connect |
|---|---|
| TEF6686 Display (full screen, menus and buttons) | *Tuner → Connect over network*: address `localhost`, port `7373`, password `password` |
| Web browser (main screen only) | Open http://localhost:8686 |
| XDR-GTK | Connect over the network: host `localhost`, port `7373`, password `password` |

The simulator only accepts connections from the same computer.

Run `python3 setup.py` again after changing the firmware or the made-up stations. This also resets the simulated tuner's settings. If a port is already in use, choose others, for example `WEB_PORT=8687 XDR_PORT=7374 node server.mjs`.

More details, including how to change the stations and run the tests, are in the [simulator's README](TEF6686_Simulator/README.md).

## Troubleshooting

| Problem | What to check |
|---|---|
| Connected, but no reception | The crystal first (*Tuner → Crystal and D15*), then the antenna |
| Reception comes and goes between restarts | D15 is probably open: fix the crystal |
| The serial port repeats `ERROR:` | The tuner was not found or not recognised: check SDA, SCL, GND and the power supply |
| The sketch is too large, or the ESP32 keeps restarting after flashing | Set *Partition Scheme* to *Custom* |
| Compile errors in `TFT_eSPI` | Use the included library, not the one from the Library Manager |
| Uploading fails | Close other programs, hold BOOT, set *Upload Speed* to 115200, or try another cable |
| Connecting fails | Another program is using the USB port |
| TEF6686 Display does not show the tuner's screen | Flash the latest firmware from this repository and check that *View → Screen of the tuner* is on |
| Unreadable text in the Serial Monitor | Set it to 115200 baud |

## Disclaimer

This software and documentation are provided "as is", without warranty of any kind. Building, wiring, flashing and using the tuner is entirely at your own risk. To the extent permitted by law, the author is not liable for any damage or loss, including bricked or damaged TEF modules, ESP32 boards, computers or other equipment, and loss of data.

See also sections 15 and 16 of the [GNU GPL v3](Arduino/TEF6686_ESP32/LICENSE).

## License

The firmware is licensed under the [GNU GPL v3](Arduino/TEF6686_ESP32/LICENSE) or later, like the original [TEF6686_ESP32](https://github.com/PE5PVB/TEF6686_ESP32). The libraries in `Arduino/libraries` have their own licenses.

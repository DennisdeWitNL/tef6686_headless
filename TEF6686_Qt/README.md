# TEF6686 Display

Virtual display and controls for a TEF6686 tuner with the headless firmware (`../Arduino/TEF6686_ESP32`), for macOS and Windows. One window per tuner; start the program as many times as you have tuners.

## Language
The program is in English unless you choose *Nederlands* under *View → Language / Taal*. This takes effect immediately (the connection is briefly re-established) and is remembered; other open windows follow when you restart them. The language of the tuner's own screen is set in the tuner's menu.

The texts in the source code are Dutch, with the English ones in `resources/en.json`. A test checks that none are missing.

## Multiple tuners
- **Windows:** simply start `TEF6686Display.exe` again. **macOS:** *Tuner → New window* (Cmd+N), or right-click the icon in the Dock. (On the Mac, double-clicking brings the open window to the front.)
- Each window is a separate program. A port that is already open in another window is marked as such in the list.
- *Tuner → Rename* puts your own name in the title bar. The name and volume are remembered per USB port.
- *View → Display only* (Cmd/Ctrl+D) and *Always on top* are useful for placing several side by side.
- For a fixed setup, for example in a shortcut:

      TEF6686Display.exe --port COM5 --name "Roof"
      open -n TEF6686Display.app --args --port cu.usbserial-110 --name "Roof"

## Connecting
- **USB:** choose the port and click *Connect*. Only one program at a time can use a port, so close XDR-GTK and the Serial Monitor.
- **Network:** choose *Network (Wi-Fi or simulator)*. For the simulator: `localhost`, port `7373`, password `password`. With `--connect address:port --password password` it connects right away; the password is not saved.

Regular firmware works too, but then the Δ meter, CN, iMS and EQ, among others, stay empty.

## The tuner's screen
With the latest headless firmware, the window shows the tuner's real screen: exactly what would appear on a built-in display, including all menus, RDS screens, the band spectrum, the DX scan, the logbook, themes and games.

| Tuner | Mouse | Keyboard |
|---|---|---|
| Touch | Click on the screen | |
| Encoder | Drag the edge of the knob, click the left or right of the edge, or use the scroll wheel | Arrow keys |
| Press the encoder | Middle of the knob | Enter or space |
| BAND, MODE, BW | The buttons; hold for a long press | B, M, W |
| Two at once, such as BW + BAND | *MPX*, *SPECTRUM* or *LOCK*; or right-click (or Shift-click) one button and click (left or right) the other | Both keys together, such as W + B |

- The light on a button is on while it is pressed. The three combinations work from the main screen.
- Hold MODE to open the menu, hold BAND for the advanced RDS. Click on the screen first if the keyboard does nothing.
- While a menu is open, the program's other buttons do nothing.
- Switching off only turns off the picture; a key or the scroll wheel wakes the tuner. Brightness above 50% makes no difference.
- *View → Screen of the tuner* turns this off; the program's own display then returns. This also happens with older firmware.
- Over USB, the program switches to 921600 baud. If that fails, it stays at 115200 and the picture refreshes slowly.

## Frequency and modulation
- Choose MHz or kHz next to the frequency box. FM runs from 46 to 327.1 MHz (with gaps above 210.3 MHz), AM from 5 to 32766 kHz.
- The *74–87.5* button goes to the band below FM (3.5 metres), on the last frequency used there; *Scan* also has a range for it. The encoder and *Seek* stay within the limits in the tuner's menu: set the lower limit (Low Edge) in the FM settings to 74 MHz to go below 87.5 with them as well.
- *Modulation*: AM and SAM on long and medium wave; also USB, LSB, CW, RTTY, PSK31 and NFM on shortwave; everything except PSK31 from 108 MHz. Below 108 MHz the tuner can only do FM.
- In USB, LSB, CW, RTTY and PSK31 the automatic step is 100 Hz. The bandwidths adapt to the modulation.
- This requires the latest headless firmware; with older firmware the choice is greyed out.

## Crystal and D15
*Tuner → Crystal and D15* shows which crystal the firmware selected at start-up and whether anything is connected to D15. Without a resistor that choice is chance, and there is sometimes no reception after switching on. Look here while reception is good, then fix that value: with `TUNER_CRYSTAL` in the firmware's `src/config.h`, or with the resistor shown there. The [main README](../README.md#the-crystal-and-d15) explains this in full.

## MPX analyser
The *MPX graph* button shows the spectrum of the MPX signal, which you open with BW + BAND on a tuner with a display. The firmware measures; the program draws.
- 0 to 73 kHz, with lines at 19 kHz (pilot), 38 kHz (stereo) and 57 kHz (RDS). 0 dB is 75 kHz deviation; the bottom follows the noise.
- Above it: the deviation of the pilot and RDS, and the MPX power over the last 60 seconds (ITU-R BS.412).
- Click in the graph to hold the peaks. With `--mpx` the graph is on from the start.
- Only on FM, and with headless firmware that supports the `p1` command.

## Building
Required: Qt 6.5 or newer **with the Qt Serial Port module** (MaintenanceTool → Additional Libraries), CMake and Ninja.

    scripts/build-macos-release.sh          → dist/macos/TEF6686Display.app
    scripts\build-windows-release.cmd       → dist\windows\TEF6686Display.exe

The options are at the top of the scripts. Both also run the tests (`tests/tuner_test.cpp`).

Homebrew's Qt only works on recent macOS versions. For older Macs or Intel: add Qt Serial Port to the Qt in `~/Qt`; the script then uses it automatically. For both processors: `ARCHS="x86_64;arm64"`.

`resources/display-assets.json` contains the firmware's fonts, icons and colours (GPL-3.0).

The logo is in `resources/icon`: the SVGs are the source (`icon-small.svg` for the smallest sizes), `icon.icns` is for macOS and `icon.ico` for Windows.

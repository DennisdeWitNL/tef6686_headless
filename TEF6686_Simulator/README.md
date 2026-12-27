# TEF6686 Simulator

Runs the **real firmware** from `../Arduino/TEF6686_ESP32` (the headless version) on your Mac, without an ESP32 and without a TEF. QEMU emulates the ESP32. Only the tuner is fake: `lib/Wire` replaces the I²C bus with a simulated TEF6686 with made-up stations.

    XDR-GTK ──┐
              ├─ server.mjs ─ "USB port" ─ firmware in QEMU ─ simulated TEF6686
    web page ─┘

## Usage

    python3 setup.py     # once, and again after changing the firmware or the stations
    node server.mjs      # stop with Ctrl+C

- **Virtual display:** http://localhost:8686 (the page is in Dutch)
- **XDR-GTK:** choose to connect over the network (TCP/IP), host `localhost`, port `7373`, password `password`

Both can be connected at the same time. Everything listens on this computer only. Required: a Mac with an Apple chip, Python 3.12+, Node 20.11+ and, via Homebrew, `sdl2`, `pixman`, `glib` and `gettext`. The rest goes into `.tools` in this folder.

`setup.py` also recreates the ESP32's memory (`flash.bin`); saved settings then return to their defaults.

## Real tuner
The web page also works with a real tuner running the `headless` firmware: open it in Chrome or Edge and choose *Echte tuner via USB* (real tuner over USB). You can also open `public/index.html` (with `display-assets.js` next to it) on its own for this, without the server. Only one program at a time can use the USB port, so close XDR-GTK first.

## Changing the stations
See `lib/Wire/stations.h`, then run `python3 setup.py`.

## What is not real
- There is no sound. Volume, filters and the like are accepted but have no audible effect.
- Signal strength, noise and RDS errors are made up. Good for testing the controls and the software, not for judging reception.
- The ESP32's Wi-Fi is not simulated. The screen and buttons work through the Qt app (`../TEF6686_Qt`). The display in the browser redraws the main screen from the data on the USB port, with the firmware's fonts, icons and colours (`tools/make_assets.py`). It does not include menus and other screens.

## Testing

    node test.mjs           # the protocol
    node test-scherm.mjs    # the screen, the menus and the buttons; can run at the same time

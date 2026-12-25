# TEF6686 Simulator

Draait de **echte firmware** uit `../Arduino/TEF6686_ESP32` (de headless-variant) op je Mac, zonder ESP32 en zonder TEF. De ESP32 wordt nagebootst door QEMU. Alleen de tuner is nep: `lib/Wire` vervangt de I²C-bus door een nagebootste TEF6686 met verzonnen zenders.

    XDR-GTK ──┐
              ├─ server.mjs ─ "USB-poort" ─ firmware in QEMU ─ nagebootste TEF6686
    webpagina ┘

## Gebruik

    python3 setup.py     # eenmalig, en opnieuw na een wijziging in de firmware of de zenders
    node server.mjs      # stoppen met Ctrl+C

- **Virtueel display:** http://localhost:8686
- **XDR-GTK:** kies verbinden via netwerk (TCP/IP), host `localhost`, poort `7373`, wachtwoord `password`

Beide kunnen tegelijk verbonden zijn. Alles luistert alleen op deze computer. Nodig: een Mac met Apple-chip, Python 3.12+, Node 20.11+ en via Homebrew `sdl2`, `pixman`, `glib` en `gettext`. De rest komt in `.tools` in deze map.

`setup.py` maakt ook het geheugen van de ESP32 (`flash.bin`) opnieuw aan; bewaarde instellingen gaan dan terug naar de standaard.

## Echte tuner
De webpagina werkt ook met een echte tuner met de `headless`-firmware: open hem in Chrome of Edge en kies *Echte tuner via USB*. `public/index.html` (met `display-assets.js` ernaast) kan daarvoor ook los geopend worden, zonder de server. Eén programma tegelijk kan de USB-poort gebruiken, dus sluit XDR-GTK dan eerst.

## Zenders aanpassen
Zie `lib/Wire/stations.h`, daarna `python3 setup.py`.

## Wat niet echt is
- Er is geen geluid. Volume, filters en dergelijke worden aangenomen, maar hebben geen hoorbaar effect.
- Signaalsterkte, ruis en RDS-fouten zijn bedacht. Goed om de bediening en de software te testen, niet om ontvangst te beoordelen.
- Wifi van de ESP32 wordt niet nagebootst. Het scherm en de knoppen werken via de Qt-app (`../TEF6686_Qt`). Het display in de browser tekent het hoofdscherm na uit de gegevens op de USB-poort, met de lettertypes, pictogrammen en kleuren uit de firmware (`tools/make_assets.py`). Menu's en andere schermen zitten er daar niet in.

## Testen

    node test.mjs           # het protocol
    node test-scherm.mjs    # het scherm, de menu's en de knoppen; kan tegelijk

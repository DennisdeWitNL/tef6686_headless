# TEF6686 Display

Virtueel display en bediening voor een TEF6686-tuner met de headless-firmware (`../Arduino/TEF6686_ESP32`), voor macOS en Windows. Eén venster per tuner; start het programma zo vaak als je tuners hebt.

## Taal
Het programma is Engels, tenzij je bij *View → Language / Taal* voor *Nederlands* kiest. Dat werkt meteen (de verbinding wordt even opnieuw gemaakt) en blijft bewaard; andere open vensters volgen als je ze opnieuw start. Hieronder staan de Nederlandse namen. De taal van het scherm van de tuner zelf stel je in het menu van de tuner in.

De teksten in de broncode zijn Nederlands, met de Engelse in `resources/en.json`. Een test controleert of er geen ontbreekt.

## Meerdere tuners
- **Windows:** start `TEF6686Display.exe` gewoon nog een keer. **macOS:** *Tuner → Nieuw venster* (Cmd+N), of rechtsklik op het pictogram in het Dock. (Dubbelklikken haalt op de Mac het open venster naar voren.)
- Elk venster is een los programma. Een poort die al in een ander venster open is, staat zo in de lijst.
- *Tuner → Naam geven* zet een eigen naam in de titelbalk. Naam en volume worden per USB-poort onthouden.
- *Beeld → Alleen display* (Cmd/Ctrl+D) en *Altijd bovenop* zijn handig om er een paar naast elkaar te zetten.
- Vaste opstelling, bijvoorbeeld in een snelkoppeling:

      TEF6686Display.exe --port COM5 --name "Dak"
      open -n TEF6686Display.app --args --port cu.usbserial-110 --name "Dak"

## Verbinden
- **USB:** kies de poort en klik op *Verbinden*. Eén programma tegelijk kan een poort gebruiken, dus sluit XDR-GTK en de Serial Monitor.
- Komt er via USB geen antwoord, dan start het programma de tuner na 7 seconden zelf opnieuw, hooguit drie keer. Dat helpt als hij vastzit na het aanzetten van de computer. Het bordje moet daarvoor reset en BOOT via USB kunnen bedienen, zoals bij het flashen zonder knoppen.
- **Netwerk:** kies *Netwerk (wifi of simulator)*. Voor de simulator: `localhost`, poort `7373`, wachtwoord `password`. Met `--connect adres:poort --password wachtwoord` gaat het meteen; het wachtwoord wordt niet bewaard.

Met gewone firmware werkt het ook, maar dan blijven onder meer de Δ-meter, CN, iMS en EQ leeg.

## Het scherm van de tuner
Met de nieuwste headless-firmware toont het venster het echte scherm van de tuner: precies wat er op een ingebouwd scherm zou staan, met alle menu's, RDS-schermen, het bandspectrum, de DX-scan, het logboek, thema's en spellen.

| Tuner | Muis | Toetsenbord |
|---|---|---|
| Aanraken | klikken op het beeld | |
| Draaiknop | sleep aan de rand van de knop, klik links of rechts op de rand, of scrollwiel | pijltjes |
| Op de draaiknop drukken | midden van de knop | Enter of spatie |
| BAND, MODE, BW | de knoppen, ingedrukt houden voor lang | B, M, W |
| Twee tegelijk, zoals BW + BAND | *MPX*, *SPECTRUM* of *SLOT*; of rechtsklik (of Shift-klik) op de ene knop en klik (links of rechts) op de andere | beide toetsen samen, zoals W + B |

- Het lampje op een toets brandt zolang hij ingedrukt is. De drie combinaties werken vanaf het hoofdscherm.
- Lang op MODE opent het menu, lang op BAND de uitgebreide RDS. Klik eerst op het beeld als het toetsenbord niets doet.
- Zolang er een menu openstaat, doen de overige knoppen van het programma niets.
- Uitzetten schakelt alleen het beeld uit; een toets of het scrollwiel maakt de tuner wakker. Helderheid boven 50 % maakt geen verschil.
- *Beeld → Scherm van de tuner* zet dit uit; dan komt het eigen display van het programma terug. Dat gebeurt ook met oudere firmware.
- Via USB schakelt het programma over op 921600 baud. Lukt dat niet, dan blijft het 115200 en ververst het beeld traag.

## Frequentie en modulatie
- Kies MHz of kHz naast het frequentievak. FM gaat van 46 tot 327,1 MHz (boven 210,3 MHz met gaten), AM van 5 tot 32766 kHz.
- De knop *74–87,5* gaat naar de band onder FM (3,5 meter), op de laatste frequentie daar; *Scan* heeft er ook een bereik voor. De draaiknop en *Zoek* blijven binnen de grenzen in het menu van de tuner: zet bij de FM-instellingen de ondergrens (Low Edge) op 74 MHz om er ook mee onder 87,5 te komen.
- *Modulatie*: op lange en middengolf AM en SAM; op korte golf ook USB, LSB, CW, RTTY, PSK31 en NFM; vanaf 108 MHz alles behalve PSK31. Onder 108 MHz kan de tuner alleen FM.
- In USB, LSB, CW, RTTY en PSK31 is de automatische stap 100 Hz. De bandbreedtes passen zich aan de modulatie aan.
- Dit vraagt de nieuwste headless-firmware; met oudere firmware is de keuze grijs.

## Kristal en D15
*Tuner → Kristal en D15* toont welk kristal de firmware bij de start koos en of er iets op D15 zit. Zonder weerstand is die keuze toeval: dan is er na het inschakelen soms geen ontvangst. Kijk hier als de ontvangst goed is, en leg die waarde daarna vast: met `TUNER_CRYSTAL` in `src/config.h` van de firmware, of met de weerstand die erbij staat.

## MPX-analyser
De knop *MPX-grafiek* toont het spectrum van het MPX-signaal, dat je op een tuner met scherm met BW + BAND opent. De firmware meet; het programma tekent.
- 0 tot 73 kHz, met lijnen bij 19 kHz (piloot), 38 kHz (stereo) en 57 kHz (RDS). 0 dB is 75 kHz zwaai; de onderkant volgt de ruis.
- Erboven: de zwaai van piloot en RDS, en het MPX-vermogen over de laatste 60 seconden (ITU-R BS.412).
- Klik in de grafiek om de pieken vast te houden. Met `--mpx` staat de grafiek meteen aan.
- Alleen op FM, en met een headless-firmware die het commando `p1` kent.

## Bouwen
Nodig: Qt 6.5 of nieuwer **met de module Qt Serial Port** (MaintenanceTool → Additional Libraries), CMake en Ninja.

    scripts/build-macos-release.sh          → dist/macos/TEF6686Display.app
    scripts\build-windows-release.cmd       → dist\windows\TEF6686Display.exe

De opties staan bovenin de scripts. Beide draaien ook de tests (`tests/tuner_test.cpp`).

De Qt van Homebrew werkt alleen op recente macOS-versies. Voor oudere Macs of Intel: voeg Qt Serial Port toe aan de Qt in `~/Qt`; het script gebruikt die dan vanzelf. Voor beide processoren: `ARCHS="x86_64;arm64"`.

`resources/display-assets.json` bevat de lettertypes, pictogrammen en kleuren van de firmware (GPL-3.0).

Het logo staat in `resources/icon`: de SVG's zijn de bron (`icon-small.svg` voor de kleinste maten), `icon.icns` is voor macOS en `icon.ico` voor Windows.

# SmartFleet Gateway

Mehr zu SmartFleet: <https://smartfleetmanager.de> · Handbuch:
<https://smartfleetmanager.de/docs/>

Das SmartFleet Gateway ist ein Hutschienengerät mit 2 TE für den
Schaltschrank. Es verbindet einen Loxone Miniserver vor Ort mit dem
SmartFleet-Server des Loxone-Partners: Einrichtung über ein eigenes WLAN,
danach Kopplung und Datenaustausch über LAN oder WLAN.

Firmware und Hardware sind offen: der Quelltext der Firmware steht unter der
MIT-Lizenz, die Trägerplatine unter der CERN-OHL-P v2.

*English: DIN-rail gateway (2 modules) that connects a Loxone Miniserver to a
SmartFleet server. Open source and open hardware: this repository holds the
firmware image and its source code (ESP-IDF, MIT licence) and the carrier
board (Fritzing project, schematic, Gerber files, bill of materials and build
guide, CERN-OHL-P v2). Documentation and source comments are in German.*

![Trägerplatine, bestückt](hardware/bilder/platine_3d_schraeg.png)

![Im Gehäuse](hardware/bilder/gehaeuse_3d_schraeg.png)

## Inhalt

| Ordner | Was |
|---|---|
| `firmware/bin/` | Firmware-Image für den XIAO ESP32S3 Plus auf der Trägerplatine |
| `firmware/src/` | Quelltext der Firmware (ESP-IDF) |
| `hardware/` | Trägerplatine V1.1: Bauanleitung mit Stückliste, Fritzing-Projekt, Schaltplan, Gerber-Dateien, Bohrschablone |

## Hardware

- **ESP:** Seeed Studio XIAO ESP32S3 Plus (16 MB Flash, 8 MB PSRAM, U.FL)
- **LAN:** WIZnet WIZ850io (W5500 mit RJ45)
- **Versorgung:** 24 V DC (12–28 V) über WAGO-243-Buchsenklemmen wie bei
  Loxone, Verpolschutz, Sicherung, Überspannungsschutz
- **Netz:** LAN als Standard; WLAN (2,4 GHz) mit der dem XIAO beiliegenden Antenne
  oder einer Antenne außen über die vorgesehene RP-SMA-Bohrung
- **Gehäuse:** Camdenboss CNMB/2, 2 TE, nach DIN 43880
- Nur Durchsteckbauteile und fertige Module, kein SMD-Löten

24 V kommen unten links an, das Netzwerkkabel oben links; oben rechts ist
Platz für eine Antenne außen.

| Datei | Inhalt |
|---|---|
| [`hardware/BAUANLEITUNG.md`](hardware/BAUANLEITUNG.md) | Aufbau Schritt für Schritt, Prüfung, Gehäusebearbeitung, Stückliste |
| `hardware/stueckliste.csv` | Stückliste mit Reichelt-Links (Semikolon, UTF-8) |
| `hardware/schaltplan.pdf` | Schaltplan |
| `hardware/traegerplatine.fzz` | Fritzing-Projekt (Platine, Schaltplan, Steckbrett) |
| `hardware/traegerplatine_gerber.zip` | Fertigungsdaten für den Leiterplattenhersteller (2 Lagen, 1,6 mm) |
| `hardware/gerber/` | dieselben Gerber-Dateien einzeln |
| `hardware/bilder/` | Ansichten der Platine und des Gehäuses |
| `hardware/bohrschablone.pdf` | Schablone für Gehäuse und Klemmenabdeckung, 1:1 drucken |
| `hardware/steckbrettplan.png` | Aufbau als Prototyp auf dem Steckbrett |

**Stand:** V1.1. Die Anprobe mit den echten Teilen, der Aufbau auf dem
Steckbrett und die Designprüfung (DRC) in Fritzing sind bestanden. Eine
gefertigte Platine ist noch nicht aufgebaut. Vor dem Schneiden am Gehäuse die
Hinweise in der Bauanleitung beachten.

## Firmware

`firmware/bin/smartfleet-gateway-2.0.1-xiao-esp32s3_full.bin` ist ein vollständiges Image (Bootloader, Partitionstabelle,
Anwendung) für den XIAO ESP32S3 Plus auf der Trägerplatine, Version 2.0.1.
Es wird ab Adresse `0x0` geschrieben.

**Im Browser** (Chrome oder Edge): <https://espressif.github.io/esptool-js/>
öffnen, *Connect* wählen, den XIAO auswählen, Adresse `0x0` und die Datei
angeben, *Program*.

**Mit esptool:**

```sh
esptool.py --chip esp32s3 write_flash 0x0 firmware/bin/smartfleet-gateway-2.0.1-xiao-esp32s3_full.bin
```

Erkennt der Rechner den XIAO nicht: BOOT-Taster halten, USB-C einstecken,
loslassen. Über USB allein hat das WIZ850io keinen Strom — LAN geht erst mit
24 V an der Klemme.

Nach dem Aufspielen erscheint das Einrichtungs-WLAN `SmartFleet-XXXX`; weiter
im Handbuch. Weitere Versionen holt das Gerät selbst aus den Releases dieses
Repositorys. Das Update-Image `smartfleet-gateway-X.Y.Z-xiao-esp32s3.bin` eines Release
lässt sich auf der Gateway-Seite auch von Hand hochladen.

**Stand:** Die Firmware läuft auf einem ESP32-S3-Testboard. Auf der
Trägerplatine ist sie noch nicht geprüft.

### Selbst bauen

`firmware/src/` ist ein ESP-IDF-Projekt (gebaut mit ESP-IDF 5.5.5). Die
Komponenten libsodium, mdns und expat holt der Component Manager beim ersten
Bauen (`dependencies.lock`).

```sh
cd firmware/src
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.esp32s3;sdkconfig.board.traegerplatine" set-target esp32s3
idf.py build merge-bin
```

Das Gesamtimage liegt danach unter `build/merged-binary.bin` und wird wie oben
ab `0x0` geschrieben. Ein selbst gebautes Image läuft wie das fertige und holt
Updates ebenso aus den Releases; die Quelle stellt `FM_UPDATE_REPO_URL` in
`idf.py menuconfig` ein.

## Pinbelegung XIAO ↔ WIZ850io

| Signal | XIAO | GPIO |
|---|---|---|
| CS | D10 | 9 |
| SCK | D9 | 8 |
| MOSI | D8 | 7 |
| MISO | D1 | 2 |
| RST | D0 | 1 |
| INT | D3 | 4 |
| Taster | BOOT | 0 |
| LED | — | 21 |

## Lizenz

- **Firmware** (Quelltext und Image): MIT, siehe [`firmware/LICENSE`](firmware/LICENSE).
- **Hardware** (Fritzing-Projekt, Schaltplan, Gerber-Dateien, Bohrschablone,
  Bauanleitung, Bilder): CERN Open Hardware Licence Version 2 – Permissive
  (CERN-OHL-P v2), siehe [`hardware/LICENSE`](hardware/LICENSE).
- **Fremde Bestandteile** behalten ihre eigene Lizenz: TweetNaCl-js
  (`components/fm_web/www/nacl-fast.min.js`, Public Domain), zxcvbn-ts
  (`components/fm_web/extern/vault-zxcvbn.js`, MIT), Wortliste aus
  dys2p/wordlists-de (`components/fm_web/extern/vault-wortliste.js`,
  Unlicense/CC0/BSD-3), dazu ESP-IDF (Apache 2.0) und die Komponenten
  libsodium (ISC), mdns (Apache 2.0) und expat (MIT).

---

© 2026 ElbAutomation

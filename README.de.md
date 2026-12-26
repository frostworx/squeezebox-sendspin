# Sendspin auf der Logitech Squeezebox Radio / UE Smart Radio

[English](README.md) · **Deutsch**

Aus einer alten Squeezebox Radio wird ein [Sendspin](https://github.com/Sendspin)-Player, der in
[Music Assistant](https://www.music-assistant.io/) **synchron** mit anderen Sendspin-Lautsprechern
spielt. Das Linux auf dem Gerät bleibt, nur die Logitech-Oberfläche wird durch ein eigenes, kleines
C++-Programm ersetzt, mit Anzeige, Tasten, Drehrädern und Menü.

![Wiedergabe](docs/screen-wiedergabe.png) ![Menü](docs/screen-menue-v5.png)

> Hobbyprojekt ohne Gewähr, nicht mit Logitech oder dem Sendspin-Projekt verbunden.
> Getestet mit **zwei** Geräten (**Squeezebox-Firmware 7.7.3 r16676**, Linux 2.6.26). Benutzung auf eigenes Risiko.

## Inhalt
* [Funktionen](#funktionen)
* [Voraussetzungen](#voraussetzungen)
* [Schnellstart mit fertigem Release](#schnellstart-mit-fertigem-release)
* [1. Radio vorbereiten](#1-radio-vorbereiten)
* [2. Programm bauen](#2-programm-bauen)
* [3. Installieren](#3-installieren)
* [Bedienung](#bedienung)
* [Music Assistant](#music-assistant)
* [Home Assistant: Presets](#home-assistant-presets)
* [Home Assistant: Tasten-Events](#home-assistant-tasten-events)
* [Entfernen und Notfälle](#entfernen-und-notfälle)
* [Fehlersuche](#fehlersuche)
* [Technik](#technik)

## Funktionen
* Wiedergabe in PCM oder FLAC, 44,1 und 48 kHz, synchron in Gruppen, über LAN oder WLAN
* Lautstärke, Stummschaltung und Ausgabeverzögerung aus Music Assistant steuerbar
* Display: Cover, Titel, Interpret, Album, Fortschritt, Uhr, Akkustand, Netz-Symbol, Stumm-Hinweis,
  Symbole für Zufall und Wiederholen
* Zufall und Wiederholen am Gerät umschaltbar (großes Rad drücken)
* Helligkeit automatisch nach Lichtsensor oder fest (der Sensor meldet dunkel mit hohen,
  logarithmischen Werten; die Kennlinie ist darauf abgestimmt, bei Dunkelheit bleibt das Display dunkel)
* Menü: Netzwerkstatus, WLAN suchen und Passwort eingeben, Helligkeit, Neustart, Originaloberfläche
* Mit Home Assistant: eigene Presets 1–6 je Radio, Plus-Taste fügt das Radio einer Gruppe hinzu
* Konfigurierbare Webhooks für alle 19 physischen Tasten als Automation-Trigger
* Startet nach dem Einschalten selbst; stürzt das Programm wiederholt ab, kommt die Originaloberfläche

## Voraussetzungen
* Logitech **Squeezebox Radio** oder **UE Smart Radio** (Modell X-R0001) mit **Squeezebox-Firmware 7.7.3**
  (andere 7.x-Stände sind ungetestet; die UE-Firmware 8.x geht nicht)
* Linux-Rechner mit `git`, `python3`, `python3-venv`, `ssh`, `md5sum`
  (Debian/Ubuntu: `sudo apt install git python3-venv openssh-client`)
* Etwa 1 GB Platz und Internetzugang zum Bauen
* Music Assistant mit aktiviertem Sendspin-Anbieter
* Optional Home Assistant für die Presets

## Schnellstart mit fertigem Release
Ohne selbst zu bauen. Radio wie unter [1.](#1-radio-vorbereiten) vorbereiten, dann auf einem Linux-Rechner:

    curl -fsSLO https://github.com/olafkenfenheuer/squeezebox-sendspin/releases/latest/download/get.sh
    sh get.sh -m IP-VON-MUSIC-ASSISTANT IP-DES-RADIOS

`get.sh` lädt das neueste Release, prüft die Prüfsumme und ruft `install.sh` auf; alle
[Optionen](#3-installieren) gelten auch hier.

## 1. Radio vorbereiten
1. **Squeezebox-Firmware:** Ein *UE Smart Radio* muss zuerst zurück auf die Squeezebox-Firmware,
   siehe [Anleitung von Lyrion](https://lyrion.org/getting-started/migrate-from-uesr/).
2. **Netzwerk:** WLAN in der Originaloberfläche einrichten (oder Netzwerkkabel einstecken).
3. **SSH einschalten:** *Einstellungen → Erweitert → Remote Login*. Dort steht auch die IP-Adresse.
4. Das Standardpasswort ist `1234`. Ändern lässt es sich mit `passwd` auf dem Radio.

## 2. Programm bauen
Nur nötig, wenn man nicht das fertige Release nimmt.

    git clone https://github.com/olafkenfenheuer/squeezebox-sendspin
    cd squeezebox-sendspin
    ./setup.sh

`setup.sh` lädt sendspin-cpp und stb in festen Versionen, installiert [Zig](https://ziglang.org/) als
Cross-Compiler in eine lokale Python-Umgebung (`.venv`) und baut `build/sendspin-radio` (statisch,
ARMv5, etwa 1,5 MB). Am System wird nichts installiert.

## 3. Installieren
    ./install.sh -m IP-VON-MUSIC-ASSISTANT IP-DES-RADIOS

| Option | Bedeutung | Standard |
|---|---|---|
| `-m` | IP von Music Assistant (Pflicht) | |
| `-n` | Name des Players in Music Assistant | `Radio` |
| `-l` | Sprache im Display: `de`, `en`, `fr`, `es`, `nl` (auch im Menü umstellbar) | `en` |
| `-t` | Überschrift oben links im Display | `Sendspin` |
| `-H`, `-w` | IP von Home Assistant und Webhook-ID (Presets, Tasten-Events und Display-Steuerung; Webhook-ID frei wählen) | |
| `-u` | alles wieder entfernen | |

Beispiel für ein zweites Gerät:

    ./install.sh -m 192.168.1.10 -n Küchenradio 192.168.1.51

Das Skript fragt das Passwort einmal ab, prüft, dass es wirklich eine Squeezebox Radio ist, kopiert
die Dateien mit Prüfsummenkontrolle und startet das Radio neu. Es legt vor allem neue Dateien an
und ersetzt ein Werksskript:

| Datei auf dem Radio | Zweck |
|---|---|
| `/usr/bin/sendspin-radio` | das Programm |
| `/etc/init.d/rcS.local` | Autostart anstelle der Originaloberfläche |
| `/etc/init.d/sendspin-radio.sh` | Startskript (Netzwerk, Mischer, Neustart bei Absturz) |
| `/etc/sendspin-url`, `-name`, `-titel` | Einstellungen |
| `/etc/sendspin-ha` | Home Assistant (nur mit `-H`/`-w`) |
| `/etc/sendspin-buttons` | optionaler Tastenfilter, eine Zeile `name=0\|1` pro Taste; wird von der HA-Integration geschrieben |
| `/etc/sendspin-log` | optionales Diagnose-Logging, eine Zeile `keys=0\|1`, `ha=0\|1` und/oder `light=0\|1`; standardmäßig aus |
| `/etc/sendspin-mixer.sh` | Audio-Mischer wie in der Originaloberfläche |
| `/etc/network/wpa_action` | ersetzt das Werksskript; behebt einen Boot-Wettlauf WLAN/DHCP (siehe Fehlersuche) |
| `/etc/network/interfaces` | aktiviert Kabel und WLAN gleichzeitig (die Werkseinrichtung startet automatisch nur die gewählte Verbindung) |

Ein erneuter Aufruf aktualisiert die Installation.

## Bedienung
| Element | Funktion |
|---|---|
| Lautstärkerad | lauter / leiser, drücken = stumm |
| Play, Pause | Wiedergabe starten, anhalten |
| Spulen | voriger / nächster Titel |
| Power | stumm und Display aus, erneut drücken zum Aufwecken |
| Haus | Menü öffnen / schließen |
| Großes Rad | drehen: Preset wählen, drücken = starten; drücken ohne Drehen: Zufall / Wiederholen; im Menü: wählen und bestätigen |
| Pfeil links | zurück; bei der Passworteingabe Zeichen löschen |
| Preset 1–6 | über Home Assistant |
| Plus | Radio in die gewählte Gruppe aufnehmen / herausnehmen (Auswahl auf der Geräteseite in Home Assistant) |
| Glocke | Meldung an Home Assistant |

**Display-Schalter in Home Assistant:** Je Radio gibt es ein Licht „<Radio> Display“ (ein, aus, Helligkeit) und eine Auswahl „Display aus“ (nie, 1, 5, 15, 60 Minuten; wie im Menü).
`tools/ha_display.py` richtet beides auf der Geräteseite ein, die Automation aus `tools/ha_radio.py` nimmt die Statusmeldungen
an. Das Radio hört dafür auf Port 8929 (nur mit `-H`/`-w`, Befehle brauchen die Webhook-ID). Eine Taste am
Radio weckt das Display auch dann, wenn HA es ausgeschaltet hat.

**Sprachen:** Deutsch, Englisch, Französisch, Spanisch, Niederländisch.

**Menü:** Netzwerk (WLAN-Name, IP-Adressen, Verbindung) · WLAN wählen · Helligkeit · Display aus (nie, 1, 5, 15, 60 Minuten ohne Wiedergabe; jede Taste weckt) · Uhr-Design · Uhr-Farbe · Sprache · Info ·
Neustart · Originaloberfläche (bis zum nächsten Neustart).

**Uhr-Design und Uhr-Farbe:** Im Menü und in Home Assistant sind vier Ansichten für die Uhr im
Ruhezustand wählbar: **Klassisch** (bisherige große Uhr), **Kompakt** (Uhr mit Datum und dezentem Titel),
**Fokus** (sehr große Uhr, Titel und Datum dezent) und **Fat** (bildschirmfüllende Uhr ohne weitere
Elemente). **Standard** behält die bisherige weiße Uhr mit türkisen Akzenten. Im Radio-Menü lassen sich
Rot-, Grün- und Blau-Anteil jeweils in 32 Schritten von 0 bis 255 einstellen; Home Assistant bietet dafür
ein separates RGB-Licht mit Farbwähler. Die gewählte Farbe gilt für Uhr und Akzente und wird zusammen mit
dem Modus in `/etc/.sendspin.farbe` gespeichert, das Design in `/etc/.sendspin.uhr`. Beide Einstellungen
überleben einen Neustart; während der Wiedergabe bleibt die bisherige Anzeige unverändert. Per HTTP geht
das auch direkt: `GET http://<radio>:8929/display?key=<webhook-id>&theme=0|1|2|3`, `...&rgb=255,120,0`
oder `...&color_default=1`.

**Symbole oben rechts:** Netzwerkstecker = Kabel, Balken = WLAN-Signal; Akku mit Ladestand
(farbig = lädt, rot = fast leer). Ohne Akku wird nichts angezeigt.

**Wiedergabebildschirm:** Ein rotes Feld „stumm“ bleibt stehen, solange stumm geschaltet ist. Unten
rechts erscheinen die Symbole für Zufall und Wiederholen (mit kleiner 1 bei „Titel wiederholen“).

**Zufall / Wiederholen:** großes Rad drücken, drehen zum Wählen, drücken zum Umschalten (aus → alle →
Titel). Pfeil links schließt, sonst verschwindet die Auswahl nach 8 Sekunden.

**Kabel und WLAN:** Beim Ziehen des Kabels wechselt der Player nach wenigen Sekunden auf WLAN. Wird es
im Betrieb wieder eingesteckt, bleibt er ohne Unterbrechung auf WLAN, bis die Verbindung neu aufgebaut
wird (z. B. beim nächsten Einschalten).

## Music Assistant
Das Radio erscheint unter seinem Namen als Sendspin-Player und kann in Sync-Gruppen aufgenommen
werden. Die Verbindung ist verschlüsselt, aber ohne Kopplung (*unpaired access*). Hört man im Raum
einen Versatz, lässt er sich in den Player-Einstellungen über die statische Verzögerung ausgleichen:
höherer Wert = Player spielt früher.

## Home Assistant: Presets
> **Einfachere Alternative:** [ha-squeezebox-sendspin](https://github.com/olafkenfenheuer/ha-squeezebox-sendspin) ist eine HACS-Integration, die den Player per SSH installiert und Presets, Gruppen-Taste und Display-Steuerung per Einrichtungsdialog statt der Skripte unten anlegt.

Jedes Radio hat **eigene** Presets 1-6. Eine Preset-Taste meldet Radionamen und Taste an einen Webhook
(nur im Heimnetz gültig), und die Automation *Squeezebox Radio Tasten* spielt das gewählte Programm auf
genau diesem Radio. Belegt werden die Presets über Auswahlfelder auf der Geräteseite des Radios.

1. Auf dem Linux-Rechner die Sender und Playlisten holen und auf Home Assistant kopieren:
   `MA_HOST=... MA_TOKEN=... python3 tools/ma_library.py`, `lib.json` nach `/tmp/lib.json`.
2. Auf Home Assistant (z. B. im SSH-Add-on, Python-Paket `websockets`), **je Radio einmal**:
   `WEBHOOK_ID=dieselbe-id-wie-bei--w RADIO="Radio Küche" python3 tools/ha_radio.py`
   Mit `COPY_FROM="anderes Radio"` werden dessen Presets als Startwerte übernommen.

Auf der Geräteseite gibt es außerdem **„Gruppe (Plus-Taste)“**: Die Plus-Taste nimmt das Radio in diese
Sync-Gruppe auf oder wieder heraus.

Zur Auswahl stehen alle Radiosender und die favorisierten Playlisten. `RADIO` muss genau dem Namen
entsprechen, der bei `install.sh -n` angegeben wurde; wird ein Radio umbenannt, `/etc/sendspin-name`
anpassen und die Entitäten in Home Assistant entsprechend umbenennen.

## Home Assistant: Tasten-Events

Mit konfigurierter `/etc/sendspin-ha` kann die Firmware jede physische Taste an Home Assistant melden. Die
zugehörige [ha-squeezebox-sendspin](https://github.com/olafkenfenheuer/ha-squeezebox-sendspin)-Integration
bietet unter **Tastendrücke an Home Assistant senden** eine Checkbox pro Taste, schreibt
`/etc/sendspin-buttons` und startet den Client neu. Die Datei enthält eine Zeile `name=0|1` pro Taste und
wird beim Clientstart gelesen.

Die 19 konfigurierbaren Tasten sind `home`, `back`, `play`, `playpause` (die separate Pause-Taste), `next`,
`previous`, `mute`, `power`, `wheel_press`, `volume_up`, `volume_down`, `preset_1` bis `preset_6`, `plus` und
`glocke`. Der technische `status`-Bericht wird immer gesendet. Ohne Datei oder Eintrag bleiben Presets, Plus
und Glocke aus Kompatibilitätsgründen aktiv; die übrigen Tasten sind standardmäßig aus. Ein explizites
`name=0` deaktiviert die Taste immer. Bei Preset, Plus oder Glocke stoppt die Deaktivierung auch die
bisherige HA-Funktion, weil kein Webhook mehr gesendet wird.

Die HA-Integration wandelt jede aktivierte Taste in ein `squeezebox_sendspin_button`-Event mit `name`,
`entry_id`, `button`, `device_id` und `mac` um. Die Firmware selbst sendet nur die JSON-Webhook-Felder
`radio` und `button`; das Eventformat für Automationen legt sie nicht fest.

### Diagnose-Logging (optional)

Die Diagnose-Ausgaben sind **standardmäßig aus**, damit das Radioprotokoll klein bleibt. Zum Einschalten
auf dem Radio die Datei `/etc/sendspin-log` mit einer Einstellung pro Zeile anlegen:

    keys=1    # jede rohe Taste loggen (KEY dev=... type=... code=... value=...)
    ha=1      # Versand und HTTP-Ergebnis der Home-Assistant-Webhooks loggen
    light=1   # Lichtsensorwert und Zielhelligkeit der automatischen Displayhelligkeit loggen

Alle Einstellungen sind optional und standardmäßig `0` (aus). Die Datei wird einmal beim Clientstart
gelesen; nach einer Änderung den Client neu starten (`killall sendspin-radio`). Ohne die Datei werden
keine `KEY`-, `HA`- oder `LIGHT`-Diagnosezeilen geschrieben; die bisherigen Sendspin-Bibliothekslogs und
Display-Fehlermeldungen bleiben unverändert.

Beispiel zum Einschalten aller Ausgaben bei der Fehlersuche:

    printf 'keys=1\nha=1\nlight=1\n' > /etc/sendspin-log
    killall sendspin-radio
    tail -f /var/log/sendspin.log

Tasten-Events, Dokumentation und Tests wurden mit **Mistral Vibe** vorbereitet und an einem Squeezebox
Radio mit Home Assistant geprüft.

## Entfernen und Notfälle
* **Sauber entfernen:** `./install.sh -u IP-DES-RADIOS`
* **Nur Autostart abschalten:** auf dem Radio `touch /etc/sendspin-aus`, dann `reboot`
* **Einmal die Originaloberfläche:** Menü → Originaloberfläche
* **Gar nichts geht mehr:** beim Einschalten **ADD (Plus)** gedrückt halten. Der Werksreset löscht
  alle Änderungen, auch die SSH- und WLAN-Einstellung.

## Fehlersuche
* Protokoll auf dem Radio: `cat /var/log/sendspin.log` (nach Neustart leer)
* **SSH verweigert die Verbindung:** Der Server ist alt. Manuell so verbinden:

      ssh -o HostKeyAlgorithms=+ssh-rsa -o KexAlgorithms=+diffie-hellman-group14-sha1 \
          -o Ciphers=+aes128-cbc -o MACs=+hmac-sha1 root@IP-DES-RADIOS

* **`REMOTE HOST IDENTIFICATION HAS CHANGED`:** Unter der IP lief früher ein anderes Gerät:
  `ssh-keygen -R IP`
* **Player erscheint nicht:** IP von Music Assistant prüfen (`/etc/sendspin-url`), Port 8927
* **Aussetzer:** möglichst Netzwerkkabel verwenden
* **Keine IP auf WLAN nach Ziehen des Kabels, oder nach Neustart bei reinem WLAN-Betrieb:** Die
  Werkseinrichtung startet automatisch nur die eine gewählte Verbindung (Kabel oder WLAN), und ihr
  `wpa_action`-Skript erneuert nur einen bereits laufenden DHCP-Client statt einen neuen zu starten
  - die andere Verbindung bekommt dadurch nie eine Adresse. `install.sh` liefert
  `/etc/network/interfaces` mit `eth0` und `eth1` beide auf Autostart und ersetzt
  `/etc/network/wpa_action` durch eine Fassung, die den DHCP-Client selbst startet, sobald WLAN
  verbindet. Radios, die vor dieser Änderung eingerichtet wurden, haben nur eine Verbindung auf
  Autostart; `install.sh` erneut ausführen, um die zweite hinzuzufügen (die im Menü eingerichteten
  WLAN-Zugangsdaten bleiben erhalten).
* **Home Assistant entdeckt eine „squeezebox” / „Lyrion Music Server”-Integration:** Die
  MAC-Adresse (Slim-Devices-OUI) und der Hostname des Radios passen zur eingebauten
  Geräteerkennung von Home Assistants `squeezebox`-Integration, obwohl kein echter
  Logitech-/Lyrion-Media-Server läuft - nur die `sendspin-url`, mit der es installiert wurde.
  Kann gefahrlos ignoriert werden; taucht bei jeder neuen DHCP-Adresse des Radios wieder auf
  (z. B. nach einem Neustart).
* **Kein Ton:** Steht „stumm” im Display? Dann das Lautstärkerad drücken.

## Technik
Die Hardware: i.MX25 (ARM926, 400 MHz, ohne Gleitkommaeinheit), 64 MB RAM, 128 MB Flash, Display
320×240. Das Programm braucht rund 10–30 % CPU.

| Datei | Inhalt |
|---|---|
| `app/main.cpp` | Sendspin-Client, Tastenbelegung, Titelanzeige |
| `app/alsa_sink.h` | Tonausgabe direkt über Kernel-ioctls, meldet die Abspielzeit für die Synchronisation |
| `app/ui.h` | Framebuffer, Schrift, Cover, Eingabegeräte, Helligkeit |
| `app/menu.h` | Menü, WLAN, Akku- und Netzanzeige |
| `app/ha.h` | Webhook und Uhrzeit von Home Assistant |
| `tc/atomics_armv5.c` | atomare Operationen für ARMv5 |

Stolpersteine, falls jemand selbst portiert:
* `echo 2 > /proc/cpu/alignment`, sonst scheitert der Noise-Handshake mit MAC-Fehler
* Der Kernel kennt `CLOCK_MONOTONIC_RAW` nicht (Patch in `patches/`)
* `struct input_event` ist hier 16 Byte lang, nicht 24
* Der Konsolen-Bildschirmschoner schaltet das Display ab, wenn das Programm die Tasten greift
* Das Display ist hochkant (240×320) verbaut und wird im Programm gedreht
* Die Audio-Weiche der Originalsoftware (`babydsp`) wird nicht verwendet

## Lizenz
Apache 2.0. Verwendet [sendspin-cpp](https://github.com/Sendspin/sendspin-cpp) (Apache 2.0) und
[stb](https://github.com/nothings/stb) (MIT / Public Domain).

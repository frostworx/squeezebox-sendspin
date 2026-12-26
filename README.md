# Sendspin on the Logitech Squeezebox Radio / UE Smart Radio

**English** · [Deutsch](README.de.md)

Turns an old Squeezebox Radio into a [Sendspin](https://github.com/Sendspin) player that plays **in
sync** with other Sendspin speakers in [Music Assistant](https://www.music-assistant.io/). The Linux
system on the device stays; only the Logitech user interface is replaced by a small C++ program with
display, buttons, wheels and a menu.

![Now playing](docs/screen-wiedergabe.png) ![Menu](docs/screen-menu-v5.png)

> Hobby project without any warranty, not affiliated with Logitech or the Sendspin project.
> Tested on **two** devices (**Squeezebox firmware 7.7.3 r16676**, Linux 2.6.26). Use at your own risk.
>
**Display switch in Home Assistant:** every radio gets a light "<radio> Display" (on, off, brightness) and a "Screen off" selection (never, 1, 5, 15, 60 minutes, same as in the menu).
`tools/ha_display.py` adds both to the radio's device page, the automation from `tools/ha_radio.py` receives the status
reports. For this the radio listens on port 8929 (only with `-H`/`-w`; commands need the webhook ID). A key on
the radio wakes the display even when HA switched it off.

> Display languages: English, German, French, Spanish, Dutch.

## Contents
* [Features](#features)
* [Requirements](#requirements)
* [Quick start with the prebuilt release](#quick-start-with-the-prebuilt-release)
* [1. Prepare the radio](#1-prepare-the-radio)
* [2. Build](#2-build)
* [3. Install](#3-install)
* [Controls](#controls)
* [Music Assistant](#music-assistant)
* [Home Assistant: presets](#home-assistant-presets)
* [Home Assistant: button events](#home-assistant-button-events)
* [Uninstall and recovery](#uninstall-and-recovery)
* [Troubleshooting](#troubleshooting)
* [Internals](#internals)

## Features
* PCM or FLAC playback at 44.1 and 48 kHz, in sync groups, over LAN or Wi-Fi
* Volume, mute and output delay controllable from Music Assistant
* Display: cover art, title, artist, album, progress, clock, battery level, network icon, mute badge,
  shuffle and repeat icons
* Shuffle and repeat can be toggled on the device (press the large wheel)
* Brightness follows the light sensor, or set to a fixed level (the sensor reports darkness with high,
  logarithmic values; the curve is matched to that, so the display stays dark in a dark room)
* Menu: network status, Wi-Fi scan and password entry, brightness, reboot, original interface
* With Home Assistant: own presets 1-6 per radio, the Plus button adds the radio to a group
* Configurable webhooks for all 19 physical buttons as automation triggers
* Starts on power-up; if the program keeps crashing, the original interface comes back

## Requirements
* Logitech **Squeezebox Radio** or **UE Smart Radio** (model X-R0001) running **Squeezebox firmware 7.7.3**
  (other 7.x versions are untested; the UE firmware 8.x does not work)
* A Linux machine with `git`, `python3`, `python3-venv`, `ssh`, `md5sum`
  (Debian/Ubuntu: `sudo apt install git python3-venv openssh-client`)
* About 1 GB of disk space and internet access for building
* Music Assistant with the Sendspin provider enabled
* Optional: Home Assistant for the presets

## Quick start with the prebuilt release
No build needed. Prepare the radio as described in [step 1](#1-prepare-the-radio), then on a Linux machine:

    curl -fsSLO https://github.com/olafkenfenheuer/squeezebox-sendspin/releases/latest/download/get.sh
    sh get.sh -m MUSIC-ASSISTANT-IP RADIO-IP

`get.sh` downloads the latest release, verifies the checksum and runs `install.sh`; all
[options](#3-install) apply here as well.

## 1. Prepare the radio
1. **Squeezebox firmware:** a *UE Smart Radio* has to be migrated back to the Squeezebox firmware
   first, see the [Lyrion guide](https://lyrion.org/getting-started/migrate-from-uesr/).
2. **Network:** set up Wi-Fi in the original interface (or plug in a network cable).
3. **Enable SSH:** *Settings → Advanced → Remote Login*. The IP address is shown there as well.
4. The default password is `1234`. You can change it with `passwd` on the radio.

## 2. Build
Only needed if you don't use the prebuilt release.

    git clone https://github.com/olafkenfenheuer/squeezebox-sendspin
    cd squeezebox-sendspin
    ./setup.sh

`setup.sh` fetches pinned versions of sendspin-cpp and stb, installs [Zig](https://ziglang.org/) as a
cross compiler into a local Python environment (`.venv`) and builds `build/sendspin-radio` (static,
ARMv5, about 1.5 MB). Nothing is installed system-wide.

## 3. Install
    ./install.sh -m MUSIC-ASSISTANT-IP RADIO-IP

| Option | Meaning | Default |
|---|---|---|
| `-m` | IP of Music Assistant (required) | |
| `-n` | player name in Music Assistant | `Radio` |
| `-l` | display language: `de`, `en`, `fr`, `es`, `nl` (also selectable in the menu) | `en` |
| `-t` | heading in the top left corner of the display | `Sendspin` |
| `-H`, `-w` | IP of Home Assistant and webhook ID (presets, button events and display control; choose any ID) | |
| `-u` | remove everything again | |

Example for a second device:

    ./install.sh -m 192.168.1.10 -n Kitchen 192.168.1.51

The script asks for the password once, checks that the target really is a Squeezebox Radio, copies
the files with checksum verification and reboots the radio. It mostly
adds new files, and replaces one factory script:

| File on the radio | Purpose |
|---|---|
| `/usr/bin/sendspin-radio` | the program |
| `/etc/init.d/rcS.local` | autostart in place of the original interface |
| `/etc/init.d/sendspin-radio.sh` | launcher (network, mixer, restart after a crash) |
| `/etc/sendspin-url`, `-name`, `-titel` | settings |
| `/etc/sendspin-ha` | Home Assistant (only with `-H`/`-w`) |
| `/etc/sendspin-buttons` | optional button filter, one `name=0\|1` per line; written by the HA integration |
| `/etc/sendspin-log` | optional debug logging, one `keys=0\|1`, `ha=0\|1` and/or `light=0\|1` per line; off by default |
| `/etc/sendspin-mixer.sh` | audio mixer settings as used by the original interface |
| `/etc/network/wpa_action` | replaces the factory script; fixes a boot-time Wi-Fi/DHCP race (see Troubleshooting) |
| `/etc/network/interfaces` | enables cable and Wi-Fi together (factory setup only auto-starts whichever one you chose) |

Running it again updates the installation.

## Controls
| Control | Function |
|---|---|
| Volume wheel | louder / quieter, press = mute |
| Play, Pause | start and pause playback |
| Rewind, Forward | previous / next track |
| Power | mute and display off, press again to wake up |
| Home | open / close the menu |
| Large wheel | turn: choose a preset, press = start it; press without turning: shuffle / repeat; in the menu: select and confirm |
| Arrow left | back; deletes a character during password entry |
| Preset 1-6 | via Home Assistant |
| Plus | add the radio to / remove it from the selected group (chosen on its device page in Home Assistant) |
| Bell | reported to Home Assistant |

**Menu:** Network (Wi-Fi name, IP addresses, connection) · Choose Wi-Fi · Brightness · Screen off (never, 1, 5, 15, 60 minutes without playback; any key wakes it) · Clock theme · Clock color · Language ·
Info · Restart · Original interface (until the next reboot).

**Clock theme and color:** The menu and Home Assistant offer four designs for the idle clock:
**Classic** (the previous large clock), **Compact** (clock with date and a subtle title), **Focus**
(very large clock, subtle title and date) and **Fat** (a screen-filling clock without other elements).
**Default** keeps the previous white clock with turquoise accents. The radio menu also has red, green and
blue channel controls (0–255 in 32 steps); Home Assistant provides a separate RGB light with a color picker.
The selected color applies to the clock and its accents and is stored with the mode in `/etc/.sendspin.farbe`;
the design remains in `/etc/.sendspin.uhr`. Both survive a reboot; during playback the previous screen is
unchanged. Via HTTP: `GET http://<radio>:8929/display?key=<webhook-id>&theme=0|1|2|3`,
`...&rgb=255,120,0` or `...&color_default=1`.

**Icons top right:** network plug = cable, bars = Wi-Fi signal; battery with charge level
(coloured = charging, red = almost empty). Without a battery nothing is shown.

**Now-playing screen:** a red *muted* badge stays while muted. Bottom right are the icons for
shuffle and repeat (with a small 1 for repeat one).

**Shuffle / repeat:** press the large wheel, turn to select, press to toggle (off → all → one). Arrow
left closes it, otherwise it disappears after 8 seconds.

**Cable and Wi-Fi:** when the cable is pulled, the player switches to Wi-Fi after a few seconds. If it
is plugged in again while running, the player stays on Wi-Fi without interruption until the connection
is set up anew (for example at the next power-on).

## Music Assistant
The radio appears under its name as a Sendspin player and can be added to sync groups. The
connection is encrypted but not paired (*unpaired access*). If you hear an offset between rooms,
compensate it with the static delay in the player settings: a higher value makes the player play
earlier.

## Home Assistant: presets
> **Easier alternative:** [ha-squeezebox-sendspin](https://github.com/olafkenfenheuer/ha-squeezebox-sendspin) is a HACS integration that installs the player via SSH and sets up presets, the group button and display control for you, through a config flow instead of the scripts below.

Every radio has its **own** presets 1-6. A preset button reports the radio name and the button to a
webhook (accepted from the local network only), and the automation *Squeezebox Radio Tasten* plays the
selected item on exactly that radio. Presets are assigned with drop-down fields on the radio's device page.

1. On your Linux machine, fetch stations and playlists and copy them to Home Assistant:
   `MA_HOST=... MA_TOKEN=... python3 tools/ma_library.py`, then `lib.json` to `/tmp/lib.json`.
2. On Home Assistant (for example in the SSH add-on, Python package `websockets`), **once per radio**:
   `WEBHOOK_ID=same-id-as-for--w RADIO="Kitchen Radio" python3 tools/ha_radio.py`
   With `COPY_FROM="other radio"` its presets are taken over as initial values.

The device page also has **"Gruppe (Plus-Taste)"** (group for the Plus button): Plus adds the radio to
this sync group or removes it.

All radio stations and your favourite playlists are offered. `RADIO` has to match the name given to
`install.sh -n` exactly; if you rename a radio, adjust `/etc/sendspin-name` and rename the entities in
Home Assistant accordingly.

## Home Assistant: button events

With `/etc/sendspin-ha` configured, the firmware can report every physical button to Home Assistant. The
companion [ha-squeezebox-sendspin](https://github.com/olafkenfenheuer/ha-squeezebox-sendspin) integration
provides a checkbox for each button under **Button presses to send to Home Assistant**, writes
`/etc/sendspin-buttons` and restarts the client. The file contains one `name=0|1` entry per line and is read
at client startup.

The 19 configurable buttons are `home`, `back`, `play`, `playpause` (the separate pause button), `next`,
`previous`, `mute`, `power`, `wheel_press`, `volume_up`, `volume_down`, `preset_1` through `preset_6`, `plus`
and `glocke`. The technical `status` report is always sent. Without a file or entry, presets, plus and bell
remain enabled for backwards compatibility; the other buttons default to off. An explicit `name=0` always
disables that button. Disabling a preset, plus or bell also disables its existing HA function because no
webhook is sent.

The HA integration turns each enabled button into a `squeezebox_sendspin_button` event containing `name`,
`entry_id`, `button`, `device_id` and `mac`. The firmware itself only sends the JSON webhook fields `radio`
and `button`; it does not prescribe an automation event format.

### Debug logging (opt-in)

Diagnostic logging is **off by default** to keep the radio log small. To enable it, create
`/etc/sendspin-log` on the radio with one setting per line:

    keys=1    # log every raw key event (KEY dev=... type=... code=... value=...)
    ha=1      # log Home Assistant webhook delivery attempts and HTTP results
    light=1   # log light sensor value and target brightness of the automatic display backlight

All settings are optional and default to `0` (off). The file is read once at client startup, so restart
the client after changing it (`killall sendspin-radio`). Without the file, no `KEY`, `HA` or `LIGHT`
diagnostic lines are written; the existing Sendspin library logs and display error messages are unaffected.

Example to enable all of them while troubleshooting:

    printf 'keys=1\nha=1\nlight=1\n' > /etc/sendspin-log
    killall sendspin-radio
    tail -f /var/log/sendspin.log

Button event handling, documentation and tests were prepared with **Mistral Vibe** and reviewed on a
Squeezebox Radio with Home Assistant.

## Uninstall and recovery
* **Remove cleanly:** `./install.sh -u RADIO-IP`
* **Only disable autostart:** `touch /etc/sendspin-aus` on the radio, then `reboot`
* **Original interface once:** menu → *Original interface*
* **Nothing works any more:** hold **ADD (plus)** while switching on. The factory reset removes all
  changes, including the SSH and Wi-Fi settings.

## Troubleshooting
* Log on the radio: `cat /var/log/sendspin.log` (empty after a reboot)
* **SSH refuses the connection:** the server is old. Connect manually like this:

      ssh -o HostKeyAlgorithms=+ssh-rsa -o KexAlgorithms=+diffie-hellman-group14-sha1 \
          -o Ciphers=+aes128-cbc -o MACs=+hmac-sha1 root@RADIO-IP

* **`REMOTE HOST IDENTIFICATION HAS CHANGED`:** a different device used this IP before:
  `ssh-keygen -R IP`
* **Player does not show up:** check the Music Assistant IP (`/etc/sendspin-url`), port 8927
* **Dropouts:** use a network cable if possible
* **No IP on Wi-Fi after the cable is pulled, or after a reboot with Wi-Fi only:** the factory
  setup only auto-starts the one interface you chose (cable or Wi-Fi), and its `wpa_action` script
  only renews an already-running DHCP client instead of starting one, so the other interface never
  gets an address. `install.sh` ships `/etc/network/interfaces` with both `eth0` and `eth1` set to
  auto-start, and replaces `/etc/network/wpa_action` with a version that starts the DHCP client
  itself once Wi-Fi associates. Radios installed before this change only have one interface
  auto-starting; run `install.sh` again to add the other one (Wi-Fi credentials set up via the menu
  are kept).
* **No sound:** does the display say *muted*? Press the volume wheel.
* **Home Assistant discovers a "squeezebox" / "Lyrion Music Server" integration:** the radio's MAC
  address (Slim Devices OUI) and hostname match Home Assistant's built-in `squeezebox` integration's
  discovery, even though no real Logitech/Lyrion Media Server is running - only the `sendspin-url`
  it was installed with. Safe to ignore; it can reappear whenever the radio gets a new DHCP lease
  (for example after a reboot).

## Internals
Hardware: i.MX25 (ARM926, 400 MHz, no FPU), 64 MB RAM, 128 MB flash, 320×240 display. The program
needs about 10-30 % CPU. Source comments are in German.

| File | Content |
|---|---|
| `app/main.cpp` | Sendspin client, button mapping, now-playing screen |
| `app/alsa_sink.h` | audio output via raw kernel ioctls, reports playback time for synchronisation |
| `app/ui.h` | framebuffer, fonts, cover art, input devices, brightness |
| `app/menu.h` | menu, Wi-Fi, battery and network indicators |
| `app/ha.h` | webhook and time from Home Assistant |
| `tc/atomics_armv5.c` | atomic operations for ARMv5 |

Pitfalls, in case you port something yourself:
* `echo 2 > /proc/cpu/alignment`, otherwise the Noise handshake fails with a MAC error
* The kernel has no `CLOCK_MONOTONIC_RAW` (patch in `patches/`)
* `struct input_event` is 16 bytes here, not 24
* The console screen blanker switches the display off when the program grabs the keys
* The panel is mounted in portrait (240×320) and rotated in software
* The audio crossover of the original software (`babydsp`) is not used

## License
Apache 2.0. Uses [sendspin-cpp](https://github.com/Sendspin/sendspin-cpp) (Apache 2.0) and
[stb](https://github.com/nothings/stb) (MIT / public domain).

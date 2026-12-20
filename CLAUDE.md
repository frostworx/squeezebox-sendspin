# CLAUDE.md

A from-scratch Sendspin player (C++20) for the **Logitech Squeezebox Radio / UE Smart Radio**
(Linux 2.6.26, i.MX25/ARM926, no FPU, 320×240 portrait display). It replaces the device's original
firmware entirely and turns it into a Music Assistant player with its own menu, presets and a
Home-Assistant-driven display light. Source comments are German; user-facing strings are
translated (de/en/fr/es/nl, see `app/i18n.h`). Default branch: `main`. Companion repo:
`ha-squeezebox-sendspin` (the Home Assistant integration that installs and configures this onto a
radio over SSH instead of the manual `install.sh`/`get.sh` path below).

## Layout

- `app/main.cpp` - Sendspin client, button mapping, now-playing screen (531 lines)
- `app/alsa_sink.h` - audio output via raw kernel ioctls (no ALSA on this kernel), reports playback
  time for Sendspin sync
- `app/ui.h` - framebuffer, fonts, cover art, input devices, brightness/backlight timeout
- `app/menu.h` - `Menu`, Wi-Fi/battery/network indicators, screen-off-after-N-minutes setting
- `app/ha.h` - `Ha` (fetches time and listens for Home-Assistant webhook commands: display
  on/off/brightness, screen-off timeout, play-chime-then-announce), `DisplayCommand`
- `app/i18n.h` - `enum Lang { DE, EN, FR, ES, NL }`, `enum class T` (string IDs), translation tables
- `app/config.h` - **gitignored**, created locally with `HA_HOST`, `HA_PORT`, `HA_WEBHOOK_ID`
  (per-installation secret; never commit a real one)
- `tc/atomics_armv5.c` - the only checked-in file under `tc/`; Zig ships no atomics for ARMv5, so
  `setup.sh` compiles this once and links it into every translation unit
- `radio/` - files installed onto the radio: `rcS.local` (autostart), `sendspin-radio.sh` (init
  script), `sendspin-mixer.sh`, `wpa_action` (fixes a DHCP race on pure-Wi-Fi boot)
- `patches/sendspin-cpp-linux-2.6.26.patch` - makes upstream `sendspin-cpp` build against this
  kernel (no `CLOCK_MONOTONIC_RAW`, `struct input_event` is 16 bytes not 24, alignment traps)
- `tools/release.sh` - packs `dist/squeezebox-sendspin.tar.gz` (+ `.sha256`) for a GitHub release;
  refuses to pack anything containing a local path, a `192.168.12x.` address, a webhook ID or
  `kenfenheuer.net`
- `tools/ha_radio.py`, `tools/ha_display.py`, `tools/ma_library.py` - the **old**, manual way to
  wire a radio into Home Assistant (helper `input_text`/template entities, run by hand over SSH on
  the HA host). Superseded by the `ha-squeezebox-sendspin` integration for new setups; kept for
  reference/fallback, not the recommended path anymore.
- `sendspin-cpp/`, `stb/` - fetched by `setup.sh` at pinned commits, gitignored, not vendored in
  this repo's history

## Commands

```bash
./setup.sh                              # fetch deps, set up the Zig/musl cross toolchain, build build/sendspin-radio
cmake --build build --target sendspin-radio   # rebuild after setup.sh has already run once
./tools/release.sh                      # pack dist/squeezebox-sendspin.tar.gz after a successful build
```

There is no host/native build target - this only cross-compiles for the radio's ARMv5/musl target
via Zig (`.venv/bin/python -m ziglang`, pinned to `ziglang==0.17.1`).

```bash
./install.sh -m MUSIC-ASSISTANT-IP [-n name] [-t title] [-l de|en|fr|es|nl] \
             [-H HOME-ASSISTANT-IP -w WEBHOOK-ID] [-V version] RADIO-IP   # build locally, then install
./get.sh    -m MUSIC-ASSISTANT-IP ... RADIO-IP                            # install the latest GitHub release, no build
./install.sh -u RADIO-IP                                                  # uninstall, restore stock firmware
```

Both scripts open one SSH connection to the radio (factory SSH password `1234`, old key
exchange/cipher/MAC algorithms enabled via `SSH_OPTS`) and `put()` each file with an md5sum check,
since the old SSH server occasionally reports a false error after a transfer.

## Conventions

- Keep `app/config.h` and `webhook-id.txt` out of git (already in `.gitignore`); never put a real
  webhook ID, IP or path into anything that ends up in `dist/` - `tools/release.sh` checks for this
  and fails the build if it finds one.
- Bump the version in a GitHub release tag (there is no `manifest.json`-style version file in this
  repo); `install.sh -V` writes it to `/etc/sendspin-version` on the radio, which
  `ha-squeezebox-sendspin`'s `update.py` reads to show "update available" in Home Assistant.
- When adding a user-facing string, add it to `enum class T` in `app/i18n.h` and translate it in
  all five languages (de/en/fr/es/nl) - don't leave a language falling back silently.
- `app/ha.h`'s webhook listener and `ha-squeezebox-sendspin`'s `installer.py`/`DISPLAY_PORT` (8929)
  must stay in sync: a new display/screen-off command added on one side needs its counterpart on
  the other.
- This hardware has real constraints (see README "Internals" and "Pitfalls") - don't assume a
  normal Linux/ALSA environment when touching `alsa_sink.h` or `ui.h`.

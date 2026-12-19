#!/usr/bin/env python3
"""Display-Schalter in Home Assistant: gibt ein HA-Paket aus, je Radio ein Licht "<Radio> Display"
und eine Auswahl "<Radio> Display aus" (nie, 1, 5, 15, 60 Minuten ohne Wiedergabe).

    WEBHOOK_ID=... [SPRACHE=de] python3 ha_display.py "Radio 1" "Radio 2" > /config/packages/radio_display.yaml

In configuration.yaml einmalig:

    homeassistant:
      packages: !include_dir_named packages

Die Statusmeldungen der Radios nimmt die Automation aus ha_radio.py entgegen.
"""
import json, os, re, sys


def slug(name):
    name = name.lower().translate(str.maketrans({"ä": "a", "ö": "o", "ü": "u", "ß": "ss"}))
    return re.sub(r"[^a-z0-9]+", "_", name).strip("_")


key, radios = os.environ["WEBHOOK_ID"], sys.argv[1:]
if not radios:
    sys.exit(__doc__)
q = json.dumps
de = os.environ.get("SPRACHE") == "de"
never, off_title = ("Nie", "Display aus") if de else ("Never", "Screen off")
words = {0: never, 1: "1 min", 5: "5 min", 15: "15 min", 60: "60 min"}
out = ["# erzeugt von tools/ha_display.py", "input_boolean:"]
out += [f"  {slug(r)}_display:\n    name: {q(r + ' Display an')}" for r in radios]
out += ["input_text:"] + [f"  {slug(r)}_ip:\n    name: {q(r + ' Adresse')}" for r in radios]
out += ["input_number:"] + [f"  {slug(r)}_display_level:\n    name: {q(r + ' Display Helligkeit')}\n"
                            "    min: 0\n    max: 100\n    unit_of_measurement: '%'" for r in radios]
out += [f"  {slug(r)}_display_timeout:\n    name: {q(r + ' ' + off_title + ' (min)')}\n    min: 0\n    max: 60" for r in radios]
out += ["rest_command:", "  radio_display:",
        "    url: " + q("http://{{ ip }}:8929/display?key=" + key + "&{{ query }}"),
        "    timeout: 5", "template:", "  - light:"]
for r in radios:
    s = slug(r)
    call = lambda query: ("        - action: rest_command.radio_display\n          data:\n"
                          f"            ip: \"{{{{ states('input_text.{s}_ip') }}}}\"\n"
                          f"            query: {q(query)}")
    out.append(f"      - name: {q(r + ' Display')}\n        unique_id: {s}_display\n"
               f"        icon: mdi:tablet\n"
               f"        state: \"{{{{ is_state('input_boolean.{s}_display', 'on') }}}}\"\n"
               f"        level: \"{{{{ (states('input_number.{s}_display_level') | float(0) * 2.55) | round }}}}\"\n"
               "        turn_on:\n" + call("state=on") + "\n"
               "        turn_off:\n" + call("state=off") + "\n"
               "        set_level:\n" + call("state=on&level={{ [(brightness / 2.55) | round, 1] | max | int }}"))
out.append("  - select:")
for r in radios:
    s = slug(r)
    table = "{% set m = {" + ", ".join(f"{k}: '{v}'" for k, v in words.items()) + "} %}"
    back = "{{ {" + ", ".join(f"'{v}': {k}" for k, v in words.items()) + "}[option] }}"
    out.append(f"      - name: {q(r + ' ' + off_title)}\n        unique_id: {s}_display_timeout\n"
               f"        icon: mdi:timer-outline\n"
               f"        options: {q('{{ ' + json.dumps(list(words.values())) + ' }}')}\n"
               f"        state: {q(table + '{{ m.get(states(' + repr('input_number.' + s + '_display_timeout') + ') | int(0), ' + repr(never) + ') }}')}\n"
               "        select_option:\n"
               "        - action: rest_command.radio_display\n          data:\n"
               f"            ip: \"{{{{ states('input_text.{s}_ip') }}}}\"\n"
               f"            query: {q('timeout=' + back)}")
print("\n".join(out))

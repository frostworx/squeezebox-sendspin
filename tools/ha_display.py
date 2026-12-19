#!/usr/bin/env python3
"""Display-Schalter in Home Assistant: je Radio ein Licht "Display" und eine Auswahl "Display aus"
(nie, 1, 5, 15, 60 Minuten ohne Wiedergabe), beide auf der Geraeteseite des Radios. In zwei Schritten
auf dem Home-Assistant-Rechner (z. B. SSH-Add-on):

1. Paket mit Hilfsfeldern und Befehl schreiben:

       WEBHOOK_ID=... python3 ha_display.py package "Radio 1" "Radio 2" > /config/packages/radio_display.yaml

   In configuration.yaml einmalig:

       homeassistant:
         packages: !include_dir_named packages

2. Nach dem Neuladen Licht und Auswahl an den Geraeten anlegen (Paket websockets; SPRACHE=de fuer Deutsch):

       [SPRACHE=de] python3 ha_display.py entities "Radio 1" "Radio 2"

Die Statusmeldungen der Radios nimmt die Automation aus ha_radio.py entgegen.
"""
import asyncio, json, os, re, sys, urllib.request

MINUTES = [0, 1, 5, 15, 60]


def slug(name):
    name = name.lower().translate(str.maketrans({"ä": "a", "ö": "o", "ü": "u", "ß": "ss"}))
    return re.sub(r"[^a-z0-9]+", "_", name).strip("_")


def package(radios):
    q, key = json.dumps, os.environ["WEBHOOK_ID"]
    out = ["# erzeugt von tools/ha_display.py", "input_boolean:"]
    out += [f"  {slug(r)}_display:\n    name: {q(r + ' Display an')}" for r in radios]
    out += ["input_text:"] + [f"  {slug(r)}_ip:\n    name: {q(r + ' Adresse')}" for r in radios]
    out += ["input_number:"]
    for r in radios:
        out.append(f"  {slug(r)}_display_level:\n    name: {q(r + ' Display Helligkeit')}\n"
                   "    min: 0\n    max: 100\n    unit_of_measurement: '%'")
        out.append(f"  {slug(r)}_display_timeout:\n    name: {q(r + ' Display aus (Minuten)')}\n    min: 0\n    max: 60")
    out += ["rest_command:", "  radio_display:",
            "    url: " + q("http://{{ ip }}:8929/display?key=" + key + "&{{ query }}"), "    timeout: 5"]
    return "\n".join(out)


def rest(path, data=None):
    req = urllib.request.Request("http://supervisor/core/api/" + path, None if data is None else json.dumps(data).encode(),
                                 {"Authorization": "Bearer " + os.environ["SUPERVISOR_TOKEN"], "Content-Type": "application/json"})
    return json.loads(urllib.request.urlopen(req, timeout=60).read())


def command(me, query):
    return [{"action": "rest_command.radio_display",
             "data": {"ip": "{{ states('input_text.%s_ip') }}" % me, "query": query}}]


def definitions(me):
    """Felder der beiden Vorlagen-Helfer: (Typ, Entity-ID, Daten)."""
    de = os.environ.get("SPRACHE") == "de"
    never, off_name = ("Nie", "Display aus") if de else ("Never", "Screen off")
    words = [never] + [f"{m} min" for m in MINUTES[1:]]
    back = "{{ {" + ", ".join(f"'{w}': {m}" for w, m in zip(words, MINUTES)) + "}[option] }}"
    table = "{" + ", ".join(f"{m}: '{w}'" for w, m in zip(words, MINUTES)) + "}"
    return [
        ("light", f"light.{me}_display", {
            "name": "Display",
            "state": "{{ is_state('input_boolean.%s_display', 'on') }}" % me,
            "level": "{{ (states('input_number.%s_display_level') | float(0) * 2.55) | round }}" % me,
            "turn_on": command(me, "state=on"),
            "turn_off": command(me, "state=off"),
            "set_level": command(me, "state=on&level={{ [(brightness / 2.55) | round, 1] | max | int }}"),
        }),
        ("select", f"select.{me}_display_aus" if de else f"select.{me}_screen_off", {
            "name": off_name,
            "state": "{{ %s.get(states('input_number.%s_display_timeout') | int(0), '%s') }}" % (table, me, never),
            "options": "{{ %s }}" % json.dumps(words),
            "select_option": command(me, "timeout=" + back),
        }),
    ]


async def entities(radios):
    import websockets
    async with websockets.connect("ws://supervisor/core/websocket", max_size=None) as ws:
        await ws.recv()
        await ws.send(json.dumps({"type": "auth", "access_token": os.environ["SUPERVISOR_TOKEN"]}))
        await ws.recv()
        n = 0

        async def call(t, **a):
            nonlocal n
            n += 1
            await ws.send(json.dumps({"id": n, "type": t, **a}))
            while True:
                m = json.loads(await ws.recv())
                if m.get("id") == n:
                    assert m["success"], m
                    return m["result"]

        async def ids():
            return {e["entity_id"] for e in await call("config/entity_registry/list")}

        for radio in radios:
            me = slug(radio)
            device = (await call("config/entity_registry/get", entity_id=f"media_player.{me}"))["device_id"]
            for kind, entity, data in definitions(me):
                if entity in await ids():
                    print("vorhanden:", entity)
                    continue
                flow = rest("config/config_entries/flow", {"handler": "template"})
                flow = rest("config/config_entries/flow/" + flow["flow_id"], {"next_step_id": kind})
                before = await ids()
                res = rest("config/config_entries/flow/" + flow["flow_id"], {**data, "device_id": device})
                assert res["type"] == "create_entry", res
                await asyncio.sleep(1)
                created = [e for e in (await ids()) - before if e.startswith(kind + ".")]
                if created and created[0] != entity:
                    await call("config/entity_registry/update", entity_id=created[0], new_entity_id=entity)
                print("angelegt:", entity)


if __name__ == "__main__":
    if len(sys.argv) < 3 or sys.argv[1] not in ("package", "entities"):
        sys.exit(__doc__)
    if sys.argv[1] == "package":
        print(package(sys.argv[2:]))
    else:
        asyncio.run(entities(sys.argv[2:]))

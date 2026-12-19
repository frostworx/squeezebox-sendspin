#!/usr/bin/env python3
"""Home Assistant fuer ein Radio einrichten: eigene Presets 1-6 und die gemeinsame Tasten-Automation.

Laeuft auf dem Home-Assistant-Rechner (z. B. SSH-Add-on, Paket websockets). Je Radio einmal:

    WEBHOOK_ID=... RADIO="Radio 2" [COPY_FROM="Radio"] [GROUP=media_player.meine_gruppe] python3 ha_radio.py

Die Plus-Taste nimmt das Radio in die Gruppe auf oder heraus, die auf der Geraeteseite gewaehlt ist
(alle Gruppen aus Music Assistant). GROUP setzt dafuer einen Startwert.

RADIO ist der Name des Players in Music Assistant. Zur Auswahl stehen die Sender und favorisierten
Playlisten aus /tmp/lib.json (siehe ma_library.py). Erneutes Ausfuehren ist unschaedlich.
"""
import asyncio, json, os, re, urllib.request, websockets

TOKEN = os.environ["SUPERVISOR_TOKEN"]
WEBHOOK = os.environ["WEBHOOK_ID"]      # dieselbe wie bei install.sh -w
RADIO = os.environ["RADIO"]
COPY_FROM = os.environ.get("COPY_FROM", "")
LIB = json.load(open("/tmp/lib.json"))


def slug(name):
    name = name.lower().translate(str.maketrans({"ä": "a", "ö": "o", "ü": "u", "ß": "ss"}))
    return re.sub(r"[^a-z0-9]+", "_", name).strip("_")


def rest(path, data=None):
    req = urllib.request.Request("http://supervisor/core/api/" + path, None if data is None else json.dumps(data).encode(),
                                 {"Authorization": "Bearer " + TOKEN, "Content-Type": "application/json"})
    return json.loads(urllib.request.urlopen(req, timeout=60).read())


def automation():
    is_preset = "{{ knopf.startswith('preset_') and medium not in ['', 'unknown', 'unavailable'] }}"
    member = "{{ 'media_player.' ~ radio in (state_attr(gruppe, 'group_members') or []) }}"
    return {
        "alias": "Squeezebox Radio Tasten",
        "description": "Preset-Tasten spielen input_text.<radio>_preset_N auf dem gedrueckten Radio; "
                       "Plus nimmt es in die Gruppe auf oder heraus",
        "triggers": [{"trigger": "webhook", "webhook_id": WEBHOOK, "local_only": True, "allowed_methods": ["POST"]}],
        "variables": {
            "knopf": "{{ trigger.json.button }}",
            "radio": "{{ trigger.json.radio | slugify }}",
            "medium": "{{ states('input_text.' ~ radio ~ '_' ~ knopf) }}",
            "gruppe": "{{ states('input_text.' ~ radio ~ '_gruppe') }}",
        },
        "conditions": [],
        "actions": [{"choose": [
            {"conditions": [{"condition": "template", "value_template":
                             "{{ knopf == 'status' and states['input_boolean.' ~ radio ~ '_display'] is not none }}"}],
             "sequence": [
                 {"action": "input_text.set_value", "target": {"entity_id": "input_text.{{ radio }}_ip"},
                  "data": {"value": "{{ trigger.json.ip }}"}},
                 {"action": "input_number.set_value", "target": {"entity_id": "input_number.{{ radio }}_display_level"},
                  "data": {"value": "{{ trigger.json.level }}"}},
                 {"action": "input_number.set_value", "target": {"entity_id": "input_number.{{ radio }}_display_timeout"},
                  "data": {"value": "{{ trigger.json.timeout }}"}},
                 {"action": "input_boolean.turn_{{ trigger.json.display }}",
                  "target": {"entity_id": "input_boolean.{{ radio }}_display"}}]},
            {"conditions": [{"condition": "template", "value_template": is_preset}],
             "sequence": [{"action": "music_assistant.play_media", "target": {"entity_id": "media_player.{{ radio }}"},
                           "data": {"media_id": "{{ medium }}", "enqueue": "replace"}}]},
            {"conditions": [{"condition": "template", "value_template": "{{ knopf == 'plus' and gruppe.startswith('media_player.') }}"}],
             "sequence": [{"if": [{"condition": "template", "value_template": member}],
                           "then": [{"action": "media_player.unjoin", "target": {"entity_id": "media_player.{{ radio }}"}}],
                           "else": [{"action": "media_player.join", "target": {"entity_id": "{{ gruppe }}"},
                                     "data": {"group_members": ["media_player.{{ radio }}"]}}]}]},
        ]}],
        "mode": "queued",
    }


async def main():
    options = {"—": ""}
    for item in LIB["radios"] + [p for p in LIB["playlists"] if p["fav"]]:
        options.setdefault(item["name"].strip(), item["uri"])
    table = "{% set m = " + json.dumps(options, ensure_ascii=False) + " %}"
    me = slug(RADIO)

    async with websockets.connect("ws://supervisor/core/websocket", max_size=None) as ws:
        await ws.recv()
        await ws.send(json.dumps({"type": "auth", "access_token": TOKEN}))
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

        device = (await call("config/entity_registry/get", entity_id=f"media_player.{me}"))["device_id"]
        for i in range(1, 7):
            text, select = f"input_text.{me}_preset_{i}", f"select.{me}_preset_{i}"
            if text not in await ids():
                new = await call("input_text/create", name=f"{RADIO} Preset {i} URI", max=255)
                await asyncio.sleep(1)
                await call("config/entity_registry/update", entity_id=f"input_text.{new['id']}", new_entity_id=text)
                if COPY_FROM:
                    old = rest(f"states/input_text.{slug(COPY_FROM)}_preset_{i}")["state"]
                    if old not in ("unknown", "unavailable"):
                        rest("services/input_text/set_value", {"entity_id": text, "value": old})
            if select not in await ids():
                flow = rest("config/config_entries/flow", {"handler": "template"})
                flow = rest("config/config_entries/flow/" + flow["flow_id"], {"next_step_id": "select"})
                before = await ids()
                res = rest("config/config_entries/flow/" + flow["flow_id"], {
                    "name": f"Preset {i}", "device_id": device,
                    "state": table + "{{ m.items()|selectattr('1','eq',states('%s'))|map(attribute='0')|first|default('—') }}" % text,
                    "options": table + "{{ m.keys()|list }}",
                    "select_option": [{"action": "input_text.set_value", "target": {"entity_id": text},
                                       "data": {"value": table + "{{ m.get(option, '') }}"}}],
                })
                assert res["type"] == "create_entry", res
                await asyncio.sleep(1)
                created = [e for e in (await ids()) - before if e.startswith("select.")]
                if created and created[0] != select:
                    await call("config/entity_registry/update", entity_id=created[0], new_entity_id=select)

        # Auswahlfeld "Gruppe (Plus-Taste)": alle Gruppen aus Music Assistant
        text, select = f"input_text.{me}_gruppe", f"select.{me}_gruppe"
        if text not in await ids():
            new = await call("input_text/create", name=f"{RADIO} Gruppe ID", max=255)
            await asyncio.sleep(1)
            await call("config/entity_registry/update", entity_id=f"input_text.{new['id']}", new_entity_id=text)
        if os.environ.get("GROUP"):
            rest("services/input_text/set_value", {"entity_id": text, "value": os.environ["GROUP"]})
        if select not in await ids():
            groups = "states.media_player|selectattr('attributes.mass_player_type','eq','group')"
            flow = rest("config/config_entries/flow", {"handler": "template"})
            flow = rest("config/config_entries/flow/" + flow["flow_id"], {"next_step_id": "select"})
            before = await ids()
            res = rest("config/config_entries/flow/" + flow["flow_id"], {
                "name": "Gruppe (Plus-Taste)", "device_id": device,
                "state": "{{ state_attr(states('%s'),'friendly_name') or '—' }}" % text,
                "options": "{{ ['—'] + (%s|map(attribute='name')|list) }}" % groups,
                "select_option": [{"action": "input_text.set_value", "target": {"entity_id": text}, "data": {
                    "value": "{{ %s|selectattr('name','eq',option)|map(attribute='entity_id')|first|default('') }}" % groups}}],
            })
            assert res["type"] == "create_entry", res
            await asyncio.sleep(1)
            created = [e for e in (await ids()) - before if e.startswith("select.")]
            if created and created[0] != select:
                await call("config/entity_registry/update", entity_id=created[0], new_entity_id=select)

        rest("config/automation/config/squeezebox_radio_tasten", automation())
        await asyncio.sleep(3)
        for i in range(1, 7):
            state = rest(f"states/select.{me}_preset_{i}")
            print("==", state["attributes"].get("friendly_name"), "|", state["state"])
        state = rest(f"states/select.{me}_gruppe")
        print("==", state["attributes"].get("friendly_name"), "|", state["state"], "|", state["attributes"].get("options"))

asyncio.run(main())

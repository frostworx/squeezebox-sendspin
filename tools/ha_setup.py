# Einmalig auf HA ausfuehren: Textfelder, Automation und Dashboard-Karte fuer die Radio-Presets.
import asyncio, json, os, urllib.request, websockets
WH = os.environ["WEBHOOK_ID"]          # wie HA_WEBHOOK_ID in app/config.h
DASHBOARD = os.environ.get("DASHBOARD", "")  # url_path eines Dashboards, leer = keine Karte
TOKEN = os.environ["SUPERVISOR_TOKEN"]
async def main():
    async with websockets.connect("ws://supervisor/core/websocket", max_size=None) as ws:
        await ws.recv()
        await ws.send(json.dumps({"type": "auth", "access_token": TOKEN})); await ws.recv()
        n = 0
        async def call(t, **a):
            nonlocal n; n += 1
            await ws.send(json.dumps({"id": n, "type": t, **a}))
            while True:
                m = json.loads(await ws.recv())
                if m.get("id") == n:
                    assert m["success"], m
                    return m["result"]
        states = {s["entity_id"] for s in await call("get_states")}
        print("Player:", [e for e in states if e.startswith("media_player.radio")])
        for i in range(1, 7):
            if f"input_text.radio_preset_{i}" not in states:
                await call("input_text/create", name=f"Radio Preset {i}", max=255, icon=f"mdi:numeric-{i}-box")
        auto = {
            "alias": "Squeezebox Radio Tasten",
            "description": "Presets 1-6 spielen, was in input_text.radio_preset_N steht (Name oder URI aus Music Assistant).",
            "mode": "restart",
            "triggers": [{"trigger": "webhook", "webhook_id": WH, "local_only": True, "allowed_methods": ["POST"]}],
            "variables": {"knopf": "{{ trigger.json.button }}",
                          "medium": "{{ states('input_text.radio_' ~ trigger.json.button) }}"},
            "conditions": [{"condition": "template", "value_template":
                            "{{ knopf.startswith('preset_') and medium not in ['', 'unknown', 'unavailable'] }}"}],
            "actions": [{"action": "music_assistant.play_media", "target": {"entity_id": "media_player.radio"},
                         "data": {"media_id": "{{ medium }}", "enqueue": "replace"}}],
        }
        req = urllib.request.Request("http://supervisor/core/api/config/automation/config/squeezebox_radio_tasten",
                                     json.dumps(auto).encode(),
                                     {"Authorization": "Bearer " + TOKEN, "Content-Type": "application/json"})
        print(urllib.request.urlopen(req).read().decode())
        if not DASHBOARD:
            return
        cfg = await call("lovelace/config", url_path=DASHBOARD, force=True)
        sections = cfg["views"][0]["sections"]
        if "radio_preset_1" not in json.dumps(sections):
            sections.append({"type": "grid", "cards": [
                {"type": "heading", "heading": "Radio Presets", "heading_style": "title"},
                {"type": "entities", "entities": [{"entity": f"input_text.radio_preset_{i}", "name": f"Preset {i}"}
                                                  for i in range(1, 7)], "grid_options": {"columns": "full"}}]})
            await call("lovelace/config/save", url_path=DASHBOARD, config=cfg)
        states = {s["entity_id"] for s in await call("get_states")}
        print(sorted(e for e in states if "radio_preset" in e or "squeezebox_radio" in e))
asyncio.run(main())

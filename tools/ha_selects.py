# Preset-Auswahlfelder (Template-Select) am Geraet "Radio". Liste: alle Sender + favorisierte Playlisten.
import asyncio, json, os, urllib.request, websockets
LIB = json.load(open("/tmp/lib.json"))     # von tools/ma_library.py
DASHBOARD = os.environ.get("DASHBOARD", "")
TOKEN = os.environ["SUPERVISOR_TOKEN"]
OPT = {"—": ""}
for i in LIB["radios"] + [p for p in LIB["playlists"] if p["fav"]]:
    OPT.setdefault(i["name"].strip(), i["uri"])

def rest(path, data=None):
    req = urllib.request.Request("http://supervisor/core/api/" + path, None if data is None else json.dumps(data).encode(),
                                 {"Authorization": "Bearer " + TOKEN, "Content-Type": "application/json"})
    return json.loads(urllib.request.urlopen(req).read())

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
        dev = (await call("config/entity_registry/get", entity_id="media_player.radio"))["device_id"]
        have = {s["entity_id"] for s in await call("get_states")}
        table = "{% set m = " + json.dumps(OPT, ensure_ascii=False) + " %}"
        for i in range(1, 7):
            if f"select.radio_preset_{i}" in have:
                continue
            flow = rest("config/config_entries/flow", {"handler": "template"})
            flow = rest("config/config_entries/flow/" + flow["flow_id"], {"next_step_id": "select"})
            res = rest("config/config_entries/flow/" + flow["flow_id"], {
                "name": f"Radio Preset {i}", "device_id": dev,
                "state": table + "{{ m.items()|selectattr('1','eq',states('input_text.radio_preset_%d'))|map(attribute='0')|first|default('—') }}" % i,
                "options": table + "{{ m.keys()|list }}",
                "select_option": [{"action": "input_text.set_value", "target": {"entity_id": f"input_text.radio_preset_{i}"},
                                   "data": {"value": table + "{{ m.get(option, '') }}"}}],
            })
            print("flow", i, res["type"], res.get("errors"))
        await asyncio.sleep(2)
        if DASHBOARD:  # Karte aus ha_setup.py auf die Auswahlfelder umstellen
            cfg = await call("lovelace/config", url_path=DASHBOARD, force=True)
            for sec in cfg["views"][0]["sections"]:
                for c in sec["cards"]:
                    if c["type"] == "entities" and "radio_preset" in json.dumps(c):
                        for row in c["entities"]:
                            row["entity"] = row["entity"].replace("input_text.", "select.")
            await call("lovelace/config/save", url_path=DASHBOARD, config=cfg)
        for s in await call("get_states"):
            if s["entity_id"].startswith("select.") and "preset" in s["entity_id"]:
                print("OK", s["entity_id"], s["state"], len(s["attributes"].get("options", [])))
asyncio.run(main())

#!/usr/bin/env python3
"""Sender und Playlisten aus Music Assistant nach lib.json schreiben (Eingabe fuer ha_selects.py).

MA_HOST=192.168.1.10 MA_TOKEN=... python3 ma_library.py
"""
import asyncio, json, os, websockets

async def main():
    async with websockets.connect(f"ws://{os.environ['MA_HOST']}:8095/ws", max_size=None) as ws:
        await ws.recv()
        async def call(cmd, **args):
            await ws.send(json.dumps({"message_id": cmd, "command": cmd, "args": args}))
            parts = []
            while True:
                m = json.loads(await ws.recv())
                if m.get("message_id") != cmd:
                    continue
                if m.get("partial"):
                    parts += m["result"]
                    continue
                return parts + m["result"] if parts else m.get("result")
        await call("auth", token=os.environ["MA_TOKEN"])
        lib = {}
        for kind in ("radios", "playlists"):
            items = await call(f"music/{kind}/library_items", limit=500)
            lib[kind] = [{"name": i["name"], "uri": i["uri"], "fav": i.get("favorite")} for i in items]
        json.dump(lib, open("lib.json", "w"), ensure_ascii=False)

asyncio.run(main())

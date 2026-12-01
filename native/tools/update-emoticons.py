#!/usr/bin/env python3
"""Refreshes native/data/emoticons.json, the emoji list of the reaction and composer picker.

It is Teams' own emoticon list (the same one Teams' picker reads, published without a sign-in),
trimmed to what the picker needs: each category's title, and for each emoji its reaction key, the
Unicode emoji, its name and its search keywords. Reactions must be sent with Teams' ids, or other
Teams clients do not show them; the ids that Teams maps to other service keys are mapped here
(verified live, OST docs/spec/messages-and-composer.md "Reaction keys"): "yes" is sent as "like",
"star" as "starMSER", and Teams' second thumbs-up "like" (sent as "likeWithFaceMSER") is left out.

Usage: native/tools/update-emoticons.py [VERSION]   (VERSION: Teams' emoticonAssetVersion)
"""
import json
import sys
import urllib.request
from pathlib import Path

VERSION = sys.argv[1] if len(sys.argv) > 1 else "ec4576179210cde40ce5494513213583"  # live 2026-11-07
URL = f"https://statics.teams.cdn.office.net/evergreen-assets/personal-expressions/v1/metadata/{VERSION}/en-us.json"
OUT = Path(__file__).resolve().parent.parent / "data" / "emoticons.json"
SERVICE_KEYS = {"yes": "like", "star": "starMSER"}
LEFT_OUT = {"like"}

with urllib.request.urlopen(URL, timeout=30) as reply:
    source = json.load(reply)

seen = set()
categories = []
for category in source["categories"]:
    emoji = []
    for e in category.get("emoticons", []):
        if e["id"] in LEFT_OUT or e["id"] in seen or not e.get("unicode"):
            continue
        seen.add(e["id"])
        words = sorted({w.lower() for w in e.get("keywords", []) if w.strip()})
        emoji.append([SERVICE_KEYS.get(e["id"], e["id"]), e["unicode"], e["description"], " ".join(words)])
    categories.append({"title": category.get("title") or category.get("description") or "", "emoji": emoji})

OUT.write_text(json.dumps({"version": VERSION, "categories": categories}, ensure_ascii=False, separators=(",", ":")) + "\n")
print(f"{OUT}: {sum(len(c['emoji']) for c in categories)} emoji in {len(categories)} categories, {OUT.stat().st_size // 1024} KB")

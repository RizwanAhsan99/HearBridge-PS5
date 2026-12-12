#!/usr/bin/env python3
"""Write payloads.json + icons.json for PS5 Payload Manager (itsPLK).

Add this source in Payload Manager -> Settings -> Manage Sources:
  https://raw.githubusercontent.com/RizwanAhsan99/HearBridge-PS5/main/payloads.json

usage: gen_payloads_json.py <version> <elf> [YYYY-MM-DD]
The ELF must be the one attached to release v<version> (its SHA-256 goes in
the catalog and Payload Manager checks every download against it).
"""
import base64
import datetime
import hashlib
import json
import os
import sys

REPO = "RizwanAhsan99/HearBridge-PS5"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    version, elf = sys.argv[1].lstrip("vV"), sys.argv[2]
    day = sys.argv[3] if len(sys.argv) > 3 else datetime.date.today().isoformat()
    with open(elf, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    name = "HearBridge-%s.elf" % version
    catalog = {
        "name": "HearBridge PS5",
        "icons_url": "icons.json",
        "payloads": [{
            "id": "hearbridge",
            "name": "HearBridge",
            "filename": name,
            "url": "https://github.com/%s/releases/download/v%s/%s" % (REPO, version, name),
            "description": "Bluetooth headphones for game and system audio (Tempest 3D through "
                           "USB headphones), on the console chip or a USB dongle. Web page on port 6767.",
            "version": "v" + version,
            "last_update": day,
            "category": "Audio",
            "checksum": sha,
            "author": "X-F1REBALL-X, RizwanAhsan99",
            "icon_key": "hearbridge",
            "details_url": "https://raw.githubusercontent.com/%s/main/README.md" % REPO,
            "source": "https://github.com/%s/releases" % REPO,
        }],
    }
    with open(os.path.join(ROOT, "docs", "img", "icon.png"), "rb") as f:
        icon = "data:image/png;base64," + base64.b64encode(f.read()).decode()
    if len(icon) > 12288:
        sys.exit("icon too large for Payload Manager (%d > 12288 chars)" % len(icon))
    for fn, obj in (("payloads.json", catalog), ("icons.json", {"icons": {"hearbridge": icon}})):
        with open(os.path.join(ROOT, fn), "w", newline="\n") as f:
            json.dump(obj, f, indent=2)
            f.write("\n")
    print("payloads.json: %s v%s sha256 %s" % (name, version, sha))


if __name__ == "__main__":
    main()

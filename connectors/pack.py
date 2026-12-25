#!/usr/bin/env python3
"""Packs the extension for Claude Desktop: pack.py <file>, such as build/spritz-dj.mcpb.

It takes its version from CMakeLists.txt. The same source always gives the same file.
"""

import json
import pathlib
import re
import sys
import zipfile

here = pathlib.Path(__file__).resolve().parent
source = here / "claude-desktop"

if len(sys.argv) != 2:
    sys.exit(__doc__)

version = re.search(r"project\(SpritzDJ VERSION ([\d.]+)", (here.parent / "CMakeLists.txt").read_text(encoding="utf-8")).group(1)
manifest = json.loads((source / "manifest.json").read_text(encoding="utf-8"))
manifest["version"] = version
contents = {"manifest.json": json.dumps(manifest, indent=2) + "\n",
            "server/index.js": (source / "server" / "index.js").read_text(encoding="utf-8")}

target = pathlib.Path(sys.argv[1])
target.parent.mkdir(parents=True, exist_ok=True)

with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as package:
    for name, text in contents.items():
        package.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), text, zipfile.ZIP_DEFLATED)

print(f"{target}, version {version}")

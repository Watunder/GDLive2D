#!/usr/bin/env python
# -*- coding: utf-8 -*-

import re
import sys

if len(sys.argv) < 2:
    print("Invalid usage of strip_scene_meta.py, it should be called with a path to one or multiple files.")
    sys.exit(1)

# Scene and resource headers can carry a UID or a step count, and Godot 4.6 tags every node with a unique ID.
HEADER = re.compile(r"^\[[a-z_]+\b")
METADATA = re.compile(r' uid="uid://[^"]*"| unique_id=\d+| load_steps=\d+')

changed = []

for file in sys.argv[1:]:
    with open(file, "rt", encoding="utf-8", newline="") as f:
        original = f.read()

    stripped = "".join(METADATA.sub("", line) if HEADER.match(line) else line for line in original.splitlines(True))

    if stripped != original:
        with open(file, "wt", encoding="utf-8", newline="") as f:
            f.write(stripped)
        changed.append(file)

for file in changed:
    print(f"FIXED: {file}")

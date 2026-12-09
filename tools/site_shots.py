#!/usr/bin/env python3
# Skyloom 7 website screenshots: renders every theme at 1.5x with the dev tool, writes docs/img/<theme>/*.webp
# Copyright (C) 2026 chmaha, GPL-3.0-or-later
import subprocess, sys, tempfile
from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parent.parent
dev = root / "build/Skyloom7Dev_artefacts/Release/Skyloom7Dev"
themes = ["ember", "violet", "ocean", "midnight", "rose", "copper"]
scale = 1.5
panel_top = int(500 * scale)
tabs = {"decay": "tab1", "early": "tab2", "echoes": "tab3", "tone": "tab4", "motion": "tab5", "dynamics": "tab6",
        "space": "tab7", "options": "tab8", "eq": "readme", "surround": "surround-tab"}

with tempfile.TemporaryDirectory() as tmp:
    for i, theme in enumerate(themes, start=1):
        src = Path(tmp) / theme
        subprocess.run([str(dev), "gui", "--scale", str(scale), "--theme", str(i), "--out", str(src)],
                       check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        out = root / "docs/img" / theme
        out.mkdir(parents=True, exist_ok=True)
        def save(im, name):
            im.convert("RGB").save(out / f"{name}.webp", quality=88, method=6)
        save(Image.open(src / "readme.png"), "hero")
        save(Image.open(src / "collapsed.png"), "main")
        save(Image.open(src / "surround-view1.png"), "main-surround")
        save(Image.open(src / "surround-view2.png"), "main-surround-wet")
        for name, shot in tabs.items():
            im = Image.open(src / f"{shot}.png")
            save(im.crop((0, panel_top, im.width, im.height)), f"panel-{name}")
        print(theme, file=sys.stderr)

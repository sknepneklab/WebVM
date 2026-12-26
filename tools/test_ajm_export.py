#!/usr/bin/env python3
"""Run what the page exports for AJM in AJM.

export_for_ajm.mjs makes the files with the page's own code. Every script then
runs in a process of its own, as a user would run it, and the tissue at the
end is compared with that of the page. AJM is only imported, never changed.

usage: test_ajm_export.py <folder with ajm.so> [<folder to keep the files in>]
"""

import json
import math
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def run(case, folder, ajm):
    name, out = case["name"], folder/f"{case['name']}_output"
    environment = {**os.environ, "PYTHONPATH": ajm, "PYTHONDONTWRITEBYTECODE": "1"}
    done = subprocess.run([sys.executable, str(folder/f"{name}.py"), "--time", repr(case["time"]), "--every", repr(case["time"]/2), "--output", str(out)],
                          capture_output=True, text=True, env=environment)
    if done.returncode:
        return name, None, f"the script failed:\n{done.stdout[-1500:]}{done.stderr[-3000:]}"
    files = sorted(out.glob("tissue_*.json"))
    if len(files) < 2 or len(list(out.glob("cells_*.vtp"))) != len(files):
        return name, None, f"wrong number of files: {[f.name for f in out.iterdir()]}"
    a, b = (json.loads(path.read_text())["mesh"] for path in (files[-1], folder/f"{name}_expected.json"))
    if len(a["vertices"]) != len(b["vertices"]):
        return name, None, "the number of vertices differs"
    worst = 0.0
    for v, w in zip(a["vertices"], b["vertices"]):
        x, y = (p - q for p, q in zip(v["r"], w["r"]))
        if case["box"]:                                  # the copy above is shifted by the tilt
            lx, ly, tilt = case["box"]
            row = round(y/ly)
            x, y = x - row*tilt, y - row*ly
            x -= lx*round(x/lx)
        worst = max(worst, math.hypot(x, y))
    myosin = 0.0
    for f, g in zip(a["faces"], b["faces"]):
        if not g["outer"] and g["type"] == "active" and len(f["myo"]) == len(g["myo"]):
            k = f["vertices"].index(g["vertices"][0]) if g["vertices"][0] in f["vertices"] else 0
            myosin = max([myosin] + [abs(x - y) for x, y in zip(f["myo"][k:] + f["myo"][:k], g["myo"])])
    return name, worst, f"{case['flips']} flips, positions {worst:.1e}, myosin {myosin:.1e}" + ("" if case["exact"] else "  (random, not compared)")


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    ajm = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(sys.argv[2] if len(sys.argv) == 3 else temporary).resolve()
        folder.mkdir(parents=True, exist_ok=True)
        subprocess.run(["node", str(Path(__file__).with_name("export_for_ajm.mjs")), str(folder), os.environ.get("STEPS", "Infinity")], check=True)
        cases, failed = json.loads((folder/"cases.json").read_text()), False
        with ThreadPoolExecutor(max_workers=int(os.environ.get("JOBS", 6))) as pool:
            for case, (name, worst, text) in zip(cases, pool.map(lambda case: run(case, folder, ajm), cases)):
                bad = worst is None or (case["exact"] and worst > 1e-8)
                failed = failed or bad
                print(f"{'FAILED' if bad else 'ok    '} {name}: {text}")
                for remark in case["remarks"]:
                    print(f"         - {remark}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

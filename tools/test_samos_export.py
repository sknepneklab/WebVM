#!/usr/bin/env python3
"""Run what the page exports for SAMoS in SAMoS.

export_for_samos.mjs makes the files with the page's own code. Every script then
runs in a process of its own, as a user would run it, and the cell centres at the
end are compared with those of the page. SAMoS is only imported, never changed.

usage: test_samos_export.py <folder with the Python package samos> [<folder to keep the files in>]
"""

import json
import math
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def run(case, folder, samos):
    name, out = case["name"], folder/f"{case['name']}_output"
    environment = {**os.environ, "PYTHONPATH": samos, "PYTHONDONTWRITEBYTECODE": "1", "OMP_NUM_THREADS": "1"}
    done = subprocess.run([sys.executable, str(folder/f"{name}.py"), "--time", repr(case["time"]), "--every", repr(case["time"]/2), "--output", str(out)],
                          capture_output=True, text=True, env=environment)
    if done.returncode:
        return None, f"the script failed:\n{done.stdout[-1500:]}{done.stderr[-3000:]}"
    files = sorted(out.glob("tissue_*.json"))
    if len(files) != 3 or len(list(out.glob("cells_*.vtp"))) != 3 or len(list(out.glob("centres_*.vtp"))) != 3:
        return None, f"wrong number of files: {sorted(f.name for f in out.iterdir())}"
    ours, theirs = (json.loads(path.read_text())["particles"] for path in (folder/f"{name}_expected.json", files[-1]))
    if len(ours) != len(theirs):
        return None, "the number of cells differs"
    lx, ly = case["box"]
    worst = 0.0
    for p, q in zip(ours, theirs):
        x, y = p["r"][0] - q["r"][0], p["r"][1] - q["r"][1]
        worst = max(worst, math.hypot(x - lx*round(x/lx), y - ly*round(y/ly)))
    return worst, f"{case['flips']} flips, positions {worst:.1e}" + ("" if case["exact"] else "  (random or other rules, not compared)")


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    samos = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(sys.argv[2] if len(sys.argv) == 3 else temporary).resolve()
        folder.mkdir(parents=True, exist_ok=True)
        subprocess.run(["node", str(Path(__file__).with_name("export_for_samos.mjs")), str(folder)], check=True)
        cases, failed = json.loads((folder/"cases.json").read_text()), False
        with ThreadPoolExecutor(max_workers=int(os.environ.get("JOBS", 6))) as pool:
            for case, (worst, text) in zip(cases, pool.map(lambda case: run(case, folder, samos), cases)):
                bad = worst is None or (case["exact"] and worst > 1e-8)
                failed = failed or bad
                print(f"{'FAILED' if bad else 'ok    '} {case['name']}: {text}")
                for remark in case["remarks"]:
                    print(f"         - {remark}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

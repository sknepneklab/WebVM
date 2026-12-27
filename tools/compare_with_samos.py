#!/usr/bin/env python3
"""Compare the active vertex model of WebVM with that of SAMoS on the same tissues.

WebVM makes a tissue and writes it out with its own forces, areas, perimeters
and stresses, and its state after a number of time steps. SAMoS then starts from
the same centres and does the same calculation. SAMoS is only imported, never
changed.

usage: compare_with_samos.py <folder with the Python package samos> <path of centres_case>

SAMoS writes the energy of a cell as

    K/2 (A - A0)^2 + Gamma/2 P^2 + Lambda P,

which is that of WebVM up to a constant, with K = 2 k_A, Gamma = 2 k_P and
Lambda = -Gamma P0. The two codes share no code: SAMoS triangulates with CGAL.
"""

import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.dont_write_bytecode = True
os.environ.setdefault("OMP_NUM_THREADS", "1")

import numpy as np  # noqa: E402

CASES = [
    # kind, cells, seed, p0, steps
    ("plain", 64, 1, 3.6, 1000),
    ("plain", 256, 2, 3.9, 500),
    ("soft", 100, 3, 3.7, 500),
    ("average", 256, 4, 3.6, 40000),
    ("average", 256, 5, 3.9, 40000),
    ("average", 256, 6, 4.1, 40000),
]


def column(cells, name):
    return np.array([cell[name] for cell in cells])


def simulate(case, folder):
    """The same start in SAMoS. Returns what is needed to compare."""
    import samos

    kind = "average" if case["Dr"] > 0 else "steps"
    (lx, ly), A0, start, K = case["box"], case["A0"], case["start"], 2*case["k"]
    lam = -K*case["p0"]*np.sqrt(A0)
    config = samos.Configuration(box=(lx, ly, 10.0), periodic=True)
    config.add_particles(column(start, "r"), n=column(start, "n"), normal=[0, 0, 1.0], A0=A0, boundary=False)
    path = os.path.join(folder, "start.json")
    config.write(path)
    system = samos.System(path, messenger=samos.Messenger(os.path.join(folder, "messages.txt")))
    near = samos.NeighbourList(system, rcut=1.4*np.sqrt(A0), pad=0.3*np.sqrt(A0), triangulation=True)
    plane = samos.Constrainer(system)
    plane.add("plane")
    potential = samos.Potential(system)
    potential.add_pair("vp", near, K=K, gamma=K, params={"lambda": lam}, compute_stress=True)
    if case["strength"] > 0:
        potential.add_pair("soft", near, k=case["strength"], a=case["range"])
    potential.add_external("self_propulsion", alpha=case["push"])

    def look():
        system.update_mesh()
        system.reset_forces()
        potential.compute()
        mesh = system.mesh
        return {"r": np.array(system.positions)[:, :2], "force": np.array(system.forces)[:, :2], "area": np.array(mesh.areas),
                "perimeter": np.array(mesh.perimeters),
                "stress": np.array([[p.stress[0, 0], p.stress[0, 1], p.stress[1, 1]] for p in (system[i] for i in range(len(system)))])}

    result = {"start": look()}
    energy = potential.pair_energy("vp") + 0.5*K*len(start)*case["p0"]**2*A0
    result["energy"] = energy + (potential.pair_energy("soft") if case["strength"] > 0 else 0.0)
    integrators = samos.IntegratorManager(system, plane, potential=potential, nlist=near)
    integrators.set_dt(case["dt"])
    integrators.add("brownian_pos", seed=1, mu=1.0)
    if kind == "average":
        integrators.add("brownian_align", seed=2, nu=2*case["Dr"])     # the angle spreads with <angle^2> = nu t in SAMoS
    run = samos.Simulation(system, integrators, plane, potential=potential, nlist=near)
    if kind == "average":                              # run(n) makes n + 1 steps
        shape, steps = [], case["steps"]
        for done in range(0, steps, 100):
            run.run(99, verbose=False)
            if 2*done >= steps:
                shape.append(np.mean(system.mesh.perimeters/np.sqrt(system.mesh.areas)))
        result["shape"] = float(np.mean(shape))
    else:
        run.run(case["steps"] - 1, verbose=False)
        result["end"] = look()
    return result


def compare(index):
    kind, cells, seed, p0, steps = CASES[index]
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "case.json")
        subprocess.run([sys.argv[2], kind, str(cells), str(seed), str(p0), str(steps), path], check=True)
        with open(path) as file:
            case = json.load(file)
        theirs = simulate(case, folder)
    title, bad, lines = f"{kind}, {cells} cells, p0 = {p0}, {steps} steps", 0, []

    def report(what, difference, limit):
        nonlocal bad
        bad += not difference <= limit
        lines.append(f"  {'ok    ' if difference <= limit else 'FAILED'} {what:<34} {difference:.2g}   (limit {limit:g})")

    report("energy, relative", abs(theirs["energy"]/case["energy"] - 1.0), 1e-12)
    box = np.array(case["box"])
    for when, limit in (("start", 1e-10), ("end", 1e-7)):
        if when not in theirs:
            continue
        for name in ("r", "area", "perimeter", "force", "stress"):
            if name == "stress" and case["strength"] > 0:
                continue                               # SAMoS leaves the repulsion out of the stress
            d = theirs[when][name] - column(case[when], name)
            if name == "r":
                d -= box*np.rint(d/box)
            report(f"{when}: {name}", float(np.abs(d).max()), limit)
    if "shape" in theirs:
        lines.append(f"         mean shape index: WebVM {case['shape']:.4f}, SAMoS {theirs['shape']:.4f}")
        report("mean shape index", abs(case["shape"] - theirs["shape"]), 0.005)
    else:
        lines.append(f"         {case['flips']} exchanges of neighbours on the way")
    print("\n".join([title, *lines]), flush=True)
    return bad


def main():
    if len(sys.argv) == 4:                             # one case, in a process of its own
        sys.path.insert(0, sys.argv[1])
        sys.exit(1 if compare(int(sys.argv[3])) else 0)
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    def one(index):
        return subprocess.run([sys.executable, __file__, *sys.argv[1:], str(index)], capture_output=True, text=True)

    failed = 0
    with ThreadPoolExecutor(max_workers=6) as pool:
        for done in pool.map(one, range(len(CASES))):
            print(done.stdout, end="")
            if done.returncode != 0:
                failed += 1
                print("\n".join(done.stderr.strip().split("\n")[-6:]))
    print("SAMoS and WebVM agree" if not failed else f"{failed} cases differ")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

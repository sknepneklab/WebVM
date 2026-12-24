#!/usr/bin/env python3
"""Compare WebVM with AJM on the same tissues.

WebVM makes a tissue and writes it out with its own forces, areas, perimeters
and stresses, and its state after a number of time steps. AJM then reads the
same tissue and does the same calculation. AJM is only imported, never changed.

usage: compare_with_ajm.py <folder with ajm.so> <path of export_case>

The energy here has no factors 1/2, so AJM gets kappa = 2 k_area,
gamma = 2 k_perimeter and lambda = gamma P0. The two codes spread the push of a
self-propelled cell differently over its vertices, but on a honeycomb the
result is the same, with v0 in AJM half the force per cell here.
"""

import json
import math
import os
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True


def ajm_input(case):
    outline = set()
    neighbours = [set() for _ in case["r"]]
    for f in case["faces"]:
        vs = f["vertices"]
        for k, v in enumerate(vs):
            w = vs[(k + 1) % len(vs)]
            neighbours[v].add(w)
            neighbours[w].add(v)
            if f["outer"]:
                outline.add(v)
    mesh = {
        "vertices": [
            {"id": i, "r": r, "type": "regular", "constraint": "none", "boundary": i in outline, "erased": False,
             "coordination": len(neighbours[i]), "neighbours": sorted(neighbours[i])}
            for i, r in enumerate(case["r"])],
        "faces": [
            {"id": i, "vertices": f["vertices"], "nsides": len(f["vertices"]), "outer": f["outer"], "type": "regular",
             "n": f["n"], "A0": 0.0 if f["outer"] else case["A0"], "P0": 0.0 if f["outer"] else case["p0"] * math.sqrt(case["A0"])}
            for i, f in enumerate(case["faces"])],
    }
    if case["box"][0] > 0:
        mesh["box"] = {"periodic": True, "lx": case["box"][0], "ly": case["box"][1]}
    return {"mesh": mesh}


def compare(ajm, export_case, kind, cells, seed, flips, steps, folder):
    path = os.path.join(folder, f"{kind}_{cells}_{seed}_{flips}.json")
    subprocess.run([export_case, kind, str(cells), str(seed), str(flips), str(steps), "ajm", path], check=True)
    with open(path) as f:
        case = json.load(f)
    start = path.replace(".json", "_ajm.json")
    with open(start, "w") as f:
        json.dump(ajm_input(case), f)

    tissue = ajm.Tissue()
    system = ajm.System(tissue)
    system.read_input(start)
    force = ajm.Force(system)
    gamma = 2 * case["k_perimeter"]
    force.add("area")
    force.add("perimeter")
    force.set_flag("area", "use_cell_type")
    force.set_flag("perimeter", "use_cell_type")
    force.set_params("area", "regular", {"kappa": 2 * case["k_area"]})
    force.set_params("perimeter", "regular", {"gamma": gamma, "lambda": gamma * case["p0"] * math.sqrt(case["A0"])})

    if case["push"] > 0:
        force.add("self-propulsion")
        force.set_flag("self-propulsion", "use_cell_type")
        force.set_params("self-propulsion", "regular", {"v0": case["push"] / 2})

    def distance(a, b):
        d = [a.x - b[0], a.y - b[1]]
        for i in (0, 1):
            if case["box"][i] > 0:
                d[i] -= case["box"][i] * round(d[i] / case["box"][i])
        return math.hypot(*d)

    force.compute()
    result = {
        "force": max(math.hypot(v.force().x - f[0], v.force().y - f[1]) for v, f in zip(tissue.vertices(), case["force"])),
        "area": max(abs(tissue.cell_area(i) - f["area"]) for i, f in enumerate(case["faces"]) if not f["outer"]),
        "perimeter": max(abs(tissue.cell_perim(i) - f["perim"]) for i, f in enumerate(case["faces"]) if not f["outer"]),
    }

    integrate = ajm.Integrate(system, force, 1)
    integrate.add("brownian")
    integrate.set_params("brownian", {"gamma": 1.0, "T": 0.0})
    integrate.set_dt(case["dt"])
    topology = ajm.Topology(system, force, 1)
    topology.set_flag("random_rosette_split")
    topology.set_params({"min_edge_len": case["min_length"], "new_edge_len": case["new_length"]})
    simulation = ajm.Simulation(system, integrate, force, topology)
    simulation.print_freq = 0
    if flips:
        simulation.run(steps, topological_change=True, T1=True)
    else:
        simulation.run(steps, topological_change=False)
    result["position after %d steps" % steps] = max(distance(v.r, r) for v, r in zip(tissue.vertices(), case["r_end"]))
    result["area at the end"] = max(abs(tissue.cell_area(i) - f["area"])
                                    for i, f in enumerate(case["faces_end"]) if not f["outer"])
    result["flips"] = case["t1"]
    return result


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.path.insert(0, sys.argv[1])
    import ajm

    worst = 0.0
    with tempfile.TemporaryDirectory() as folder:
        for kind, cells, seed, flips, steps in [
                ("periodic", 100, 1, 0, 100), ("periodic", 100, 2, 1, 1000), ("periodic", 300, 3, 1, 1000),
                ("honeycomb", 100, 1, 0, 200), ("open", 100, 1, 0, 60), ("open", 300, 1, 0, 40)]:
            result = compare(ajm, sys.argv[2], kind, cells, seed, flips, steps, folder)
            count = result.pop("flips")
            print(f"{kind}, {cells} cells, {count} flips: " + ", ".join(f"{k} {v:.1e}" for k, v in result.items()))
            worst = max(worst, *result.values())
    print(f"largest difference {worst:.1e}")
    sys.exit(0 if worst < 1e-8 else 1)


if __name__ == "__main__":
    main()

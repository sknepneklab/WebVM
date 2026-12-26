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

The statistics of links between neighbours are compared with AJMAnalysis,
which has to be importable (it is in AJM's folder analysis/AJMAnalysis).
"""

import json
import math
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.dont_write_bytecode = True


ACTIVE, PASSIVE = "active", "regular"


def ajm_input(case, end=False):
    """The tissue in AJM's format, at the start or at the end of the run."""
    where, faces = (case["r_end"], case["faces_end"]) if end else (case["r"], case["faces"])
    outline = set()
    neighbours = [set() for _ in where]
    for f in faces:
        vs = f["vertices"]
        for k, v in enumerate(vs):
            w = vs[(k + 1) % len(vs)]
            neighbours[v].add(w)
            neighbours[w].add(v)
            if f["outer"]:
                outline.add(v)
    mesh = {
        "vertices": [
            {"id": i, "r": r, "type": "regular", "constraint": "fixed" if case["held"] and i in outline else "none",
             "boundary": i in outline, "erased": False,
             "coordination": len(neighbours[i]), "neighbours": sorted(neighbours[i])}
            for i, r in enumerate(where)],
        "faces": [
            {"id": i, "original_id": i, "vertices": f["vertices"], "nsides": len(f["vertices"]), "outer": f["outer"],
             "type": ACTIVE if f["type"] else PASSIVE,
             "n": f["n"], "A0": 0.0 if f["outer"] else case["A0"], "P0": 0.0 if f["outer"] else case["p0"] * math.sqrt(case["A0"])}
            for i, f in enumerate(faces)],
    }
    if case["box"][0] > 0:
        mesh["box"] = {"periodic": True, "lx": case["box"][0], "ly": case["box"][1]}
    return {"mesh": mesh, "system": {"time": case["links"]["time"] if end else 0.0}}


def sides(tissue):
    """AJM's half-edges by the ids of the two vertices."""
    return {(he.vfrom().id, he.vto().id): he for he in tissue.halfedges()}


def centroid(face, box=None):
    """Centre of a cell for AJMAnalysis.

    It takes the mean of the vertices. AJM itself and WebVM take the centroid,
    which does not jump when a short junction appears.
    """
    from AJMAnalysis.utils.HalfEdge.Vec import Vec
    first = he = face.he
    points = []
    while True:
        points.append((he.vfrom.r - first.vfrom.r).r)
        he = he.next
        if he.idx == first.idx:
            break
    area = x = y = 0.0
    for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
        c = ax * by - ay * bx
        area += c
        x += c * (ax + bx)
        y += c * (ay + by)
    return Vec((first.vfrom.r + Vec([x / (3 * area), y / (3 * area)])).r, box)


def compare_links(case, folder):
    """The statistics of links between neighbours, against AJMAnalysis."""
    import numpy as np
    from AJMAnalysis.Graner import MTensor, TTensor, VTensor
    from AJMAnalysis.utils.HalfEdge.Face import Face
    Face.rc = centroid                              # only in this process
    first, last = os.path.join(folder, "first.json"), os.path.join(folder, "last.json")
    for path, end in ((first, False), (last, True)):
        with open(path, "w") as f:
            json.dump(ajm_input(case, end), f)
    texture, topology, rates = MTensor(last), TTensor(first, last), VTensor(first, last)
    matrix = lambda t: np.array([[t[0], t[1]], [t[1], t[2]]])
    worst = dict.fromkeys(["texture", "changed links", "total rate", "rotation", "rearrangement rate", "strain"], 0.0)
    before = MTensor(first)
    flat = case["links"]["cell_area"] / math.sqrt(3)
    for c in case["links"]["cells"]:
        i = c["id"]
        inverse = np.linalg.inv(before.M.T[i])
        values, vectors = np.linalg.eigh(texture.M.T[i])
        expected = {
            "texture": (texture.M.T[i], matrix(c["M"])),
            "changed links": (topology.T.T[i], matrix(c["T"])),
            "total rate": (rates.V.T[i], matrix(c["V"])),
            "rotation": (rates.Omega.T[i], np.array([[0, c["rotation"]], [-c["rotation"], 0]])),
            # AJM's formula, but with the texture before the change, as for the total rate
            "rearrangement rate": (-0.25 * (inverse @ topology.T.T[i] + topology.T.T[i] @ inverse), matrix(c["P"])),
            "strain": (0.5 * vectors @ np.diag(np.log(values / flat)) @ vectors.T, matrix(c["U"])),
        }
        for name, (a, b) in expected.items():
            worst[name] = max(worst[name], float(np.abs(a - b).max()))
    return worst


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
    wet = case.get("wet")
    kind = kind.replace("wet-", "")
    active = kind.startswith("streak")
    types = [PASSIVE, ACTIVE] if active else [PASSIVE]
    force.add("area")
    force.add("perimeter")
    force.set_flag("area", "use_cell_type")
    force.set_flag("perimeter", "use_cell_type")
    for name in types:
        force.set_params("area", name, {"kappa": 2 * case["k_area"]})
        force.set_params("perimeter", name, {"gamma": gamma, "lambda": gamma * case["p0"] * math.sqrt(case["A0"])})
    if active:
        force.add("lin")
        force.set_flag("lin", "use_cell_type")
        if kind != "streak-shape":
            force.set_flag("lin", "use_myosin_only" if kind == "streak" else "use_myosin_shape")
        force.set_params("lin", PASSIVE, {"zeta": 0.0})
        force.set_params("lin", ACTIVE, {"zeta": case["zeta"]})
        side = sides(tissue)
        for f in case["faces"]:
            for k, v in enumerate(f["vertices"]):
                side[v, f["vertices"][(k + 1) % len(f["vertices"])]].property().myo = f["myosin"][k]

    if case["push"] > 0:
        force.add("self-propulsion")
        force.set_flag("self-propulsion", "use_cell_type")
        force.set_params("self-propulsion", "regular", {"v0": case["push"] / 2})

    def distance(a, b):
        d = [a.x - b[0], a.y - b[1]]
        if case["box"][0] > 0:
            row = round(d[1] / case["box"][1])
            d[1] -= row * case["box"][1]
            d[0] -= row * case["box"][1] * case.get("strain", 0.0)
            d[0] -= case["box"][0] * round(d[0] / case["box"][0])
        return math.hypot(*d)

    force.compute()
    result = {
        "area": max(abs(tissue.cell_area(i) - f["area"]) for i, f in enumerate(case["faces"]) if not f["outer"]),
        "perimeter": max(abs(tissue.cell_perim(i) - f["perim"]) for i, f in enumerate(case["faces"]) if not f["outer"]),
    }

    if not active:
        # Called on its own, AJM's compute() uses the cell tensors of the last step, and before the first one there are
        # none. With active stress the forces are therefore compared only through the positions.
        result["force"] = max(math.hypot(v.force().x - f[0], v.force().y - f[1]) for v, f in zip(tissue.vertices(), case["force"]))

    integrate = ajm.Integrate(system, force, 1)
    if wet:
        integrate.add("rel_velocity_wet")
        integrate.set_params("rel_velocity_wet", {"gamma": 0.0, "T": 0.0, "solver_tolerance": 1e-12})
        integrate.set_string_params("rel_velocity_wet", {"solver": "direct", "stress_model": "rayleigh"})
        for k, name in enumerate(types):
            integrate.set_type_params("rel_velocity_wet", name, {
                "zeta_cell": wet["contact"][k], "zeta_vertex": wet["side"][k], "eta_shape": wet["shape"][k]})
    else:
        integrate.add("brownian")
        integrate.set_params("brownian", {"gamma": 1.0, "T": 0.0})
    integrate.set_dt(case["dt"])
    if active:
        integrate.add("q_myosin")
        integrate.set_params("q_myosin", {"m0": case["m0"], "tau_m": case["tau"], "n_cells": case["shells"]})
        for flag in ("average_stress", "delay_myo") + (("full_stress",) if wet else ()):
            integrate.set_flag("q_myosin", flag)
        integrate.set_string_params("q_myosin", {"cell_type": ACTIVE})
    topology = ajm.Topology(system, force, 1)
    if active:
        topology.set_params({"myosin": case["m0"]})
        topology.set_flag("stress_based_myo")
        topology.set_string_params({"myosin_for_cell_type": ACTIVE, "myosin_stress": "full" if wet else "mechanical"})
    topology.set_flag("random_rosette_split")
    topology.set_params({"min_edge_len": case["min_length"], "new_edge_len": case["new_length"]})
    simulation = ajm.Simulation(system, integrate, force, topology)
    simulation.print_freq = 0
    if "rate" in case and wet:
        integrate.set_affine_vel("rel_velocity_wet", case["rate"])
        simulation.run(1, topological_change=False)
    elif "rate" in case:
        for _ in range(steps):
            tissue.transform(1.0, case["rate"] * case["dt"], 0.0, 1.0)
            simulation.run(1, topological_change=bool(flips), T1=bool(flips))
    elif flips:
        simulation.run(steps, topological_change=True, T1=True)
    else:
        simulation.run(steps, topological_change=False)
    result["position after %d steps" % steps] = max(distance(v.r, r) for v, r in zip(tissue.vertices(), case["r_end"]))
    result["area at the end"] = max(abs(tissue.cell_area(i) - f["area"])
                                    for i, f in enumerate(case["faces_end"]) if not f["outer"])
    if active:
        side = sides(tissue)
        result["myosin at the end"] = max(
            abs(side[v, f["vertices"][(k + 1) % len(f["vertices"])]].property().myo - f["myosin"][k])
            for f in case["faces_end"] if not f["outer"] for k, v in enumerate(f["vertices"]))
    if wet:
        now = integrate.reevaluate_stress("rel_velocity_wet")
        full = dict(zip(now["stress_cell_ids"], now["cell_stress_dis"]))
        size = max(abs(x) for t in full.values() for x in t)
        result["viscous stress (relative)"] = max(
            abs(a - b) / size for i, (xx, xy, yx, yy) in full.items()
            for a, b in zip((xx, 0.5 * (xy + yx), yy), case["faces_end"][i]["viscous"]))
    if (flips and "rate" not in case) or active:
        result.update(compare_links(case, folder))
    result["flips"] = case["t1"]
    return result


# Without flips, junctions shrink through zero length after a while and rounding errors then grow quickly.
# Those runs have to be short.
CASES = [
    ("periodic", 100, 1, 0, 100), ("periodic", 100, 2, 1, 1000), ("periodic", 300, 3, 1, 1000),
    ("honeycomb", 100, 1, 0, 200), ("open", 100, 1, 0, 60), ("open", 300, 1, 0, 40),
    ("streak", 300, 1, 0, 5), ("streak", 500, 2, 1, 1000), ("streak-shape", 300, 3, 1, 1000),
    ("streak-both", 300, 4, 1, 1000), ("wet-periodic", 200, 5, 1, 1000), ("wet-open", 200, 6, 0, 50),
    ("wet-streak", 300, 7, 1, 1000), ("wet-streak-both", 500, 8, 1, 1000),
    ("shear", 100, 9, 0, 40), ("shear", 200, 10, 1, 1000), ("wet-shear", 200, 11, 0, 1)]


def one_case(number):
    """Do one comparison and print the result as the last line."""
    sys.path.insert(0, sys.argv[1])
    import ajm
    with tempfile.TemporaryDirectory() as folder:
        print(json.dumps(compare(ajm, sys.argv[2], *CASES[number], folder)))


def main():
    if len(sys.argv) == 4:
        return one_case(int(sys.argv[3]))
    if len(sys.argv) != 3:
        sys.exit(__doc__)

    def start(number):
        done = subprocess.run([sys.executable, __file__, *sys.argv[1:], str(number)], capture_output=True, text=True)
        if done.returncode:
            sys.exit(f"{CASES[number]} failed:\n{done.stdout}{done.stderr}")
        return json.loads(done.stdout.splitlines()[-1])

    worst = 0.0
    with ThreadPoolExecutor(max_workers=int(os.environ.get("JOBS", 6))) as pool:
        for (kind, cells, *_), result in zip(CASES, pool.map(start, range(len(CASES)))):
            count = result.pop("flips")
            print(f"{kind}, {cells} cells, {count} flips: " + ", ".join(f"{k} {v:.1e}" for k, v in result.items()))
            worst = max(worst, *result.values())
    print(f"largest difference {worst:.1e}")
    sys.exit(0 if worst < 1e-8 else 1)


if __name__ == "__main__":
    main()

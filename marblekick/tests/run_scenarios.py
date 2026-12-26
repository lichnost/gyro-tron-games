#!/usr/bin/env python
"""Run the marblekick scenario suite through the toolkit's emulator.

    python tests/run_scenarios.py [scenario ...] [--update-golden]

Each numbered scenario under tests/scenarios/ runs in its own directory under
build/qa-scenarios/<name>/: the header lines (`target`, `seed`, `title`, `fixture`,
`define`) are the runner's, every other line is an emu script step handed to
tools/emu/emu.py verbatim, one per line. `shot <name>.png` pictures are compared byte
for byte against tests/scenarios/goldens/<name>.png (the emulator is deterministic;
the seed pins the run). `fixture <file>` copies tests/fixtures/<file> over the game's
save store (build/emu/<game>/save.txt) before the run starts - the committed-bytes
side of the save contract; such a scenario runs without --fresh, every other one
forgets the saves first. `define <NAME>` builds a separately named library with that
preprocessor symbol (the telemetry/autoplay builds; nothing that ships).
"""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = "marblekick"


def find_root():
    d = HERE
    for _ in range(6):
        if os.path.isfile(os.path.join(d, "tools", "emu", "emu.py")):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            break
        d = parent
    return os.environ.get("GYROTRON_ROOT") or os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))


def find_project():
    """Where the emulator keeps build/emu (its saves live beside the project, gyrotron.toml).
    The walk must reach the repository root even when this file runs from a firmware clone's
    junction (build/<clone>/sdk/games/<id>/tests) - eight directory levels up."""
    d = HERE
    for _ in range(10):
        if os.path.isfile(os.path.join(d, "gyrotron.toml")):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            break
        d = parent
    return find_root()


def run(scenario_path, root, update_golden):
    name = os.path.splitext(os.path.basename(scenario_path))[0]
    work = os.path.join(root, "build", "qa-scenarios", name)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)

    steps, seed, fixture, defines = [], "1", None, []
    for line in open(scenario_path, encoding="utf-8"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        head, _, rest = line.partition(" ")
        if head == "target" or head == "title":
            continue
        if head == "seed":
            seed = rest
        elif head == "fixture":
            fixture = rest
        elif head == "define":
            defines.append(rest)
        else:
            steps.append(line)

    out_dir = os.path.join(find_project(), "build", "emu", GAME)
    if fixture:
        # the save store is the game's own NVS image: the fixture replaces it wholesale
        shutil.copyfile(os.path.join(HERE, "fixtures", fixture), os.path.join(out_dir, "save.txt"))
    else:
        try:
            os.remove(os.path.join(out_dir, "save.txt"))
        except OSError:
            pass

    script = "; ".join(steps)
    cmd = [sys.executable, os.path.join(root, "tools", "emu", "emu.py"), "shot", GAME, script,
           "--seed", seed, "--out", os.path.join(work, "shots")]
    for d in defines:
        cmd += ["--define", d]
    env = dict(os.environ, GYROTRON_ROOT=root, PYTHONIOENCODING="utf-8")
    r = subprocess.run(cmd, cwd=root, capture_output=True, text=True, encoding="utf-8",
                       errors="replace", timeout=1800, env=env)
    log = (r.stdout or "") + (r.stderr or "")
    ok = r.returncode == 0
    print(f"--- {name}: {'PASS' if ok else 'FAIL'}")
    if not ok:
        print("\n".join(log.splitlines()[-25:]))

    golden_dir = os.path.join(HERE, "scenarios", "goldens")
    os.makedirs(golden_dir, exist_ok=True)
    shots_dir = os.path.join(work, "shots")
    for shot in sorted(os.listdir(shots_dir)) if os.path.isdir(shots_dir) else []:
        if not shot.endswith(".png"):
            continue
        shot_path = os.path.join(work, "shots", shot)
        golden = os.path.join(golden_dir, shot)
        if update_golden or not os.path.exists(golden):
            shutil.copyfile(shot_path, golden)
            print(f"    golden {'updated' if os.path.exists(golden) else 'written'}: {shot}")
        else:
            import numpy as np
            from PIL import Image
            a, b = (np.asarray(Image.open(p).convert("RGB"), dtype=np.int16)
                    for p in (shot_path, golden))
            bad = int((np.abs(a - b).max(axis=2) > 0).sum())
            print(f"    {shot}: {'match' if bad == 0 else f'{bad} px differ'}")
            if bad:
                ok = False
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("scenarios", nargs="*", help="scenario names (default: every numbered one)")
    ap.add_argument("--update-golden", action="store_true", help="re-baseline the goldens")
    a = ap.parse_args()
    root = find_root()
    scenario_dir = os.path.join(HERE, "scenarios")
    names = a.scenarios or sorted(f for f in os.listdir(scenario_dir)
                                  if f[0].isdigit() and f.endswith(".txt"))
    passed = 0
    for n in names:
        path = n if os.path.isabs(n) or os.path.exists(n) else os.path.join(scenario_dir, n)
        if os.path.isdir(path) or not os.path.exists(path):
            print(f"--- {n}: no such scenario")
            continue
        ok = run(path, root, a.update_golden)
        if not ok and not a.update_golden:
            print("    retrying once (a first-run read has been seen to flake on Windows)")
            ok = run(path, root, a.update_golden)
        passed += ok
    total = len(names)
    print(f"\n{passed}/{total} scenarios passed")
    return 0 if passed == total else 1


if __name__ == "__main__":
    sys.exit(main())

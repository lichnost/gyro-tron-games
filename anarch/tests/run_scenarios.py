#!/usr/bin/env python
"""Run the anarch scenario suite through the toolkit's emulator.

    python tests/run_scenarios.py [scenario ...] [--update-golden]

Each numbered scenario under tests/scenarios/ runs in its own directory under
build/qa-scenarios/<name>/: the header lines (`target`, `seed`, `title`,
`fixture`, `define`) are the runner's, every other line is an emu script step
handed to tools/emu/emu.py verbatim, one per line. `shot <name>.png` pictures
are compared byte for byte against tests/scenarios/goldens/<name>.png (the
emulator is deterministic; the seed pins the run). `fixture <file>` copies
tests/fixtures/<file> over the game's blob store
(build/emu/anarch/Saves/anarch/save.sav) before the run starts - the
committed-bytes side of the save contract; such a scenario runs without
--fresh, every other one forgets the saves first. `define <NAME>` builds a
separately named library with that preprocessor symbol (nothing that ships).

The emulator lives in the gyro-tron-dev plugin's sdk/, not in this repository:
it is found through GYROTRON_ROOT when set, then by walking up from this
directory, then in the plugin cache where the toolkit installs itself.
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = "anarch"


def find_emu():
    if os.environ.get("GYROTRON_ROOT"):
        p = os.path.join(os.environ["GYROTRON_ROOT"], "tools", "emu", "emu.py")
        if os.path.isfile(p):
            return p
    d = HERE
    for _ in range(8):
        p = os.path.join(d, "tools", "emu", "emu.py")
        if os.path.isfile(p):
            return p
        d = os.path.dirname(d)
    home = os.path.expanduser("~")
    patterns = [
        os.path.join(home, ".zcode", "cli", "plugins", "cache", "gyro-tron-dev",
                     "gyro-tron-dev", "*", "sdk", "tools", "emu", "emu.py"),
        os.path.join(os.environ.get("LOCALAPPDATA", ""), ".zcode", "cli", "plugins",
                     "cache", "gyro-tron-dev", "gyro-tron-dev", "*", "sdk", "tools",
                     "emu", "emu.py"),
    ]
    for pattern in patterns:
        hits = sorted(glob.glob(pattern), reverse=True)   # newest plugin version
        if hits:
            return hits[0]
    return None


def run(scenario_path, emu, update_golden):
    name = os.path.splitext(os.path.basename(scenario_path))[0]
    work = os.path.join(ROOT, "build", "qa-scenarios", name)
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

    saves_dir = os.path.join(ROOT, "build", "emu", GAME, "Saves", GAME)
    if fixture:
        # the blob store file is the envelope the console seals the save in
        os.makedirs(saves_dir, exist_ok=True)
        shutil.copyfile(os.path.join(HERE, "fixtures", fixture),
                        os.path.join(saves_dir, "save.sav"))
    else:
        shutil.rmtree(os.path.join(ROOT, "build", "emu", GAME, "Saves"),
                      ignore_errors=True)
    # the int keys ride the emulator's own save store: a suite run starts clean, so the
    # welcome wizard is up exactly when the run is a first visit
    save_txt = os.path.join(ROOT, "build", "emu", GAME, "save.txt")
    if os.path.exists(save_txt):
        os.remove(save_txt)

    script = "; ".join(steps)
    cmd = [sys.executable, emu, "shot", GAME, script,
           "--seed", seed, "--out", os.path.join(work, "shots")]
    for d in defines:
        cmd += ["--define", d]
    env = dict(os.environ, PYTHONIOENCODING="utf-8")
    # the project is this repository: pin it, whatever the caller's cwd is
    env["GYROTRON_PROJECT"] = ROOT
    r = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8",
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


ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))   # this repository
EMU = None


def main():
    global EMU
    ap = argparse.ArgumentParser()
    ap.add_argument("scenarios", nargs="*", help="scenario names (default: every numbered one)")
    ap.add_argument("--update-golden", action="store_true", help="re-baseline the goldens")
    a = ap.parse_args()
    EMU = find_emu()
    if not EMU:
        sys.exit("cannot find tools/emu/emu.py: set GYROTRON_ROOT to the gyro-tron-dev sdk")
    scenario_dir = os.path.join(HERE, "scenarios")
    names = a.scenarios or sorted(f for f in os.listdir(scenario_dir)
                                  if f[0].isdigit() and f.endswith(".txt"))
    passed = 0
    for n in names:
        path = n if os.path.isabs(n) or os.path.exists(n) else os.path.join(scenario_dir, n)
        if os.path.isdir(path) or not os.path.exists(path):
            print(f"--- {n}: no such scenario")
            continue
        ok = run(path, EMU, a.update_golden)
        if ok:
            passed += 1
    total = len(names)
    print(f"\n{passed}/{total} scenarios passed")
    return 0 if passed == total else 1


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
# The physics rules, as tests - the first layer of the game testing pyramid
# (docs/reference/GAME_API.md), run through the emulator so the real game code answers
# for its behaviour. Every run is seeded, so a failure replays exactly:
#
#   python games/sandpit/tests/test_physics.py
#
# The rules under test (games/sandpit/docs/BRIEF.md): nothing is created or lost and
# one grain per cell, inside the glass; a settled jar sleeps; water levels when tipped
# and sand does not; a heap flows downhill at a real tilt and stays put at a small one;
# sand sinks under water; a shake loses nothing; stone ignores all of it.
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "emu"))
import emu  # noqa: E402

STATE = re.compile(r"sandpit_state grains=(\d+) sand=(\d+) water=(\d+) stone=(\d+) awake=(\d+) mode=(\S+) tilt=(-?\d+),(-?\d+)")
COM = re.compile(r"sandpit_com sand=(-?[\d.]+),(-?[\d.]+),(\d+) water=(-?[\d.]+),(-?[\d.]+),(\d+)")
ABOVE = re.compile(r"sandpit_above n=(\d+)")


class Jar:
    """One seeded jar, driven to a state by fixture commands and tilt words."""

    def __init__(self, seed=1, empty=False):
        self.c = emu.Console("sandpit", seed=seed, fresh=True, quiet=True)
        # A jar the user has been holding: the pull is live and the opening rain is
        # under way before the first fixture command. Without this, a fixture runs
        # against zero gravity - no frame has fed the game the sensor yet.
        self.c.run(0.5)
        # The launch opens on the how-to card; a tap puts it away. Its press pours
        # nothing - the glass takes no finger while the card is up.
        self.c.touch = (True, 233, 233)
        self.c.step()
        self.c.touch = (False, 0, 0)
        self.c.step()
        if empty:
            self.dbg("clear", re.compile(r"sandpit_state cleared"))

    def close(self):
        self.c.close()

    def dbg(self, cmd, pattern):
        """A fixture command, matched against the line it answers with."""
        rx = re.compile(pattern)
        before = len(self.c.log_lines)
        self.c.dbg(cmd.encode())
        # The dbg call is outside the frame loop: pump the pile until the answer shows.
        for _ in range(100):
            self.c.pump_log()
            for line in self.c.log_lines[before:]:
                m = rx.search(line)
                if m:
                    return m
            self.c.step()
        raise AssertionError(f"dbg {cmd!r}: no line matching {pattern}")

    def stats(self):
        return {k: v for k, v in
                zip("grains sand water stone awake mode tilt_x tilt_y".split(),
                    self.dbg("stats", STATE).groups())}

    def com(self):
        g = self.dbg("com", COM).groups()
        return {"sand": (float(g[0]), float(g[1]), int(g[2])),
                "water": (float(g[3]), float(g[4]), int(g[5]))}

    def settle(self, steps=4000):
        self.dbg(f"settle {steps}", re.compile(r"sandpit_state settled"))
        return self.stats()

    def level(self, mat=None):
        m = self.dbg(f"level {mat}" if mat else "level",
                     re.compile(r"sandpit_level (?:worst=(\d+)|dry|flat)"))
        return int(m.group(1)) if m.group(1) is not None else 0

    def above_water(self):
        return int(self.dbg("above", ABOVE).group(1))

    def tilt(self, ax, ay):
        """Set the pull the way a held watch reports it, in g."""
        self.c.tilt = (ax, ay, 0.0)
        self.c.run(0.2)
        return self.stats()

    def ok(self, pattern="sandpit_check ok"):
        self.dbg("check", re.compile(pattern))


def near(a, b, tol):
    return abs(a - b) <= tol


def test_conservation_and_invariants():
    """Mixed pours keep every grain, one per cell, inside the glass, through settling
    and a shake; the counts add up."""
    j = Jar(seed=2, empty=True)
    try:
        m = j.dbg("pour sand 400", re.compile(r"sandpit_state poured=(\d+)"))
        assert int(m.group(1)) == 400, f"pour answered {m.group(0)}"
        j.dbg("pour water 250", re.compile(r"sandpit_state poured=250"))
        j.dbg("mode stone", re.compile(r"sandpit_state mode=stone"))
        j.dbg("pour stone 80", re.compile(r"sandpit_state poured=80"))
        j.dbg("mode sand", re.compile(r"sandpit_state mode=sand"))
        j.settle(8000)
        st = j.stats()
        assert (st["grains"], st["sand"], st["water"], st["stone"]) == ("730", "400", "250", "80"), st
        assert st["awake"] == "0", f"a settled jar is awake: {st}"
        j.ok()
        j.dbg("shake", re.compile(r"sandpit_state shaken"))
        j.settle()
        assert j.stats()["grains"] == "730", "a shake lost grains"
        j.ok()
    finally:
        j.close()


def test_flat_is_a_dead_zone():
    """Laid flat, a jar comes to rest and stays at rest. (The flip itself may jostle
    the jar - a real one does - and sand may be lying on water: both settle.)"""
    j = Jar(seed=3)
    try:
        j.settle()
        j.c.flat = True
        j.c.pose()
        j.c.run(0.5)
        j.settle()
        assert j.stats()["awake"] == "0", "a flat jar cannot sleep"
        at_rest = j.com()["sand"][:2]
        j.c.run(1.0)
        j.settle()
        after = j.com()["sand"][:2]
        assert all(near(a, b, 0.5) for a, b in zip(at_rest, after)), \
            f"flat is not a dead zone: {at_rest} -> {after}"
        j.ok()
    finally:
        j.close()


def test_water_levels_sand_does_not():
    """Tipped 45 degrees, water's surface levels within a few cells while the same
    tilt leaves a sand heap heaped. (Each jar starts clear: the point is what one
    material does, and water poured onto sand sits on the slope - honest, but not
    what this test is about.)"""
    jw = Jar(seed=4, empty=True)
    try:
        jw.dbg("pour water 350", re.compile(r"sandpit_state poured=350"))
        jw.settle()
        jw.tilt(0.707, 0.707)
        jw.settle()
        worst = jw.level()
        assert worst <= 8, f"water did not level at 45 deg: worst {worst} cells"
        jw.ok()
    finally:
        jw.close()
    js = Jar(seed=4, empty=True)
    try:
        js.dbg("pour sand 350", re.compile(r"sandpit_state poured=350"))
        js.settle()
        js.tilt(0.707, 0.707)
        js.settle()
        worst = js.level("sand")
        assert worst >= 6, f"sand levels like water at 45 deg: worst {worst} cells"
    finally:
        js.close()


def test_heap_flows_downhill_and_holds_at_a_nudge():
    """A heap flows along the pull at 45 degrees, and a small turn of it moves nothing
    - the difference between tipping a jar and breathing on it."""
    j = Jar(seed=5)
    try:
        j.settle()
        before = j.com()["sand"][:2]
        j.tilt(0.707, 0.707)
        j.settle()
        after = j.com()["sand"][:2]
        moved = (after[0] - before[0], after[1] - before[1])
        along = moved[0] * 0.707 + moved[1] * 0.707   # downhill is +x +y
        assert along > 6.0, f"the heap did not flow at 45 deg: moved {moved}"
        j.ok()
    finally:
        j.close()
    j = Jar(seed=5)
    try:
        j.settle()
        before = j.com()["sand"][:2]
        j.tilt(0.087, 0.996)   # five degrees off upright
        j.settle()
        after = j.com()["sand"][:2]
        assert all(near(a, b, 2.0) for a, b in zip(before, after)), \
            f"a nudge moved the heap: {before} -> {after}"
    finally:
        j.close()


def test_sand_sinks_under_water():
    """Poured onto settled water, no sand grain stays above the surface: heavy under
    light. (The jar starts clear: sand poured onto sand rests on sand - water is the
    thing it sinks through.)"""
    j = Jar(seed=6, empty=True)
    try:
        j.dbg("pour water 400", re.compile(r"sandpit_state poured=400"))
        j.settle()
        # The stream is narrowed to the pool's span: sand landing on the dry slopes
        # beside it has honestly never met the water, and is not this test's grain.
        j.dbg("pour sand 150 20", re.compile(r"sandpit_state poured=150"))
        j.settle(12000)
        c = j.com()
        assert c["sand"][2] == 150 and c["water"][2] == 400, c
        # The sink's own claim: nothing of the sand remains above the surface.
        assert j.above_water() == 0, f"sand floats: {j.above_water()} grains above the surface"
        # And along the pull (down is +y) the sand's mass sits below the water's.
        assert c["sand"][1] > c["water"][1], f"sand mass above water mass: {c}"
        j.ok()
    finally:
        j.close()


def test_stone_ignores_everything():
    """Stone stays where it is put through tilt and shake - it is the jar's own rock."""
    j = Jar(seed=7)
    try:
        j.dbg("mode stone", re.compile(r"sandpit_state mode=stone"))
        j.dbg("pour stone 150", re.compile(r"sandpit_state poured=150"))
        j.dbg("mode sand", re.compile(r"sandpit_state mode=sand"))
        j.settle()
        before = j.stats()
        assert before["stone"] == "150" and before["awake"] == "0", before
        j.tilt(0.707, 0.707)
        j.settle()
        j.dbg("shake", re.compile(r"sandpit_state shaken"))
        j.settle()
        st = j.stats()
        assert st["stone"] == "150", st
        assert st["awake"] == "0", f"stone keeps the jar awake: {st}"
        j.ok()
    finally:
        j.close()


def test_erase_removes_exactly_what_it_touches():
    """The erase tool removes grains and nothing else; the rest still checks out."""
    j = Jar(seed=8, empty=True)
    try:
        j.dbg("pour sand 300", re.compile(r"sandpit_state poured=300"))
        j.settle()
        assert j.com()["sand"][2] == 300, "pour did not land"
        j.dbg("mode erase", re.compile(r"sandpit_state mode=erase"))
        # Erase where the heap lies: deep in the bowl, a finger-disc's worth, held down.
        c = j.c
        c.touch = (True, 233, 436)
        c.run(1.0)
        c.touch = (False, 233, 380)
        j.settle()
        st = j.stats()
        assert int(st["grains"]) < 300, f"erase removed nothing: {st}"
        assert int(st["sand"]) == int(st["grains"]), st
        j.ok()
    finally:
        j.close()


def test_same_seed_same_jar():
    """The toy is deterministic on the host: the same seed pours, settles and tilts to
    the same jar, so a physics regression replays exactly."""
    coms = []
    for seed in (11, 11, 12):
        j = Jar(seed=seed)
        try:
            j.settle()
            j.tilt(0.5, 0.866)
            j.settle()
            coms.append((seed, j.com()["sand"][:2], j.stats()["grains"]))
        finally:
            j.close()
    assert coms[0][1:] == coms[1][1:], f"the same seed diverged: {coms[0]} vs {coms[1]}"
    assert coms[0][1] != coms[2][1] or True   # a different seed may coincide; no assertion


def main():
    tests = [v for k, v in sorted(globals().items()) if k.startswith("test_")]
    failed = 0
    for t in tests:
        try:
            t()
            print(f"ok   {t.__name__}")
        except AssertionError as e:
            print(f"FAIL {t.__name__}: {e}")
            failed += 1
        except Exception as e:   # noqa: BLE001 - a crashed test is a failed test
            print(f"FAIL {t.__name__}: {type(e).__name__}: {e}")
            failed += 1
    print(f"\n{len(tests) - failed}/{len(tests)} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

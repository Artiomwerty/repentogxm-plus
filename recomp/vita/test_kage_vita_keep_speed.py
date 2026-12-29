#!/usr/bin/env python3
"""ISAAC_VITA_FULLSPEED_KEEP_SPEED against stock, in the host model.

Builds the real scheduler twice with the release flags and compares the two.
The loads are model inputs; nothing here is a device measurement.
"""
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

VITA = Path(__file__).resolve().parent
RUNTIME = VITA.parent / "runtime"
FLAGS = [
    "-DISAAC_VITA_RUNTIME_SETTINGS=1",
    "-DISAAC_VITA_FULLSPEED_SCHEDULER=1",
    "-DISAAC_VITA_FULLSPEED_SERVICE_RESERVE=1",
    "-DISAAC_VITA_FULLSPEED_EXIT_ZERO_FRAME_SITES=1",
    "-DISAAC_VITA_THEORA_RENDER_PRIORITY=1",
    "-DISAAC_VITA_GL_THREAD_RENDER_ADMISSION=1",
    "-DISAAC_VITA_GL_THREAD_ADMIT_BEHIND=2",
    "-DISAAC_VITA_GL_THREAD_ADMIT_BEHIND_BYTES=65536",
]
KEEP = "-DISAAC_VITA_FULLSPEED_KEEP_SPEED=1"
LINE = re.compile(r"(\w+) update=(\d+) render=(\d+) ups=([\d.]+) "
                  r"fps=([\d.]+) gap=(\d+) secmax=(\d+) disabled=(\d+)")


def compiler() -> str:
    for name in ("cc", "gcc", "clang"):
        if shutil.which(name):
            return name
    raise SystemExit("no host C compiler")


def command(extra: list[str], exe: Path) -> list[str]:
    return [compiler(), "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
            f"-I{RUNTIME}", f"-I{VITA}", *FLAGS, *extra,
            str(RUNTIME / "kage_vita_fullspeed_scheduler.c"),
            str(RUNTIME / "kage_vita_keep_speed_oracle.c"), "-o", str(exe)]


def main() -> None:
    results = []
    with tempfile.TemporaryDirectory() as folder:
        for name, extra in (("stock", []), ("keep", [KEEP])):
            exe = Path(folder) / name
            subprocess.run(command(extra, exe), check=True)
            text = subprocess.run([str(exe)], check=True, text=True,
                                  capture_output=True).stdout
            results.append({
                (m[1], int(m[2]), int(m[3])): (float(m[4]), float(m[5]),
                    int(m[6]), int(m[7]), int(m[8]), m[0])
                for m in LINE.finditer(text)})
        refused = subprocess.run(
            command([KEEP, "-DISAAC_VITA_FULLSPEED_FLOOR_DEBT=1",
                     "-DISAAC_VITA_FULLSPEED_FLOOR_DEBT_CAP_US=8000"],
                    Path(folder) / "refused"), capture_output=True, text=True)
        assert refused.returncode and "keep speed owns" in refused.stderr
    stock, keep = results
    assert len(stock) == len(keep) == 29
    for key, (ups, fps, gap, secmax, disabled, line) in keep.items():
        kind, update, render = key
        assert not disabled, line
        assert secmax <= 31, line          # no burst after a load or stall
        if kind == "steady" and update + render < 33000:
            assert line == stock[key][5], line   # light rooms: stock
        if kind == "lightmenu":
            assert line == stock[key][5], line
        if kind in ("steady", "jitter") and update + render > 33334:
            assert ups > stock[key][0], line
            if update <= 18000:
                assert ups >= 29.4 and fps >= 10.0 and gap <= 3, line
        if kind.startswith("gpu"):         # GPU-bound: never slower, no less drawn
            assert ups > stock[key][0] + 0.5 and fps > stock[key][1], line
            assert ups >= 27.5, line
    before, after = (r[("steady", 12000, 28000)] for r in (stock, keep))
    print(f"Vita keep speed: PASS (29 loads; 12+28 ms room: "
          f"{before[0]:.2f} -> {after[0]:.2f} updates/s, "
          f"{before[1]:.2f} -> {after[1]:.2f} frames/s; light rooms stock)")


if __name__ == "__main__":
    main()

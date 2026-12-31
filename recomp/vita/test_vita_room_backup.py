#!/usr/bin/env python3
"""ISAAC_VITA_ROOM_BACKUP_FAST and _COMPACT against the game's own generated code.

Links the real reset, copy, constructor, move, list and set functions with and
without the wraps, replays the same random doors, rewinds and new floors,
compares every descriptor and checks that nothing is left allocated.

  test_vita_room_backup.py --pe <isaac-ng.exe.unpacked.exe> --generated-dir <dir>
                           [--cc arm-linux-gnueabihf-gcc --run qemu-arm]
"""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

from test_vita_button_icons import relocated_image

RUNTIME = Path(__file__).resolve().parent.parent / "runtime"
FUNCTIONS = ("00010b40 0001ad80 00020480 000c0300 000c3d60 000c36d0 0015ee90 002c4260 "
             "002cc5b0 002da0d0 003062e0 003063a0 00314fc0 00520160 005eacf8").split()
MODELS = ("005eacf8 005eb08e 005ec152 005ec358 0031ede0 00526dd0 00526d80 "
          "0053bdf0 00314340").split()
WRAPS = "002c4260 003063a0 002cc5b0".split()
COMPACT_WRAPS = "0001ad80 002c46a0 002da150 002da780 000c3d60".split()
DEFINES = ["-DGUEST_IMAGE_BASE=0x98000000U", "-DGUEST_GPR_LOCAL=1",
           "-DGUEST_FLAGS_LOCAL=1", "-DGUEST_GPR_FLUSH_MASKED=1",
           "-DGUEST_GENERATED_STACK_GUARD=0"]


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--pe", type=Path, required=True)
    ap.add_argument("--generated-dir", type=Path, required=True)
    ap.add_argument("--cc", default="gcc")
    ap.add_argument("--run", default="")
    ap.add_argument("--games", type=int, default=20)
    ap.add_argument("--doors", type=int, default=25)
    a = ap.parse_args()
    owners = set()
    for source in a.generated_dir.glob("guest_*.c"):
        found = set(re.findall(r"^void sub_([0-9a-f]{8})\(CPU", source.read_text(), re.M))
        if found & set(FUNCTIONS):
            owners.add(source)
    target = (["-m32", "-msse2"] if a.cc == "gcc" else
              ["-mcpu=cortex-a9", "-mfpu=neon", "-mthumb"])
    flags = target + ["-O1", "-w", "-std=gnu11", "-fno-strict-aliasing",
                      "-ffunction-sections", *DEFINES, f"-I{RUNTIME}",
                      f"-I{a.generated_dir}"]
    link = ["-m32", "-no-pie"] if a.cc == "gcc" else ["-static"]
    link.append("-Wl,--gc-sections," + ",".join(f"--wrap=sub_{f}" for f in MODELS))
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        (tmp / "image.bin").write_bytes(relocated_image(a.pe))

        def compile_one(source, name, *extra):
            subprocess.run([a.cc, *flags, *extra, "-c", str(source), "-o", str(tmp / name)], check=True)
            return str(tmp / name)

        game = [compile_one(s, s.stem + ".o") for s in sorted(owners)]
        driver = RUNTIME / "host_vita_room_backup_oracle.c"
        counted = "-DISAAC_VITA_ROOM_BACKUP_ORACLE"
        stock = [compile_one(driver, "stock.o")]
        fast = [compile_one(driver, "fast.o", counted),
                compile_one(RUNTIME / "host_vita_room_backup.c", "wraps.o",
                            counted, "-DISAAC_VITA_ROOM_BACKUP_FAST=1")]
        compact = [fast[0],
                   compile_one(RUNTIME / "host_vita_room_backup.c", "compact.o",
                               counted, "-DISAAC_VITA_ROOM_BACKUP_FAST=1",
                               "-DISAAC_VITA_ROOM_BACKUP_COMPACT=1")]
        subprocess.run([a.cc, *link, *stock, *game, "-lm", "-o", str(tmp / "stock")], check=True)
        subprocess.run([a.cc, *link, "-Wl," + ",".join(f"--wrap=sub_{f}" for f in WRAPS),
                        *fast, *game, "-lm", "-o", str(tmp / "fast")], check=True)
        subprocess.run([a.cc, *link, "-Wl," + ",".join(f"--wrap=sub_{f}" for f in WRAPS + COMPACT_WRAPS),
                        *compact, *game, "-lm", "-o", str(tmp / "compact")], check=True)
        prefix = [a.run] if a.run else []
        for seed in range(1, a.games + 1):
            out, counts = {}, {}
            for name in ("stock", "fast", "compact"):
                r = subprocess.run([*prefix, str(tmp / name), str(tmp / "image.bin"),
                                    str(seed), str(a.doors)], capture_output=True, text=True)
                assert r.returncode == 0, r.stderr
                assert len(r.stdout.splitlines()) >= 2 * a.doors
                out[name] = r.stdout
                counts[name] = [int(v) for v in r.stderr.split("\n")[-2].split()]
            for name in ("fast", "compact"):
                assert out["stock"] == out[name], f"game {seed}: {name} differs"
                fast_reset, slow_reset, fast_copy, slow_copy = counts[name][:4]
                assert fast_reset > 10 * slow_reset > 0 and fast_copy > 10 * slow_copy > 0
            assert counts["compact"][5] < counts["stock"][5] // 2
        print(f"room backup: {a.games} games x {a.doors} doors identical, nothing leaked; last game: " +
              ", ".join(f"{n} {c[4]} allocations {c[5] // 1024} KB" for n, c in counts.items()))


if __name__ == "__main__":
    main()

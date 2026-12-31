#!/usr/bin/env python3
"""ISAAC_VITA_BUTTON_ICONS against the game's own prompt code (004b5460).

  test_vita_button_icons.py --pe <isaac-ng.exe.unpacked.exe> --generated-dir <dir>
                            [--cc arm-linux-gnueabihf-gcc --run qemu-arm]
"""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

RUNTIME = Path(__file__).resolve().parent.parent / "runtime"
BASE = 0x98000000
WRAPS = "0056b080 00005190 000054f0 00005740 00003c00".split()


def relocated_image(pe: Path) -> bytes:
    data = pe.read_bytes()
    header = struct.unpack_from("<I", data, 0x3C)[0]
    count, optional = struct.unpack_from("<H12xH", data, header + 6)
    delta = BASE - struct.unpack_from("<I", data, header + 52)[0]
    image = bytearray(0x900000)
    for i in range(count):
        _, address, size, offset = struct.unpack_from(
            "<4I", data, header + 24 + optional + 40 * i + 8)
        image[address:address + size] = data[offset:offset + size]
    at, size = struct.unpack_from("<2I", data, header + 24 + 96 + 8 * 5)
    end = at + size
    while at < end:
        page, block = struct.unpack_from("<2I", image, at)
        if not block:
            break
        for (entry,) in struct.iter_unpack("<H", image[at + 8:at + block]):
            if entry >> 12 == 3:
                where = page + (entry & 0xFFF)
                value = struct.unpack_from("<I", image, where)[0]
                struct.pack_into("<I", image, where, (value + delta) & 0xFFFFFFFF)
        at += block
    return bytes(image[:0x900000])


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--pe", type=Path, required=True)
    ap.add_argument("--generated-dir", type=Path, required=True)
    ap.add_argument("--cc", default="gcc")
    ap.add_argument("--run", default="")
    a = ap.parse_args()
    owner = [s for s in a.generated_dir.glob("guest_*.c")
             if re.search(r"^void sub_004b5460\(CPU", s.read_text(), re.M)]
    assert len(owner) == 1
    native = a.cc == "gcc"
    flags = ["-m32", "-msse2"] if native else ["-mcpu=cortex-a9", "-mfpu=neon", "-mthumb"]
    link = ["-m32", "-no-pie"] if native else ["-static"]
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        (tmp / "image.bin").write_bytes(relocated_image(a.pe))
        objects = []
        for source in (owner[0], RUNTIME / "host_vita_button_icons.c",
                       RUNTIME / "host_vita_button_icons_oracle.c"):
            objects.append(str(tmp / (source.stem + ".o")))
            subprocess.run(
                [a.cc, *flags, "-O1", "-w", "-std=gnu11", "-fno-strict-aliasing",
                 "-ffunction-sections", f"-DGUEST_IMAGE_BASE={BASE:#x}U",
                 "-DGUEST_GPR_LOCAL=1", "-DGUEST_FLAGS_LOCAL=1",
                 "-DGUEST_GPR_FLUSH_MASKED=1", "-DGUEST_GENERATED_STACK_GUARD=0",
                 "-DISAAC_VITA_BUTTON_ICONS=1", f"-I{RUNTIME}",
                 f"-I{a.generated_dir}", "-c", str(source), "-o", objects[-1]], check=True)
        subprocess.run([a.cc, *link, "-Wl,--gc-sections," + ",".join(f"--wrap=sub_{w}" for w in WRAPS),
                        *objects, "-lm", "-o", str(tmp / "oracle")], check=True)
        prefix = [a.run] if a.run else []
        subprocess.run([*prefix, str(tmp / "oracle"), str(tmp / "image.bin")], check=True)


if __name__ == "__main__":
    main()

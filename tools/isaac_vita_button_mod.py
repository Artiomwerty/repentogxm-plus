#!/usr/bin/env python3
"""Make a mod that shows the game's own Vita button icons.

The port presents the pad as an Xbox controller, so the game draws Xbox
prompts.  gfx/ui/Buttons.png already holds Vita icons, drawn by the `Vita`
animation of gfx/ui/Buttons.anm2.  This tool reads that .anm2 from YOUR copy
of the game and writes a mod in which the Xbox animations use the Vita
frames, index by index.  Nothing of the game is stored in this repository;
do not share the result.

  python tools/isaac_vita_button_mod.py <resources or Buttons.anm2> --out DIR

<resources> is the game's `resources` folder (with `packed/`).  Copy the
written `vita-buttons` folder to ux0:data/isaacr001/mods/.  Like any mod, it
needs a build with Lua, and a run saved without it cannot be continued.
"""
from __future__ import annotations

import argparse
import copy
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import isaac_vita_repack as rp  # noqa: E402

NAME = "gfx/ui/Buttons.anm2"
XBOX = re.compile(r"x\s*-?box|xb(ox)?\s*(one|360)|360", re.IGNORECASE)


class ButtonModError(RuntimeError):
    pass


def name_hash(path: str) -> tuple[int, int]:
    """The archive's path hash (recomp/test_room_entry_corpus.py)."""
    hash_a, hash_b = 5381, 0x5BB2220E
    for byte in path.lower().encode("ascii"):
        hash_a = (hash_a * 33 + byte) & 0xFFFFFFFF
        hash_b = ((hash_b ^ byte) * 0x1000193) & 0xFFFFFFFF
    return hash_a, hash_b


def read_packed(folder: Path) -> bytes | None:
    keys = {name_hash(prefix + NAME) for prefix in ("resources/", "")}
    order = ("repentance.a", "afterbirthp.a", "afterbirth.a")
    files = sorted(folder.glob("*.a"), key=lambda p: (
        order.index(p.name) if p.name in order else len(order), p.name))
    for path in files:
        with rp.Archive(path) as archive:
            for entry in archive.entries:
                if (entry.hash_a, entry.hash_b) not in keys or archive.mode != 2:
                    continue
                limit = archive.payload_limits()[entry.offset]
                shape = rp.shape_of(rp.entry_pieces(archive, entry, limit))
                data, _ = rp.decode_entry(shape, entry, stored_too=True)
                if data is None or rp.mount_checksum(data) != entry.checksum:
                    raise ButtonModError(f"{path.name}: {NAME} is damaged")
                return data
    return None


def load(source: Path) -> bytes:
    if source.is_file():
        return source.read_bytes()
    for path in source.rglob("*"):
        if path.name.lower() == "buttons.anm2" and path.parent.name == "ui":
            return path.read_bytes()
    packed = source / "packed" if (source / "packed").is_dir() else source
    data = read_packed(packed)
    if data is None:
        raise ButtonModError(
            f"{NAME} not found; run the game's ResourceExtractor and pass "
            "the extracted Buttons.anm2")
    return data


def layers(animation: ET.Element) -> dict[str, ET.Element]:
    return {layer.get("LayerId", ""): layer
            for layer in animation.iter("LayerAnimation")}


def convert(data: bytes) -> tuple[bytes, dict[str, int]]:
    """Returns the new .anm2 and {changed animation: frames replaced}."""
    try:
        root = ET.fromstring(data)
    except ET.ParseError as error:
        raise ButtonModError(f"{NAME} is not a text .anm2: {error}") from error
    animations = list(root.iter("Animation"))
    names = [a.get("Name", "") for a in animations]
    vita = [a for a in animations if a.get("Name", "").lower() == "vita"]
    targets = [a for a in animations if XBOX.search(a.get("Name", ""))]
    if len(vita) != 1 or not targets:
        raise ButtonModError(f"no Vita/Xbox animation pair in: {names}")
    source = layers(vita[0])
    changed: dict[str, int] = {}
    for target in targets:
        count = 0
        for layer_id, layer in layers(target).items():
            new = source[layer_id].findall("Frame") if layer_id in source else []
            for index, old in enumerate(layer.findall("Frame")):
                if index >= len(new) or new[index].get("Visible") == "false":
                    continue        # no Vita icon for it: keep the Xbox one
                replacement = copy.deepcopy(new[index])
                if old.get("Delay") is not None:
                    replacement.set("Delay", old.get("Delay", "1"))
                replacement.tail = old.tail
                layer[list(layer).index(old)] = replacement
                count += 1
        changed[target.get("Name", "")] = count
    if not any(changed.values()):
        raise ButtonModError("the Vita animation shares no layer with Xbox")
    return ET.tostring(root, encoding="utf-8"), changed


def write_mod(out: Path, data: bytes) -> Path:
    mod = out / "vita-buttons"
    target = mod / "resources" / "gfx" / "ui" / "buttons.anm2"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    (mod / "metadata.xml").write_text(
        "<metadata>\n  <name>Vita button icons</name>\n"
        "  <directory>vita-buttons</directory>\n"
        "  <description>Made from your own game files.</description>\n"
        "  <version>1.0</version>\n  <visibility>Private</visibility>\n"
        "</metadata>\n", encoding="utf-8")
    return mod


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("source", type=Path)
    parser.add_argument("--out", type=Path, default=Path("."))
    args = parser.parse_args(argv)
    try:
        data, changed = convert(load(args.source))
        mod = write_mod(args.out, data)
    except (ButtonModError, rp.RepackError, OSError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    for name, count in changed.items():
        print(f"{name}: {count} icons now use the Vita ones")
    print(f"wrote {mod}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

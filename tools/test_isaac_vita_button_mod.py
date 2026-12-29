#!/usr/bin/env python3
"""Tests of isaac_vita_button_mod.py on made-up animations and archives."""
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import isaac_vita_button_mod as bm  # noqa: E402
import isaac_vita_repack as rp  # noqa: E402


def animation(name: str, x: int, count: int) -> str:
    frames = "".join(
        f'<Frame XCrop="{x}" YCrop="{16 * i}" Width="32" Height="16" '
        f'Delay="1" Visible="true"/>' for i in range(count))
    return (f'<Animation Name="{name}" FrameNum="{count}" Loop="false">'
            f'<LayerAnimations><LayerAnimation LayerId="0" Visible="true">'
            f'{frames}</LayerAnimation></LayerAnimations></Animation>')


ANM2 = ("<AnimatedActor><Animations>" + animation("XBox360", 0, 16) +
        animation("PS3", 64, 16) + animation("Vita", 128, 14) +
        "</Animations></AnimatedActor>").encode()


def crops(data: bytes, name: str) -> list[tuple[str, str]]:
    for a in ET.fromstring(data).iter("Animation"):
        if a.get("Name") == name:
            return [(f.get("XCrop"), f.get("YCrop")) for f in a.iter("Frame")]
    raise AssertionError(name)


class ButtonMod(unittest.TestCase):
    def test_xbox_gets_vita_frames(self):
        data, changed = bm.convert(ANM2)
        self.assertEqual(changed, {"XBox360": 14})
        got = crops(data, "XBox360")
        self.assertEqual(got[:14], crops(ANM2, "Vita"))
        self.assertEqual(got[14:], crops(ANM2, "XBox360")[14:])
        for name in ("PS3", "Vita"):
            self.assertEqual(crops(data, name), crops(ANM2, name))

    def test_unknown_file_is_refused(self):
        for data in (b"\x00binary", ANM2.replace(b"Vita", b"Nope"),
                     ANM2.replace(b"XBox360", b"Pad")):
            with self.assertRaises(bm.ButtonModError):
                bm.convert(data)

    def test_from_archive(self):
        with tempfile.TemporaryDirectory() as folder:
            packed = Path(folder) / "resources" / "packed"
            packed.mkdir(parents=True)
            hash_a, hash_b = bm.name_hash("resources/" + bm.NAME)
            entry = rp.Entry(0, hash_a, hash_b, 14, len(ANM2),
                             rp.mount_checksum(ANM2))
            rp.write_archive(packed / "repentance.a", 2, [(
                entry, rp.pack_pieces(rp.encode_stock_like_entry(ANM2, hash_b)))])
            self.assertEqual(bm.load(packed.parent), ANM2)
            self.assertEqual(
                bm.main([str(packed.parent), "--out", folder]), 0)
            mod = Path(folder) / "vita-buttons"
            ET.parse(mod / "metadata.xml")
            made = (mod / "resources/gfx/ui/buttons.anm2").read_bytes()
            self.assertEqual(crops(made, "XBox360")[0], ("128", "0"))


if __name__ == "__main__":
    unittest.main()

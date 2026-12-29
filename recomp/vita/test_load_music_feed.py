#!/usr/bin/env python3
"""ISAAC_VITA_LOAD_MUSIC_FEED: runs its host oracle."""
import subprocess
import tempfile
from pathlib import Path

RUNTIME = Path(__file__).resolve().parent.parent / "runtime"


def main() -> None:
    with tempfile.TemporaryDirectory() as folder:
        exe = Path(folder) / "oracle"
        subprocess.run(
            ["gcc", "-std=gnu11", "-O2", "-fno-strict-aliasing", "-Wall",
             "-Wextra", "-Werror", "-Wno-error=maybe-uninitialized",
             "-DISAAC_VITA_AUDIO=1", "-DISAAC_VITA_LOAD_MUSIC_FEED=1",
             "-DGUEST_IMAGE_BASE=0x27000000U", f"-I{RUNTIME}",
             f"-I{RUNTIME.parent / 'vita'}",
             str(RUNTIME / "host_vita_audio_cooperative.c"),
             str(RUNTIME / "guest_stack_legacy_oracle_stub.c"),
             str(RUNTIME / "vita_load_music_feed_oracle.c"), "-o", str(exe)],
            check=True)
        result = subprocess.run([str(exe)], stdout=subprocess.PIPE, text=True)
        print(result.stdout, end="")
        assert result.returncode == 0


if __name__ == "__main__":
    main()

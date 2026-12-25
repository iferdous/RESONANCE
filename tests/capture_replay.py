"""Exercise the public replay diagnostic with stereo PCM and a short final block."""

import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave


def main():
    binary = Path(sys.argv[1])
    frame_count = 3_377
    rate = 16_000
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "stereo fixture.wav"
        with wave.open(str(path), "wb") as output:
            output.setparams((2, 2, rate, 0, "NONE", "not compressed"))
            output.writeframes(struct.pack("<hh", -16_384, 8_192) * frame_count)
        command = [binary, "capture", "--replay", path, "--json"]
        output = subprocess.run(command, check=True, capture_output=True, text=True).stdout
        result = json.loads(output)
        assert result["source"] == "wav-replay", result
        assert result["frames"] == frame_count and result["sample_rate"] == rate, result
        assert result["channels"] == 2 and result["peak"] == 0.5, result
        assert result["elapsed_ms"] >= 1_000 * frame_count / rate - 1, result
        assert result["dropped_frames"] == result["discontinuities"] == 0, result
        assert result["timestamps_monotonic"], result

        missing = subprocess.run(
            [binary, "capture", "--replay", Path(folder) / "missing.wav"],
            capture_output=True, text=True,
        )
        assert missing.returncode == 3 and not missing.stdout, missing


if __name__ == "__main__":
    main()

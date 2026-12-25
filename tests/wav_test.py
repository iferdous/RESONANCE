import struct
import subprocess
import sys
import tempfile
from pathlib import Path
import wave


def main():
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        valid = folder / "valid.wav"
        with wave.open(str(valid), "wb") as audio:
            audio.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
            audio.writeframes(struct.pack("<hhhh", -32768, -16384, 0, 16384))

        subprocess.run([sys.argv[1], "valid", valid], check=True)
        original = valid.read_bytes()
        padded = folder / "padded.wav"
        payload = b"WAVEJUNK\x01\0\0\0\xff\0" + original[12:]
        padded.write_bytes(b"RIFF" + struct.pack("<I", len(payload)) + payload)
        subprocess.run([sys.argv[1], "valid", padded], check=True)

        bad_inputs = (b"", b"garbage", original[:-1], original[:20] + b"\x03" + original[21:])
        broken = folder / "broken.wav"
        for data in bad_inputs:
            broken.write_bytes(data)
            subprocess.run([sys.argv[1], "invalid", broken], check=True)
        subprocess.run([sys.argv[1], "invalid", folder / "missing.wav"], check=True)


if __name__ == "__main__":
    main()

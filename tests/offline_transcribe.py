"""Smoke-test the real CPU CLI with a locally installed English Whisper model."""

import argparse
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import wave


EXPECTED_WORDS = (
    "and so my fellow americans ask not what your country can do for you "
    "ask what you can do for your country"
)


def run(arguments, exit_code=0):
    result = subprocess.run(arguments, text=True, encoding="utf-8", capture_output=True)
    if result.returncode != exit_code:
        raise AssertionError(
            f"Expected exit {exit_code}, got {result.returncode}: {result.stderr}"
        )
    if exit_code:
        assert not result.stdout and result.stderr, result
    return result.stdout


def verify_transcript(binary, fixture, model, feature_mode):
    command = [binary, "transcribe", fixture, "--model", model, "--threads", "4",
               "--features", feature_mode]
    result = json.loads(run([*command, "--output", "json"]))
    assert result["backend"] == "whisper.cpp-cpu", result
    assert result["backend_version"] == "1.9.6" and result["features"] == feature_mode, result
    assert result["model_filename"] == model.name and result["threads"] == 4, result
    assert result["audio_seconds"] == 11, result
    assert result["model_load_seconds"] > 0 and result["inference_seconds"] > 0, result
    assert math.isclose(
        result["real_time_factor"], result["inference_seconds"] / result["audio_seconds"],
        rel_tol=1e-8,
    ), result
    if sys.platform == "darwin" or sys.platform.startswith("linux"):
        assert result["peak_rss_bytes"] > 0, result

    segments = result["segments"]
    last_start = 0
    for segment in segments:
        start, end = segment["start_ms"], segment["end_ms"]
        assert last_start <= start <= end <= 11_000, segment
        last_start = start
    recognized = " ".join(segment["text"] for segment in segments).lower()
    assert " ".join(re.findall(r"[a-z]+", recognized)) == EXPECTED_WORDS, recognized

    text = run(command)
    assert re.search(r"\[\d+–\d+ ms\]", text) and "fellow Americans" in text, text


def verify_errors(binary, fixture):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        missing = root / "missing.wav"
        invalid_model = root / "invalid.bin"
        invalid_model.write_bytes(b"This file is not a model.")
        stereo = root / "stereo.wav"
        with wave.open(str(stereo), "wb") as output:
            output.setparams((2, 2, 16_000, 0, "NONE", "not compressed"))
            output.writeframes(b"\0" * 16)

        run([binary, "transcribe"], exit_code=2)
        run([binary, "transcribe", fixture, "--threads", "0"], exit_code=2)
        run([binary, "transcribe", missing], exit_code=3)
        run([binary, "transcribe", stereo], exit_code=3)
        run([binary, "transcribe", fixture, "--model", root / "missing.bin"], exit_code=4)
        run([binary, "transcribe", fixture, "--model", invalid_model], exit_code=4)


def verify_native_format(binary, fixture, model):
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "speech 48k stereo.wav"
        short = Path(directory) / "short.wav"
        with wave.open(str(fixture), "rb") as source:
            pcm = source.readframes(source.getnframes())

        # Repeat each mono sample across both channels and three input frames.
        # The resulting 48 kHz recording has the original duration and speech.
        stereo = b"".join(pcm[i:i + 2] * 6 for i in range(0, len(pcm), 2))
        with wave.open(str(path), "wb") as output:
            output.setparams((2, 2, 48_000, 0, "NONE", "not compressed"))
            output.writeframes(stereo)
        verify_transcript(binary, path, model, "custom")

        with wave.open(str(short), "wb") as output:
            output.setparams((1, 2, 16_000, 0, "NONE", "not compressed"))
            output.writeframes(b"\0" * 1600)
        result = json.loads(run([binary, "transcribe", short, "--model", model,
                                 "--features", "custom", "--output", "json"]))
        assert result["features"] == "custom" and result["segments"] == [], result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("model", type=Path)
    parser.add_argument("--custom", action="store_true")
    args = parser.parse_args()

    if args.custom:
        verify_transcript(args.binary, args.fixture, args.model, "custom")
        verify_native_format(args.binary, args.fixture, args.model)
        print(f"Custom Log-Mel transcription passed on mono and 48 kHz stereo for {args.model.name}")
    else:
        verify_transcript(args.binary, args.fixture, args.model, "backend")
        verify_errors(args.binary, args.fixture)
        print(f"CPU transcription, timestamped text and JSON, and error handling passed for {args.model.name}")


if __name__ == "__main__":
    main()

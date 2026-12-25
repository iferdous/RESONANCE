"""Smoke-test the real CPU CLI with a locally installed English Whisper model."""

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


def verify_transcript(binary, fixture, model):
    command = [binary, "transcribe", fixture, "--model", model, "--threads", "4"]
    result = json.loads(run([*command, "--output", "json"]))
    assert result["backend"] == "whisper.cpp-cpu", result
    assert result["backend_version"] == "1.9.6", result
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


def main():
    binary, fixture, model = map(Path, sys.argv[1:])
    verify_transcript(binary, fixture, model)
    verify_errors(binary, fixture)
    print(f"CPU transcription, timestamped text and JSON, and error handling passed for {model.name}")


if __name__ == "__main__":
    main()

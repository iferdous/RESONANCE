"""Run repeated cold-process CPU transcription trials on one prepared WAV."""

import argparse
import hashlib
import json
from pathlib import Path
import platform
import statistics
import subprocess


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def command_output(args):
    try:
        return subprocess.check_output(args, text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("audio", type=Path)
    parser.add_argument("--binary", type=Path, default=Path("build/baseline/resonance"))
    parser.add_argument("--model", type=Path, default=Path("models/ggml-tiny.en.bin"))
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be positive")

    command = [
        args.binary.resolve(), "transcribe", args.audio, "--model", args.model,
        "--threads", str(args.threads), "--output", "json",
    ]
    trials = [
        json.loads(subprocess.check_output(command, text=True)) for _ in range(args.runs)
    ]
    result = {
        "environment": {
            "architecture": platform.machine(),
            "system": platform.system(),
            "os_version": platform.mac_ver()[0] or platform.release(),
            "hardware_model": command_output(["sysctl", "-n", "hw.model"]),
            "memory_bytes": command_output(["sysctl", "-n", "hw.memsize"]),
            "commit": command_output(["git", "rev-parse", "--verify", "HEAD"]),
            "working_tree_dirty": bool(command_output(["git", "status", "--porcelain"])),
            "binary_sha256": digest(args.binary),
        },
        "audio": {"filename": args.audio.name, "sha256": digest(args.audio)},
        "model_sha256": digest(args.model),
        "model_size_bytes": args.model.stat().st_size,
        "method": "Fresh process per trial, no warmup, OS page cache uncontrolled.",
        "trials": trials,
        "medians": {
            metric: statistics.median(trial[metric] for trial in trials if trial[metric] is not None)
            if any(trial[metric] is not None for trial in trials) else None
            for metric in ("model_load_seconds", "inference_seconds", "real_time_factor", "peak_rss_bytes")
        },
    }

    report = json.dumps(result, indent=2, ensure_ascii=False) + "\n"
    if args.output:
        args.output.write_text(report, encoding="utf-8")
    else:
        print(report, end="")


if __name__ == "__main__":
    main()

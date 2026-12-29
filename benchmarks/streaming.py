"""Compare inference intervals and transcript decoders on paced WAV replay."""

import argparse
from collections import Counter
import json
from pathlib import Path
import platform
import re
import statistics
import subprocess
import time
import wave

from baseline import command_output, digest


def words(text):
    return re.findall(r"[^\W_]+", text.casefold())


def edit_count(reference, hypothesis):
    previous = list(range(len(hypothesis) + 1))
    for i, expected in enumerate(reference, start=1):
        current = [i]
        for j, actual in enumerate(hypothesis, start=1):
            current.append(min(previous[j] + 1, current[-1] + 1, previous[j - 1] + (expected != actual)))
        previous = current
    return previous[-1]


def revision_rate(events):
    previous = []
    changes = opportunities = 0
    for event in events:
        if event["event"] == "final":
            previous = []
        elif event["event"] == "partial":
            current = words(" ".join(segment["text"] for segment in event["segments"]))
            if previous:
                opportunities += 1
                changes += current[:len(previous)] != previous
            previous = current
    return changes / opportunities if opportunities else None


def excess_reference_word_rate(reference, recognized):
    expected = Counter(reference)
    extra = Counter(recognized) - expected
    return sum(extra[word] for word in expected) / len(reference)


def run(args, interval, decoder, duration, reference):
    command = [
        args.binary.resolve(), "replay", args.audio, "--model", args.model, "--threads", str(args.threads),
        "--interval-ms", str(interval), "--window-ms", str(args.window_ms), "--decoder", decoder, "--json",
    ]
    if args.silero:
        command.extend(["--silero", args.silero])
    started = time.monotonic()
    result = subprocess.run(command, check=True, capture_output=True, text=True, encoding="utf-8",
                            timeout=2 * duration + 60)
    elapsed = time.monotonic() - started
    events = [json.loads(line) for line in result.stdout.splitlines()]
    if not events or events[-1]["event"] != "summary":
        raise ValueError("replay did not emit a summary")
    summary = {key: value for key, value in events[-1].items() if key != "event"}
    transcript = " ".join(
        segment["text"] for event in events if event["event"] == "final" for segment in event["segments"]
    )
    recognized = words(transcript)
    return {
        **summary,
        "wall_seconds": elapsed,
        "inference_real_time_factor": summary["total_inference_ms"] / (1_000 * duration),
        "word_error_rate": edit_count(reference, recognized) / len(reference),
        "excess_reference_word_rate": excess_reference_word_rate(reference, recognized),
        "partial_revision_rate": revision_rate(events),
        "final_text": transcript,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("audio", type=Path)
    parser.add_argument("--reference", required=True, help="Known spoken transcript for word error rate")
    parser.add_argument("--binary", type=Path, default=Path("build/baseline/resonance"))
    parser.add_argument("--model", type=Path, default=Path("models/ggml-tiny.en.bin"))
    parser.add_argument("--silero", type=Path)
    parser.add_argument("--threads", type=int, default=4)
    parser.add_argument("--intervals", nargs="+", type=int, default=[700, 1200])
    parser.add_argument("--window-ms", type=int, default=8000)
    parser.add_argument("--decoders", nargs="+", choices=("endpoint", "consensus"), default=["endpoint"])
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    reference = words(args.reference)
    if args.runs < 1 or not reference:
        parser.error("provide a nonempty reference and a positive trial count")
    if len(set(args.intervals)) != len(args.intervals) or any(not 300 <= ms <= 4000 for ms in args.intervals):
        parser.error("intervals must be distinct values between 300 and 4000 ms")
    if not 600 <= args.window_ms <= 8000 or len(set(args.decoders)) != len(args.decoders):
        parser.error("provide a window between 600 and 8000 ms and distinct decoders")
    with wave.open(str(args.audio), "rb") as wav:
        duration = wav.getnframes() / wav.getframerate()
        rate = wav.getframerate()
    if duration <= 0:
        parser.error("audio must contain samples")

    # Alternate configurations across rounds. A fresh process loads the model each time.
    groups = {(ms, decoder): [] for ms in args.intervals for decoder in args.decoders}
    for _ in range(args.runs):
        for (interval, decoder), trials in groups.items():
            trials.append(run(args, interval, decoder, duration, reference))
    metrics = (
        "first_partial_ms", "last_finalization_ms", "wall_seconds", "total_inference_ms",
        "inference_real_time_factor", "inference_calls", "max_queued_source_frames", "word_error_rate",
        "excess_reference_word_rate", "partial_revision_rate", "prompted_inference_calls", "early_final_events",
        "mean_segment_finalization_ms", "total_reconciliation_ms",
    )
    comparisons = []
    for (interval, decoder), trials in groups.items():
        medians = {}
        for key in metrics:
            values = [trial[key] for trial in trials if trial[key] is not None]
            medians[key] = statistics.median(values) if values else None
        comparisons.append({"interval_ms": interval, "decoder": decoder, "medians": medians, "trials": trials})

    report = {
        "environment": {
            "architecture": platform.machine(),
            "system": platform.system(),
            "os_version": platform.mac_ver()[0] or platform.release(),
            "source_commit": command_output(["git", "rev-parse", "--verify", "HEAD"]),
            "binary_sha256": digest(args.binary),
        },
        "audio": {"filename": args.audio.name, "sha256": digest(args.audio), "seconds": duration, "rate": rate},
        "whisper_model_sha256": digest(args.model),
        "vad": "silero" if args.silero else "energy",
        "silero_model_sha256": digest(args.silero) if args.silero else None,
        "threads": args.threads,
        "partial_window_ms": args.window_ms,
        "reference": " ".join(reference),
        "comparisons": comparisons,
    }
    output = json.dumps(report, indent=2, ensure_ascii=False) + "\n"
    if args.output:
        args.output.write_text(output, encoding="utf-8")
    else:
        print(output, end="")


if __name__ == "__main__":
    main()

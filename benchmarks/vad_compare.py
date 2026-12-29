"""Compare energy and Silero with known silence, noise, and speech insertion bounds."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import platform
import random
import statistics
import struct
import subprocess
import tempfile
import wave

from plot_vad import render_regions


RATE = 16_000
SEED = 19
NOISE_PEAK = 650
PADDING = 2 * RATE


def read_speech(path):
    with wave.open(str(path), "rb") as audio:
        if (audio.getframerate(), audio.getnchannels(), audio.getsampwidth()) != (RATE, 1, 2):
            raise ValueError("speech fixture must be 16 kHz mono 16-bit PCM WAV")
        frames = audio.getnframes()
        if not frames:
            raise ValueError("speech fixture must have at least one sample")
        return struct.unpack(f"<{frames}h", audio.readframes(frames))


def noise(count):
    rng = random.Random(SEED)
    return [rng.randint(-NOISE_PEAK, NOISE_PEAK) for _ in range(count)]


def score(result, sample_count, truth):
    assert result["sample_rate"] == RATE and result["total_frames"] == sample_count, result
    assert result["frame_samples"] == 512, result
    predicted = overlap = previous_end = 0
    for start, end in result["regions"]:
        assert previous_end <= start < end <= sample_count, result
        predicted += end - start
        if truth:
            overlap += max(0, min(end, truth[1]) - max(start, truth[0]))
        previous_end = end
    reference = truth[1] - truth[0] if truth else 0
    return {
        "detected_samples": predicted,
        "speech_clip_coverage": overlap / reference if reference else None,
        "non_speech_false_positive_rate": (predicted - overlap) / (sample_count - reference),
    }


def check_results(results):
    for mode, rows in results.items():
        assert rows["silence"]["detected_samples"] == 0, mode
        for case in ("clean_speech", "speech_in_noise"):
            assert rows[case]["speech_clip_coverage"] >= 0.65, (mode, case, rows[case])
    silero = results["silero"]
    assert silero["noise_only"]["non_speech_false_positive_rate"] <= 0.05, silero["noise_only"]
    assert silero["speech_in_noise"]["non_speech_false_positive_rate"] <= 0.30, silero["speech_in_noise"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("speech", type=Path)
    parser.add_argument("--silero", type=Path, default=Path("models/ggml-silero-v6.2.0.bin"))
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--check", action="store_true", help="apply smoke thresholds for the bundled speech fixture")
    parser.add_argument("--plot-svg", type=Path, help="export the speech-in-noise waveform with both detectors")
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be positive")

    speech = read_speech(args.speech)
    with_padding = [0] * PADDING + list(speech) + [0] * PADDING
    background = noise(len(with_padding))
    mixed = [max(-32768, min(32767, x + y)) for x, y in zip(with_padding, background)]
    samples_affected_by_clipping = sum(a + b != c for a, b, c in zip(with_padding, background, mixed))
    signal_power = sum(x * x for x in speech)
    noise_power = sum(x * x for x in background[PADDING:PADDING + len(speech)])
    snr = 10 * math.log10(signal_power / noise_power) if signal_power and noise_power else None
    reference = [PADDING, PADDING + len(speech)]
    cases = {
        "silence": ([0] * (3 * RATE + 173), None),
        "noise_only": (noise(3 * RATE + 173), None),
        "clean_speech": (with_padding, reference),
        "speech_in_noise": (mixed, reference),
    }
    modes = {"energy": [], "silero": ["--silero", args.silero.resolve()]}
    results = {mode: {} for mode in modes}
    with tempfile.TemporaryDirectory() as folder:
        for name, (samples, truth) in cases.items():
            path = Path(folder) / f"{name}.wav"
            with wave.open(str(path), "wb") as audio:
                audio.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
                audio.writeframes(struct.pack(f"<{len(samples)}h", *samples))
            for mode, flags in modes.items():
                command = [args.binary.resolve(), "vad", path, *flags]
                times = []
                result = None
                for _ in range(args.runs):
                    current = json.loads(subprocess.check_output(command, text=True))
                    assert current["mode"] == mode, current
                    elapsed = current.pop("vad_ms")
                    assert elapsed >= 0, elapsed
                    times.append(elapsed)
                    if result is not None:
                        assert result == current, (name, mode, current)
                    result = current
                results[mode][name] = {
                    **result,
                    **score(result, len(samples), truth),
                    "vad_ms_trials": times,
                    "vad_ms_median": statistics.median(times),
                }
        if args.check:
            check_results(results)
            invalid = subprocess.run(
                [args.binary.resolve(), "vad", Path(folder) / "clean_speech.wav",
                 "--silero", Path(folder) / "missing.bin"],
                capture_output=True, text=True,
            )
            assert invalid.returncode == 4 and not invalid.stdout, invalid

    if args.plot_svg:
        args.plot_svg.write_text(render_regions(
            mixed, RATE, reference,
            results["energy"]["speech_in_noise"]["regions"],
            results["silero"]["speech_in_noise"]["regions"],
        ), encoding="utf-8")

    print(json.dumps({
        "environment": {"architecture": platform.machine(), "os": platform.system()},
        "speech": {"file": args.speech.name, "sha256": hashlib.sha256(args.speech.read_bytes()).hexdigest()},
        "silero_model_sha256": hashlib.sha256(args.silero.read_bytes()).hexdigest(),
        "noise_seed": SEED,
        "noise_pcm_peak": NOISE_PEAK,
        "speech_inserted_at_samples": reference,
        "mixed_clip_snr_db_before_clipping": snr,
        "clipped_mixed_samples": samples_affected_by_clipping,
        "results": results,
    }, indent=2))


if __name__ == "__main__":
    main()

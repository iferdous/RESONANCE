"""Check the CLI's Log-Mel features against a double-precision direct DFT."""

import cmath
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave


FFT_SIZE = 400
HOP = 160
RATE = 16000


def slaney_hz(mel):
    return mel * (200 / 3) if mel < 15 else 1000 * 6.4 ** ((mel - 15) / 27)


def reference_spectra(samples, roots):
    half_window = FFT_SIZE // 2
    reflected = samples[1:half_window + 1][::-1]
    padded = [0] * (half_window - len(reflected)) + reflected + samples + [0] * FFT_SIZE
    window = [0.5 - 0.5 * math.cos(2 * math.pi * n / FFT_SIZE) for n in range(FFT_SIZE)]
    spectra = []
    for start in range(0, len(samples) + half_window + 1, HOP):
        frame = [sample * weight for sample, weight in zip(padded[start:start + FFT_SIZE], window)]
        spectra.append([abs(sum(x * z for x, z in zip(frame, row))) ** 2 for row in roots])
    return spectra


def reference_mel(spectra, bands, visible_frames):
    maximum_mel = 15 + 27 * math.log(8, 6.4)
    edges = [slaney_hz(maximum_mel * i / (bands + 1)) for i in range(bands + 2)]
    frequencies = [RATE * k / FFT_SIZE for k in range(FFT_SIZE // 2 + 1)]
    rows = []
    for low, center, high in zip(edges, edges[1:], edges[2:]):
        bank = [
            max(0, min((hz - low) / (center - low), (high - hz) / (high - center))) * 2 / (high - low)
            for hz in frequencies
        ]
        rows.append([
            math.log10(max(1e-10, sum(x * y for x, y in zip(bank, spectrum))))
            for spectrum in spectra
        ])
    floor = max(map(max, rows)) - 8
    return [(max(value, floor) + 4) / 4 for row in rows for value in row[:visible_frames]]


def verify(binary, path, samples, expected, bands):
    output = subprocess.check_output(
        [binary, "inspect", path, "--spectrogram", "--bands", str(bands)], text=True)
    result = json.loads(output)
    frames = (len(samples) + HOP - 1) // HOP
    assert (result["bands"], result["frames"]) == (bands, frames), result
    assert result["sample_count"] == len(samples) and result["sample_rate"] == RATE, result
    assert result["model_frames"] == len(samples) // HOP + 3000, result
    assert len(result["mel"]) == len(expected) == bands * frames
    assert len(result["waveform"]) == frames
    assert all(math.isfinite(value) for value in result["mel"])

    errors = [actual - reference for actual, reference in zip(result["mel"], expected)]
    difference = max(map(abs, errors))
    relative_l2 = math.sqrt(sum(error * error for error in errors) / sum(x * x for x in expected))
    print(json.dumps({
        "fixture": path.stem, "bands": bands, "max_absolute_error": difference, "relative_l2": relative_l2,
    }))
    assert difference < 0.002, (path.name, bands, difference)
    assert relative_l2 < 0.001, (path.name, bands, relative_l2)


def main():
    roots = [
        [cmath.exp(-2j * math.pi * k * n / FFT_SIZE) for n in range(FFT_SIZE)]
        for k in range(FFT_SIZE // 2 + 1)
    ]
    with tempfile.TemporaryDirectory() as folder:
        fixtures = {
            "tone-1khz": [round(12000 * math.sin(2 * math.pi * i / 16)) for i in range(1600)],
            "off-bin-tone": [round(9500 * math.sin(2 * math.pi * 735 * i / RATE)) for i in range(733)],
            "silence": [0] * 161,
            "single-sample": [8192],
        }
        for name, samples in fixtures.items():
            path = Path(folder) / f"{name}.wav"
            with wave.open(str(path), "wb") as output:
                output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
                output.writeframes(struct.pack(f"<{len(samples)}h", *samples))
            spectra = reference_spectra([value / 32768 for value in samples], roots)
            frames = (len(samples) + HOP - 1) // HOP
            for bands in (80, 128):
                verify(sys.argv[1], path, samples, reference_mel(spectra, bands, frames), bands)


if __name__ == "__main__":
    main()

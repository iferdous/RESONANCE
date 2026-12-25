"""Render measured waveform and Log-Mel values as a standalone SVG."""

import argparse
import json
from pathlib import Path
import subprocess


def color(level):
    return f"rgb({int(20 + 224 * level)},{int(35 + 163 * level)},{int(61 + 21 * level)})"


def render(data):
    frames, bands = data["frames"], data["bands"]
    duration = data["sample_count"] / data["sample_rate"]
    left, width = 72, 840
    top, height = 190, 224
    levels = 48
    minimum, maximum = min(data["mel"]), max(data["mel"])
    span = max(maximum - minimum, 1e-9)
    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1040" height="480" viewBox="0 0 1040 480" '
        'role="img" aria-label="Waveform and Log-Mel spectrogram of the analyzed audio">',
        '<rect width="1040" height="480" fill="#101722"/>',
        '<g font-family="system-ui,sans-serif" fill="#dbe6f3">',
        f'<text x="{left}" y="28" font-size="17">Waveform</text>',
        f'<text x="{left}" y="{top - 12}" font-size="17">Log-Mel spectrogram</text>',
        '<text x="946" y="178" font-size="12">Normalized</text>',
        f'<path d="M{left} 92H{left + width}" stroke="#3c4a5c"/>',
    ]

    waveform = data["waveform"]
    trace = " ".join(
        f"M{left + width * i / len(waveform):.2f} {92 - high * 45:.2f}V{92 - low * 45:.2f}"
        for i, (low, high) in enumerate(waveform)
    )
    svg.append(f'<path d="{trace}" fill="none" stroke="#6ed9c1" stroke-width="1"/>')

    # Group cells by intensity in native frame coordinates to keep the SVG compact.
    step = max(1, (frames + 449) // 450)
    paths = [[] for _ in range(levels)]
    for band in range(bands):
        row = data["mel"][band * frames:(band + 1) * frames]
        for start in range(0, frames, step):
            values = row[start:start + step]
            level = round((max(values) - minimum) / span * (levels - 1))
            paths[level].append(f"M{start} {bands - band - 1}h{len(values)}v1h-{len(values)}z")

    svg.append(f'<g transform="translate({left} {top}) scale({width / frames:.10g} {height / bands:.10g})">')
    for index, path in enumerate(paths):
        if path:
            svg.append(f'<path d="{"".join(path)}" fill="{color(index / (levels - 1))}"/>')
    svg.append("</g>")

    for i in range(levels):
        y = top + height * (levels - i - 1) / levels
        svg.append(f'<rect x="946" y="{y:.2f}" width="14" height="{height / levels + .05:.2f}" '
                   f'fill="{color(i / (levels - 1))}"/>')
    svg.append(f'<text x="967" y="{top + 10}" font-size="12">{maximum:.2f}</text>')
    svg.append(f'<text x="967" y="{top + height}" font-size="12">{minimum:.2f}</text>')

    for band in (1, bands // 2, bands):
        y = top + height * (bands - band) / (bands - 1)
        svg.append(f'<text x="{left - 8}" y="{y + 4:.2f}" text-anchor="end" font-size="12">{band}</text>')
    svg.append('<text transform="translate(22 320) rotate(-90)" font-size="12">Mel band</text>')
    for i in range(5):
        x = left + width * i / 4
        svg.append(f'<text x="{x:g}" y="{top + height + 23}" text-anchor="middle" '
                   f'font-size="12">{duration * i / 4:.2f}</text>')
    svg.append(f'<text x="{left + width / 2:g}" y="460" text-anchor="middle" font-size="13">Time (s)</text>')
    svg.append("</g></svg>")
    return "\n".join(svg) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("wav", type=Path)
    parser.add_argument("svg", type=Path)
    parser.add_argument("--bands", choices=("80", "128"), default="80")
    args = parser.parse_args()
    output = subprocess.check_output(
        [args.binary.resolve(), "inspect", args.wav, "--spectrogram", "--bands", args.bands], text=True)
    data = json.loads(output)
    args.svg.write_text(render(data), encoding="utf-8")
    print(f'Feature extraction: {data["feature_ms"]:.3f} ms')


if __name__ == "__main__":
    main()

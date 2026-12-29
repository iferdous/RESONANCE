"""Render the benchmark's measured waveform and VAD regions as SVG."""


def render_regions(samples, sample_rate, reference, energy, silero):
    left, width = 172, 760
    duration = len(samples) / sample_rate

    def x(sample):
        return left + width * sample / len(samples)

    step = (len(samples) + width - 1) // width
    trace = []
    for start in range(0, len(samples), step):
        block = samples[start:start + step]
        upper = 103 - max(block) * 46 / 32768
        lower = 103 - min(block) * 46 / 32768
        trace.append(f"M{x(start):.2f} {upper:.2f}V{lower:.2f}")

    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="960" height="292" viewBox="0 0 960 292" '
        'role="img" aria-label="Speech in noise waveform and voice activity regions">',
        '<rect width="960" height="292" fill="#101722"/>',
        '<g font-family="system-ui,sans-serif" fill="#dbe6f3">',
        '<text x="28" y="32" font-size="18">Voice activity on speech mixed with noise</text>',
        '<text x="28" y="108" font-size="13">Waveform</text>',
        f'<path d="M{left} 103H{left + width}" stroke="#344155"/>',
        f'<path d="{"".join(trace)}" fill="none" stroke="#91a9c5" stroke-width="1"/>',
    ]
    lanes = [
        ("Inserted speech clip", [reference], "#7caefd"),
        ("Energy VAD", energy, "#f1ad61"),
        ("Silero VAD", silero, "#69d9bc"),
    ]
    for index, (label, regions, color) in enumerate(lanes):
        y = 151 + index * 33
        svg.append(f'<text x="28" y="{y + 14}" font-size="13">{label}</text>')
        svg.append(f'<rect x="{left}" y="{y}" width="{width}" height="18" rx="3" fill="#202d3e"/>')
        for start, end in regions:
            svg.append(
                f'<rect x="{x(start):.2f}" y="{y}" width="{x(end) - x(start):.2f}" '
                f'height="18" rx="2" fill="{color}"/>'
            )
    for i in range(6):
        at = left + width * i / 5
        svg.append(f'<text x="{at:.2f}" y="258" text-anchor="middle" font-size="12">{duration * i / 5:g}</text>')
    svg.append(f'<text x="{left + width / 2:g}" y="282" text-anchor="middle" font-size="13">Time (s)</text>')
    svg.append("</g></svg>")
    return "\n".join(svg) + "\n"

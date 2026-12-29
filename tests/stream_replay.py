"""Exercise paced, VAD-gated transcription with real Whisper weights."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile
import wave


RATE = 16_000
LEAD_MS = 640
SPEECH_MS = 2_656
TAIL_MS = 800


def write_wav(path, pcm):
    with wave.open(str(path), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(pcm)


def silence(milliseconds):
    return bytes(2 * RATE * milliseconds // 1_000)


def replay(args, path):
    command = [args.binary, "replay", path, "--model", args.model, "--json"]
    if args.repeated:
        command.extend(["--decoder", "consensus", "--window-ms", "1400"])
    if args.silero:
        command.extend(["--silero", args.silero])
    result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", timeout=25)
    assert result.returncode == 0, result.stderr
    return [json.loads(line) for line in result.stdout.splitlines()]


def verify_speech(events):
    kinds = [event["event"] for event in events]
    assert kinds[0] == "speech_started" and kinds[-1] == "summary", events
    started = events[0]["at_ms"]
    ended = kinds.index("speech_ended")
    assert LEAD_MS <= started < LEAD_MS + SPEECH_MS, events
    assert any(event["event"] == "partial" and event["segments"] for event in events[1:ended]), events
    assert "audio_gap" not in kinds, events
    finalized = [event for event in events[ended + 1:] if event["event"] == "final"]
    assert finalized, events

    duration = LEAD_MS + SPEECH_MS + TAIL_MS
    revisions = [event["revision"] for event in events if "revision" in event]
    assert revisions == list(range(1, len(revisions) + 1)), events
    for event in events:
        for segment in event.get("segments", []):
            assert LEAD_MS - 224 <= segment["start_ms"] <= segment["end_ms"] <= duration, segment
    recognized = " ".join(segment["text"] for event in finalized for segment in event["segments"])
    assert "fellow americans" in " ".join(re.findall(r"[a-z]+", recognized.lower())), recognized

    summary = events[-1]
    assert summary["dropped_source_frames"] == 0, summary
    assert summary["final_events"] == kinds.count("final"), summary
    assert summary["partial_events"] == kinds.count("partial"), summary
    assert summary["first_partial_ms"] > 0 and summary["last_finalization_ms"] > 0, summary


def verify_repeated_phrase(args, path, clip):
    pause_ms = 1_280
    second_start = LEAD_MS + SPEECH_MS + pause_ms
    write_wav(path, silence(LEAD_MS) + clip + silence(pause_ms) + clip + silence(TAIL_MS))
    events = replay(args, path)
    duration = second_start + SPEECH_MS + TAIL_MS
    assert not any(event["event"] == "audio_gap" for event in events), events
    assert sum(event["event"] == "speech_started" for event in events) >= 2, events
    summary = events[-1]
    assert summary["event"] == "summary" and summary["dropped_source_frames"] == 0, summary
    assert summary["prompted_inference_calls"] > 0 and summary["partial_events"] > 2, summary

    revisions = [event["revision"] for event in events if "revision" in event]
    assert revisions == list(range(1, len(revisions) + 1)), events
    before, after = [], []
    previous_end = 0
    for event in events:
        if event["event"] != "final":
            continue
        for segment in event["segments"]:
            start, end = segment["start_ms"], segment["end_ms"]
            assert previous_end <= start < end <= duration, segment
            previous_end = end
            group = before if end <= second_start else after
            group.append(segment["text"])
    for group in (before, after):
        normalized = " ".join(re.findall(r"[a-z]+", " ".join(group).lower()))
        assert normalized.count("fellow americans") == 1, events


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("model", type=Path)
    parser.add_argument("--silero", type=Path)
    parser.add_argument("--repeated", action="store_true")
    args = parser.parse_args()

    with wave.open(str(args.fixture), "rb") as source:
        assert (source.getnchannels(), source.getsampwidth(), source.getframerate()) == (1, 2, RATE)
        clip = source.readframes(RATE * SPEECH_MS // 1_000)
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "replay.wav"
        if args.repeated:
            verify_repeated_phrase(args, path, clip)
            print("Rolling consensus replay finalized both intentional repeats and carried context forward")
            return
        write_wav(path, silence(800))
        summary, = replay(args, path)
        assert summary["event"] == "summary" and summary["inference_calls"] == 0, summary
        assert summary["dropped_source_frames"] == summary["final_events"] == summary["partial_events"] == 0, summary

        write_wav(path, silence(LEAD_MS) + clip + silence(TAIL_MS))
        verify_speech(replay(args, path))

    print(f"Paced replay passed with {'Silero' if args.silero else 'energy'} VAD")


if __name__ == "__main__":
    main()

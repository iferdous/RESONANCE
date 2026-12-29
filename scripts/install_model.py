"""Install a Whisper model from the pinned manifest or a matching local file."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from urllib.request import urlopen


MODEL_DIR = Path(__file__).resolve().parents[1] / "models"


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def download(url, destination):
    curl = shutil.which("curl")
    if curl:
        subprocess.run([
            curl, "--fail", "--silent", "--show-error", "--location",
            "--proto", "=https", "--proto-redir", "=https",
            "--connect-timeout", "15", "--max-time", "300",
            "--output", destination, url,
        ], check=True)
    else:
        with urlopen(url, timeout=60) as source, destination.open("wb") as output:
            shutil.copyfileobj(source, output)


def main():
    manifest = json.loads((MODEL_DIR / "manifest.json").read_text(encoding="utf-8"))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", nargs="?", default="tiny.en", choices=manifest["models"])
    parser.add_argument("--from-file", type=Path, help="install from a downloaded file")
    args = parser.parse_args()

    model = manifest["models"][args.name]
    destination = MODEL_DIR / model["file"]
    expected = model["sha256"]
    try:
        if destination.exists() and sha256(destination) == expected:
            print(destination)
            return
        repository = model.get("repository", manifest["repository"])
        revision = model.get("revision", manifest["revision"])
        url = f"{repository}/resolve/{revision}/{model['file']}"
        with tempfile.NamedTemporaryFile(dir=MODEL_DIR, suffix=".part", delete=False) as output:
            temporary = Path(output.name)
        try:
            if args.from_file:
                shutil.copyfile(args.from_file, temporary)
            else:
                download(url, temporary)
            if sha256(temporary) != expected:
                raise ValueError(f"SHA-256 mismatch for {model['file']}")
            temporary.replace(destination)
        finally:
            temporary.unlink(missing_ok=True)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Model installation failed. {error}\n")
    print(destination)


if __name__ == "__main__":
    main()

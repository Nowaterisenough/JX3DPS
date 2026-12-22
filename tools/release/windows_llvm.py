"""Download the newest stable LLVM with an uploaded x64 MSI, printing only its path."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

REPO = "llvm/llvm-project"


def installer(releases):
    # A source release can precede the corresponding Windows packages by days.
    candidates = []
    for release in releases:
        tag = release["tag_name"]
        match = re.fullmatch(r"llvmorg-([0-9]+\.[0-9]+\.[0-9]+)", tag)
        if not match or release["draft"] or release["prerelease"]:
            continue
        name = f"LLVM-{match[1]}-win64.msi"
        for asset in release["assets"]:
            if asset["name"] == name and asset["state"] == "uploaded" and asset["size"] > 0:
                candidates.append((tuple(map(int, match[1].split("."))), tag, asset))
                break
    if not candidates:
        raise ValueError("No stable LLVM release with a Windows x64 MSI in the release list")
    _, tag, asset = max(candidates, key=lambda row: row[0])
    return tag, asset


def verify(path, asset):
    if path.stat().st_size != asset["size"]:
        raise ValueError(f"Incomplete LLVM download: {path.name}")
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(chunk)
    if asset.get("digest") != "sha256:" + sha.hexdigest():
        raise ValueError(f"Missing or mismatched SHA256 for {path.name}")


if __name__ == "__main__":
    releases = json.loads(subprocess.check_output(["gh", "api", f"repos/{REPO}/releases?per_page=30"]))
    tag, asset = installer(releases)
    msi = Path(os.environ["RUNNER_TEMP"]) / asset["name"]
    print(f"Selected {tag} ({msi.name})", file=sys.stderr)
    subprocess.run(["gh", "release", "download", tag, "--repo", REPO, "--pattern", msi.name,
                    "--dir", str(msi.parent)], check=True, stdout=sys.stderr)
    verify(msi, asset)
    print(msi)

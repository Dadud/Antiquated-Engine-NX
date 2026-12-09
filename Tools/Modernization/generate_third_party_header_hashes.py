#!/usr/bin/env python3
"""Inventory tracked vendored headers with sizes and SHA-256 hashes."""

import argparse
import csv
import hashlib
import subprocess
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUTPUT = REPO_ROOT / "docs" / "modernization" / "THIRD_PARTY_HEADER_HASHES.csv"
HEADER_SUFFIXES = {".h", ".hh", ".hpp", ".hxx", ".inl"}
VENDORED_PREFIXES = (
    "Pub/Include/Bullet",
    "Pub/Include/LinearMath/",
    "Pub/Include/DirectX/",
    "Pub/Include/GL/",
    "Pub/Include/curl/",
    "Pub/Include/fbxsdk/",
    "Pub/Include/jpg/",
    "Pub/Include/png/",
    "Pub/Include/steam/",
    "Pub/Include/zlib",
    "Pub/Include/cJSON",
    "Pub/Include/opus/",
    "Pub/Include/speex/",
    "Pub/LibCode/Lua/",
    "Pub/LibCode/Opus/",
    "Pub/LibCode/SpeexDsp/",
    "Pub/LibCode/Interface/Common/Font/stb_truetype.h",
    "GameCommon/tcp4u/",
    "GameCommon/WebServer/Tcp4u/",
    "GameCommon/BulletFileLoader/",
    "GameCommon/Physics/bt",
    "GameCommon/Util/Blowfish/",
    "Milkdrop/",
    "Exe/Milkdrop/",
)


def tracked_header_paths() -> list[str]:
    result = subprocess.run(
        ["git", "-C", str(REPO_ROOT), "ls-files", "-z"],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    tracked_paths = result.stdout.decode("utf-8").split("\0")
    return sorted(
        path.replace("\\", "/")
        for path in tracked_paths
        if path
        and Path(path).suffix.lower() in HEADER_SUFFIXES
        and path.replace("\\", "/").startswith(VENDORED_PREFIXES)
    )


def write_manifest(output_path: Path) -> int:
    paths = tracked_header_paths()
    if not paths:
        raise ValueError("No tracked vendored headers matched the configured roots")

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(("path", "size_bytes", "sha256"))
        for relative_path in paths:
            source = REPO_ROOT / relative_path
            writer.writerow(
                (
                    relative_path,
                    source.stat().st_size,
                    hashlib.sha256(source.read_bytes()).hexdigest(),
                )
            )
    return len(paths)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    count = write_manifest(args.output.resolve())
    print(f"Wrote {count} tracked vendored header entries to {args.output.resolve()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Generate a draft SPDX 2.3.1 file inventory from the checked-in binary hash CSV."""

import argparse
import csv
import datetime as dt
import hashlib
import json
import re
import subprocess
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_INPUT = REPO_ROOT / "docs" / "modernization" / "THIRD_PARTY_BINARY_HASHES.csv"
DEFAULT_OUTPUT = REPO_ROOT / "docs" / "modernization" / "THIRD_PARTY_BINARY_SPDX_DRAFT.json"
SHA256_RE = re.compile(r"^[0-9a-fA-F]{64}$")
BINARY_SUFFIXES = {".lib", ".dll", ".so", ".dylib", ".a"}


def tracked_binary_paths() -> set[str]:
    result = subprocess.run(
        ["git", "-C", str(REPO_ROOT), "ls-files", "-z"],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    tracked_paths = result.stdout.decode("utf-8").split("\0")
    return {
        path.replace("\\", "/")
        for path in tracked_paths
        if path and Path(path).suffix.lower() in BINARY_SUFFIXES
    }


def build_document(input_path: Path) -> dict:
    raw_manifest = input_path.read_bytes()
    manifest_hash = hashlib.sha256(raw_manifest).hexdigest()
    files = []
    manifest_paths = set()
    with input_path.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream)
        expected = {"path", "size_bytes", "sha256"}
        if set(reader.fieldnames or ()) != expected:
            raise ValueError(f"Expected CSV columns {sorted(expected)}, got {reader.fieldnames}")
        seen_paths = set()
        seen_ids = set()
        for row in reader:
            relative_path = row["path"].replace("\\", "/").strip()
            digest = row["sha256"].strip().lower()
            if not relative_path or relative_path.startswith("/") or ".." in Path(relative_path).parts:
                raise ValueError(f"Unsafe or empty manifest path: {relative_path!r}")
            if relative_path in seen_paths:
                raise ValueError(f"Duplicate manifest path: {relative_path}")
            if not SHA256_RE.fullmatch(digest):
                raise ValueError(f"Invalid SHA-256 for {relative_path}")
            size = int(row["size_bytes"])
            if size < 0:
                raise ValueError(f"Invalid size for {relative_path}")
            resolved = (REPO_ROOT / relative_path).resolve()
            if not resolved.is_relative_to(REPO_ROOT):
                raise ValueError(f"Manifest path escapes repository: {relative_path}")
            if not resolved.is_file():
                raise ValueError(f"Manifest file is missing: {relative_path}")
            if resolved.stat().st_size != size:
                raise ValueError(f"Size mismatch for {relative_path}")
            if hashlib.sha256(resolved.read_bytes()).hexdigest() != digest:
                raise ValueError(f"SHA-256 mismatch for {relative_path}")

            file_id_hash = hashlib.sha256(f"{relative_path}\0{digest}".encode("utf-8")).hexdigest()
            spdx_id = f"SPDXRef-File-{file_id_hash[:20]}"
            if spdx_id in seen_ids:
                raise ValueError(f"Duplicate SPDX file identifier for {relative_path}")
            seen_paths.add(relative_path)
            seen_ids.add(spdx_id)
            files.append(
                {
                    "SPDXID": spdx_id,
                    "fileName": f"./{relative_path}",
                    "fileTypes": ["BINARY"],
                    "checksums": [{"algorithm": "SHA256", "checksumValue": digest}],
                    "licenseConcluded": "NOASSERTION",
                    "licenseInfoInFiles": ["NOASSERTION"],
                    "copyrightText": "NOASSERTION",
                }
            )
        manifest_paths = seen_paths

    tracked_paths = tracked_binary_paths()
    if manifest_paths != tracked_paths:
        missing = sorted(tracked_paths - manifest_paths)
        stale = sorted(manifest_paths - tracked_paths)
        details = []
        if missing:
            details.append(f"unlisted tracked binaries: {', '.join(missing)}")
        if stale:
            details.append(f"manifest paths not tracked by git: {', '.join(stale)}")
        raise ValueError("Binary manifest coverage mismatch: " + "; ".join(details))

    if not files:
        raise ValueError("The binary hash manifest is empty")

    created = dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z")
    return {
        "spdxVersion": "SPDX-2.3",
        "dataLicense": "CC0-1.0",
        "SPDXID": "SPDXRef-DOCUMENT",
        "name": "Antiquated Engine tracked binary inputs (draft)",
        "documentNamespace": f"https://github.com/Dadud/Antiquated-Engine-NX/spdxdocs/binary-draft-{manifest_hash}",
        "creationInfo": {
            "creators": ["Tool: generate_binary_spdx.py"],
            "created": created,
        },
        "comment": (
            "Draft file-level inventory for tracked binary inputs listed in "
            "THIRD_PARTY_BINARY_HASHES.csv. It does not identify source packages, establish "
            "provenance or license rights, inventory headers, or approve product redistribution. "
            "Unknown license and copyright evidence is intentionally NOASSERTION."
        ),
        "files": files,
        "documentDescribes": [item["SPDXID"] for item in files],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=DEFAULT_INPUT)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    document = build_document(args.input.resolve())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(document, indent=2, sort_keys=False) + "\n", encoding="utf-8")
    print(f"Wrote {len(document['files'])} tracked binary file entries to {args.output}; manifest coverage matches git")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

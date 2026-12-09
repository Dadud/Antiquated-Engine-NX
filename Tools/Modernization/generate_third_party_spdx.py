#!/usr/bin/env python3
"""Generate a file-level SPDX 2.3 draft from tracked binary and vendored-header manifests."""

import argparse
import csv
import datetime as dt
import hashlib
import json
import re
import subprocess
from pathlib import Path

from generate_third_party_header_hashes import tracked_header_paths


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BINARY_INPUT = REPO_ROOT / "docs" / "modernization" / "THIRD_PARTY_BINARY_HASHES.csv"
DEFAULT_HEADER_INPUT = REPO_ROOT / "docs" / "modernization" / "THIRD_PARTY_HEADER_HASHES.csv"
DEFAULT_OUTPUT = REPO_ROOT / "docs" / "modernization" / "THIRD_PARTY_SPDX_DRAFT.json"
SHA256_RE = re.compile(r"^[0-9a-fA-F]{64}$")
BINARY_SUFFIXES = {".lib", ".dll", ".so", ".dylib", ".a"}


def tracked_binary_paths() -> set[str]:
    result = subprocess.run(
        ["git", "-C", str(REPO_ROOT), "ls-files", "-z"],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    paths = result.stdout.decode("utf-8").split("\0")
    return {
        path.replace("\\", "/")
        for path in paths
        if path and Path(path).suffix.lower() in BINARY_SUFFIXES
    }


def read_manifest(input_path: Path, file_type: str) -> tuple[list[dict], set[str], bytes]:
    raw_manifest = input_path.read_bytes()
    files = []
    paths = set()
    ids = set()
    with input_path.open(newline="", encoding="utf-8-sig") as stream:
        reader = csv.DictReader(stream)
        expected = {"path", "size_bytes", "sha256"}
        if set(reader.fieldnames or ()) != expected:
            raise ValueError(f"Expected CSV columns {sorted(expected)}, got {reader.fieldnames}")
        for row in reader:
            relative_path = row["path"].replace("\\", "/").strip()
            digest = row["sha256"].strip().lower()
            if not relative_path or relative_path.startswith("/") or ".." in Path(relative_path).parts:
                raise ValueError(f"Unsafe or empty manifest path: {relative_path!r}")
            if relative_path in paths:
                raise ValueError(f"Duplicate manifest path: {relative_path}")
            if not SHA256_RE.fullmatch(digest):
                raise ValueError(f"Invalid SHA-256 for {relative_path}")
            try:
                size = int(row["size_bytes"])
            except (TypeError, ValueError) as exc:
                raise ValueError(f"Invalid size for {relative_path}") from exc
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
            if spdx_id in ids:
                raise ValueError(f"Duplicate SPDX file identifier for {relative_path}")
            paths.add(relative_path)
            ids.add(spdx_id)
            files.append(
                {
                    "SPDXID": spdx_id,
                    "fileName": f"./{relative_path}",
                    "fileTypes": [file_type],
                    "checksums": [{"algorithm": "SHA256", "checksumValue": digest}],
                    "licenseConcluded": "NOASSERTION",
                    "licenseInfoInFiles": ["NOASSERTION"],
                    "copyrightText": "NOASSERTION",
                }
            )
    return files, paths, raw_manifest


def build_document(binary_input: Path, header_input: Path) -> dict:
    binary_files, binary_paths, raw_binary_manifest = read_manifest(binary_input, "BINARY")
    header_files, header_paths, raw_header_manifest = read_manifest(header_input, "SOURCE")

    expected_binary_paths = tracked_binary_paths()
    if binary_paths != expected_binary_paths:
        missing = sorted(expected_binary_paths - binary_paths)
        stale = sorted(binary_paths - expected_binary_paths)
        details = []
        if missing:
            details.append(f"unlisted tracked binaries: {', '.join(missing)}")
        if stale:
            details.append(f"manifest paths not tracked by git: {', '.join(stale)}")
        raise ValueError("Binary manifest coverage mismatch: " + "; ".join(details))

    expected_header_paths = set(tracked_header_paths())
    if header_paths != expected_header_paths:
        missing = sorted(expected_header_paths - header_paths)
        stale = sorted(header_paths - expected_header_paths)
        details = []
        if missing:
            details.append(f"unlisted tracked vendored headers: {', '.join(missing)}")
        if stale:
            details.append(f"manifest headers no longer in tracked vendored roots: {', '.join(stale)}")
        raise ValueError("Header manifest coverage mismatch: " + "; ".join(details))

    if binary_paths & header_paths:
        raise ValueError("Binary and header manifests contain overlapping paths")
    files = binary_files + header_files
    if not files:
        raise ValueError("The third-party file manifests are empty")

    combined_hash = hashlib.sha256(raw_binary_manifest + b"\0" + raw_header_manifest).hexdigest()
    created = dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z")
    return {
        "spdxVersion": "SPDX-2.3",
        "dataLicense": "CC0-1.0",
        "SPDXID": "SPDXRef-DOCUMENT",
        "name": "Antiquated Engine tracked binary and vendored header files (draft)",
        "documentNamespace": f"https://github.com/Dadud/Antiquated-Engine-NX/spdxdocs/file-inventory-draft-{combined_hash}",
        "creationInfo": {
            "creators": ["Tool: generate_third_party_spdx.py"],
            "created": created,
        },
        "comment": (
            "Draft file-level inventory for tracked binaries and vendored headers listed in the paired CSV manifests. "
            "It does not identify source packages, establish provenance or license rights, or approve product redistribution. "
            "Unknown license and copyright evidence is intentionally NOASSERTION."
        ),
        "files": files,
        "documentDescribes": [item["SPDXID"] for item in files],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary-input", type=Path, default=DEFAULT_BINARY_INPUT)
    parser.add_argument("--header-input", type=Path, default=DEFAULT_HEADER_INPUT)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    document = build_document(args.binary_input.resolve(), args.header_input.resolve())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(document, indent=2, sort_keys=False) + "\n", encoding="utf-8")
    print(
        f"Wrote {len(document['files'])} tracked binary/header file entries to {args.output.resolve()}; "
        "both manifest coverages match git"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

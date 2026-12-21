#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify a Git source archive against the committed tree and public asset catalog."""

import argparse
from hashlib import file_digest, sha1, sha256
import json
from pathlib import Path
import subprocess
import tarfile
from zipfile import BadZipFile, ZipFile

from release_asset_policy import AssetPolicy, DEFAULT_CATALOG
from verify_release import (ARCHIVE_MAGIC, Budget, CHUNK, check_tree, checked_path, exclusion_hashes,
                            stock_hashes, zip_members)


def source_tree(repo, commit):
    tree = subprocess.check_output(["git", "-C", str(repo), "ls-tree", "-rz", "--full-tree", commit])
    result = {}
    for row in tree.split(b"\0")[:-1]:
        fields, name = row.split(b"\t", 1)
        mode, kind, digest = fields.split()
        if mode not in (b"100644", b"100755") or kind != b"blob":
            raise ValueError(f"Source release has a non-file Git member: {name!r}")
        result[name.decode("utf-8")] = digest.decode("ascii")
    return result


def verify_tree_members(members, expected, exclusions, asset_policy):
    assets = {}
    for name, size, stream in members:
        with stream:
            tree_digest = expected.pop(name, None)
            if tree_digest is None:
                raise ValueError(f"Unexpected source member: {name!r}")
            git_blob = sha1(f"blob {size}\0".encode("ascii"), usedforsecurity=False)
            digest = sha256()
            prefix = stream.read(32)
            if prefix.startswith(ARCHIVE_MAGIC) or name.lower().endswith((".pk3", ".zip", ".tgz", ".tar.gz")):
                raise ValueError(f"Embedded archive in source: {name!r}")
            git_blob.update(prefix)
            digest.update(prefix)
            while block := stream.read(CHUNK):
                git_blob.update(block)
                digest.update(block)
            checksum = digest.hexdigest()
            if git_blob.hexdigest() != tree_digest or checksum in exclusions:
                raise ValueError(f"Source member differs from the allowed Git blob: {name!r}")
            packaged_name = name.removeprefix("gamecode/assets/")
            if packaged_name != name and packaged_name in asset_policy.gamecode:
                origin = asset_policy.check(asset_policy.gamecode, packaged_name, checksum)
            else:
                origin = asset_policy.file(name, checksum, prefix)
            if origin:
                assets[name] = {"sha256": checksum, **origin}
    if expected:
        raise ValueError(f"Missing Git members: {', '.join(sorted(expected))}")
    return assets


def git_tar_members(archive, prefix, seen, budget):
    for entry in archive:
        if entry.isdir() and entry.name.rstrip("/") == prefix.rstrip("/"):
            continue
        if not entry.name.startswith(prefix) or not (entry.isfile() or entry.isdir()):
            raise ValueError(f"Unexpected Git tar member: {entry.name!r}")
        name = checked_path(entry.name.removeprefix(prefix), seen, directory=entry.isdir())
        if entry.isfile():
            budget.account(entry.size)
            yield name, entry.size, archive.extractfile(entry)


def verify_git_tar(path, repo, commit, prefix, exclusions, asset_policy):
    """Check the Git tar before pinned upstream originals are appended."""
    seen = {}
    expected = source_tree(repo, commit)
    count = len(expected)
    with tarfile.open(path, "r:") as archive:
        assets = verify_tree_members(git_tar_members(archive, prefix, seen, Budget()), expected,
                                    exclusions, asset_policy)
    check_tree(seen)
    return {"commit": commit, "members": count, "assets": assets}


def verify_source(path, repo, commit, exclusions, asset_policy):
    seen = {}
    expected = source_tree(repo, commit)
    count = len(expected)
    budget = Budget()
    with ZipFile(path) as archive:
        if archive.comment != commit.encode("ascii"):
            raise ValueError("Source ZIP does not identify the expected Git commit")
        assets = verify_tree_members(zip_members(archive, seen, budget), expected, exclusions, asset_policy)
    check_tree(seen)
    with path.open("rb") as stream:
        checksum = file_digest(stream, "sha256").hexdigest()
    return {"commit": commit, "members": count, "sha256": checksum, "assets": assets}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("repository", type=Path)
    parser.add_argument("commit")
    parser.add_argument("--asset-catalog", type=Path, default=DEFAULT_CATALOG)
    parser.add_argument("--excluded-sha256", type=Path, required=True)
    parser.add_argument("--ql-stock-sha256", type=Path, required=True)
    args = parser.parse_args()
    try:
        print(json.dumps(verify_source(args.archive, args.repository, args.commit,
              exclusion_hashes(args.excluded_sha256) | stock_hashes(args.ql_stock_sha256),
              AssetPolicy.from_file(args.asset_catalog)), sort_keys=True))
    except (BadZipFile, OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Source verification failed: {exc}\n")


if __name__ == "__main__":
    main()

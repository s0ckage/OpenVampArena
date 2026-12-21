"""Reconstruct the server's pure map layout from the user's local QL install."""
import json
import os
from pathlib import Path
from shutil import copyfile, copyfileobj
from tempfile import NamedTemporaryFile
from zipfile import BadZipFile, ZIP64_LIMIT, ZIP_DEFLATED, ZipFile
from zlib import error as DecompressionError
from local_asset_cache import CacheNeedsPreparation


def matches_map_pack(path, entries):
    if path.is_symlink() or not path.is_file():
        return False
    expected = [(entry.filename, entry.CRC, entry.file_size) for entry in entries]
    try:
        with ZipFile(path) as archive:
            return ([(entry.filename, entry.CRC, entry.file_size) for entry in archive.infolist()] == expected
                    and archive.testzip() is None)
    except (OSError, RuntimeError, BadZipFile, DecompressionError, EOFError):
        return False


def prepare_maps(source, base, legacy_directories=(), *, verify_only=False):
    layout = json.loads(Path(__file__).with_name("local_map_layout.json").read_text("utf8"))
    count = 0
    for filename, rows in layout.items():
        expected = [(name, int(crc)) for name, crc in (row.rsplit("|", 1) for row in rows)]
        try:
            entries = [source.getinfo(name) for name, _ in expected]
        except KeyError:
            continue
        if any(entry.CRC != crc for entry, (_, crc) in zip(entries, expected)):
            continue
        target = base / filename
        target_valid = matches_map_pack(target, entries)
        if verify_only:
            if not target_valid:
                raise CacheNeedsPreparation(f"Unverified local map package: {filename}")
            count += 1
            continue
        validated_legacy = []
        for directory in legacy_directories:
            legacy = directory / filename
            if legacy.resolve() != target.resolve() and matches_map_pack(legacy, entries):
                validated_legacy.append(legacy)
        if not target_valid:
            with NamedTemporaryFile(prefix=filename, suffix=".tmp", dir=base, delete=False) as tmp:
                path = Path(tmp.name)
            try:
                if validated_legacy:
                    copyfile(validated_legacy[0], path)
                else:
                    with ZipFile(path, "w", ZIP_DEFLATED, compresslevel=1) as archive:
                        for entry in entries:
                            # Match ZipFile's margin when the size is known at open.
                            with source.open(entry) as data, archive.open(
                                entry.filename, "w", force_zip64=entry.file_size * 21 > ZIP64_LIMIT * 20
                            ) as output:
                                copyfileobj(data, output, length=1024 * 1024)
                if not matches_map_pack(path, entries):
                    raise ValueError(f"Could not validate prepared map package: {filename}")
                os.replace(path, target)
            finally:
                path.unlink(missing_ok=True)
        count += 1
        for legacy in validated_legacy:
            try:
                legacy.unlink(missing_ok=True)
            except OSError as error:
                print(f"Legacy map package left in place: {legacy}: {error}")
    return count

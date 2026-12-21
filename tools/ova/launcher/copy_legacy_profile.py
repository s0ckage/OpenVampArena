#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Import selected files from an old profile into a portable OVA profile."""

import argparse
from contextlib import ExitStack
import errno
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import stat
import sys

CHUNK_SIZE = 1024 * 1024
RESERVED = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"}
RESERVED.update(f"{kind}{number}" for kind in ("COM", "LPT") for number in "123456789¹²³")
BAD_COMPONENT = re.compile(r'[<>:"\\|?*\x00-\x1f]')
PROFILE_SETTINGS = {"ova-profile.cfg", "q3config.cfg", "autoexec.cfg", "q3history", "qconsole.log", "servercache.dat"}
PROFILE_MEDIA = {
    "configs": {".cfg"},
    "demos": {".dm3"},
    "replays": {".ovareplay", ".ovaboards"},
    "screenshots": {".bmp", ".jpeg", ".jpg", ".png", ".tga", ".webp"},
    "videos": {".avi", ".mkv", ".mov", ".mp4", ".webm"},
    "logs": {".log", ".txt"},
}
IGNORED_FOLDERS = {
    "baseoa", "baseq3", "bin", "cache", "downloads", "launcher-assets", "program files",
    "program files (x86)", "programdata", "steam", "steamapps", "tools", "runtime", "vm",
}
DEMO_SUFFIX = re.compile(r"\.dm_\d{1,4}\Z")



def relative_parts(value):
    parts = value.split("/")
    if any(
        not part or part in (".", "..") or part.endswith((".", " "))
        or BAD_COMPONENT.search(part) or part.split(".", 1)[0].upper() in RESERVED
        for part in parts
    ):
        raise ValueError(f"Unsafe relative profile path: {value!r}")
    return parts


def is_link(info):
    return stat.S_ISLNK(info.st_mode) or bool(
        getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
    )


def regular_file(info):
    return stat.S_ISREG(info.st_mode) and not is_link(info)


if os.name == "nt":
    import ctypes
    from ctypes import wintypes
    import msvcrt

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateFileW.argtypes = (
        wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
        wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE,
    )
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = (wintypes.HANDLE,)
    kernel.CloseHandle.restype = wintypes.BOOL

    class FileInfo(ctypes.Structure):
        _fields_ = [
            ("attributes", wintypes.DWORD),
            ("creation", wintypes.FILETIME), ("access", wintypes.FILETIME), ("write", wintypes.FILETIME),
            ("volume", wintypes.DWORD), ("size_high", wintypes.DWORD), ("size_low", wintypes.DWORD),
            ("links", wintypes.DWORD), ("id_high", wintypes.DWORD), ("id_low", wintypes.DWORD),
        ]

    kernel.GetFileInformationByHandle.argtypes = (wintypes.HANDLE, ctypes.POINTER(FileInfo))
    kernel.GetFileInformationByHandle.restype = wintypes.BOOL
    READ_ATTRIBUTES, READ_DATA, WRITE_DATA = 0x80, 0x80000000, 0x40000000
    SHARE_READ, SHARE_WRITE = 1, 2
    CREATE_NEW, OPEN_EXISTING = 1, 3
    OPEN_REPARSE_POINT, BACKUP_SEMANTICS = 0x00200000, 0x02000000
    FILE_ATTRIBUTE_DIRECTORY = 0x10
    INVALID_HANDLE = wintypes.HANDLE(-1).value

    def open_windows(path, access, share, creation, directory):
        flags = OPEN_REPARSE_POINT | (BACKUP_SEMANTICS if directory else 0)
        handle = kernel.CreateFileW(str(path), access, share, None, creation, flags, None)
        if handle == INVALID_HANDLE:
            error = ctypes.get_last_error()
            if error in (2, 3):
                raise FileNotFoundError(errno.ENOENT, "Missing profile path", str(path))
            if error in (80, 183):
                raise FileExistsError(errno.EEXIST, "Profile path exists", str(path))
            raise ctypes.WinError(error)
        info = FileInfo()
        try:
            if not kernel.GetFileInformationByHandle(handle, ctypes.byref(info)):
                raise ctypes.WinError(ctypes.get_last_error())
            if info.attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT or (
                bool(info.attributes & FILE_ATTRIBUTE_DIRECTORY) != directory
            ):
                raise ValueError(f"Unexpected profile path type: {path}")
        except BaseException:
            kernel.CloseHandle(handle)
            raise
        return handle, (info.volume, info.id_high, info.id_low)

    def open_dir(stack, parent, name):
        path = parent / name
        # Denying delete sharing pins each checked ancestor until the copy completes.
        handle, identity = open_windows(path, READ_ATTRIBUTES, SHARE_READ | SHARE_WRITE, OPEN_EXISTING, True)
        stack.callback(kernel.CloseHandle, handle)
        return path, identity

    def open_file(stack, directory, name, temporary=False):
        path = directory / name
        access = READ_DATA | WRITE_DATA if temporary else READ_DATA
        handle, _ = open_windows(path, access, SHARE_READ, CREATE_NEW if temporary else OPEN_EXISTING, False)
        try:
            descriptor = msvcrt.open_osfhandle(handle, os.O_BINARY | (os.O_RDWR if temporary else os.O_RDONLY))
        except BaseException:
            kernel.CloseHandle(handle)
            raise
        return stack.enter_context(os.fdopen(descriptor, "w+b" if temporary else "rb"))

    def ensure_dir(parent, name):
        (parent / name).mkdir(exist_ok=True)

    def inspect_file(directory, name):
        return os.stat(directory / name, follow_symlinks=False)

    def publish_file(directory, temporary, destination):
        os.link(directory / temporary, directory / destination)

    def remove_temporary(directory, name):
        (directory / name).unlink()

    def open_root(stack, path):
        if not path.is_absolute() or not re.fullmatch(r"[a-zA-Z]:\\", path.anchor):
            raise ValueError("Choose an absolute profile path on a local drive")
        root, identity = open_dir(stack, Path(path.anchor), "")
        return walk_root(stack, root, identity, path.parts[1:])

else:
    def open_dir(stack, parent, name):
        descriptor = os.open(name, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=parent)
        stack.callback(os.close, descriptor)
        info = os.fstat(descriptor)
        return descriptor, (info.st_dev, info.st_ino)

    def open_file(stack, directory, name, temporary=False):
        flags = os.O_NOFOLLOW | os.O_NONBLOCK
        flags |= os.O_RDWR | os.O_CREAT | os.O_EXCL if temporary else os.O_RDONLY
        descriptor = os.open(name, flags, 0o600, dir_fd=directory)
        return stack.enter_context(os.fdopen(descriptor, "w+b" if temporary else "rb"))

    def ensure_dir(parent, name):
        try:
            os.mkdir(name, 0o700, dir_fd=parent)
        except FileExistsError:
            pass

    def inspect_file(directory, name):
        return os.stat(name, dir_fd=directory, follow_symlinks=False)

    def publish_file(directory, temporary, destination):
        os.link(temporary, destination, src_dir_fd=directory, dst_dir_fd=directory, follow_symlinks=False)

    def remove_temporary(directory, name):
        os.unlink(name, dir_fd=directory)

    def open_root(stack, path):
        if not path.is_absolute() or path.anchor != "/":
            raise ValueError("Choose an absolute profile path")
        root, identity = open_dir(stack, None, "/")
        return walk_root(stack, root, identity, path.parts[1:])


def walk_root(stack, directory, identity, parts):
    identities = [identity]
    for part in parts:
        relative_parts(part)
        directory, identity = open_dir(stack, directory, part)
        identities.append(identity)
    return directory, identities


def file_parent(stack, directory, parts, create=False):
    for part in parts[:-1]:
        if create:
            ensure_dir(directory, part)
        directory, _ = open_dir(stack, directory, part)
    return directory, parts[-1]


def exists_regular(directory, name):
    try:
        info = inspect_file(directory, name)
    except FileNotFoundError:
        return False
    if not regular_file(info):
        raise ValueError(f"Destination is not a regular profile file: {name}")
    return True


def fingerprint(info):
    return info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns


def copy_file(source, destination_dir, destination):
    before = os.fstat(source.fileno())
    if not regular_file(before):
        raise ValueError("Source is not a regular profile file")
    if exists_regular(destination_dir, destination):
        return {"result": "exists"}

    temporary = ".ova-profile-" + secrets.token_hex(16)
    created = False
    digest = hashlib.sha256()
    count = 0
    try:
        with ExitStack() as stack:
            output = open_file(stack, destination_dir, temporary, temporary=True)
            created = True
            for chunk in iter(lambda: source.read(CHUNK_SIZE), b""):
                output.write(chunk)
                digest.update(chunk)
                count += len(chunk)
            output.flush()
            os.fsync(output.fileno())
            source.seek(0)
            output.seek(0)
            while True:
                original, written = source.read(CHUNK_SIZE), output.read(CHUNK_SIZE)
                if original != written:
                    raise ValueError("Copied bytes differ from the source")
                if not original:
                    break
            if count != before.st_size or fingerprint(before) != fingerprint(os.fstat(source.fileno())):
                raise ValueError("Source changed during profile copy")
            try:
                publish_file(destination_dir, temporary, destination)
            except FileExistsError:
                if exists_regular(destination_dir, destination):
                    return {"result": "exists"}
                raise
        if os.name != "nt":
            os.fsync(destination_dir)
    finally:
        if created:
            remove_temporary(destination_dir, temporary)
    return {"result": "copied", "bytes": count, "sha256": digest.hexdigest()}


def copy_profile(source, destination, mappings):
    validated = [(old, new, relative_parts(old), relative_parts(new)) for old, new in mappings]
    targets = [new.casefold() for _, new, _, _ in validated]
    if len(set(targets)) != len(targets):
        raise ValueError("Duplicate destination profile path")

    with ExitStack() as roots:
        source_dir, source_ids = open_root(roots, Path(source))
        destination_dir, destination_ids = open_root(roots, Path(destination))
        if source_ids[-1] in destination_ids or destination_ids[-1] in source_ids:
            raise ValueError("Source and destination profile directories overlap")

        for old, new, old_parts, new_parts in validated:
            with ExitStack() as paths:
                parent, name = file_parent(paths, source_dir, old_parts)
                if not regular_file(inspect_file(parent, name)):
                    raise ValueError(f"Source is not a regular profile file: {old}")
                old_file = open_file(paths, parent, name)
                parent, name = file_parent(paths, destination_dir, new_parts, create=True)
                yield {"source": old, "destination": new, **copy_file(old_file, parent, name)}


def media_files(directory, category, prefix=()):
    for name in sorted(os.listdir(directory), key=str.casefold):
        if name.startswith(".") or name.casefold() in IGNORED_FOLDERS:
            continue
        info = inspect_file(directory, name)
        if is_link(info):
            raise ValueError(f"Linked item in the legacy {category} folder: {name}")
        path = (*prefix, name)
        if stat.S_ISDIR(info.st_mode):
            relative_parts(name)
            with ExitStack() as stack:
                child, _ = open_dir(stack, directory, name)
                yield from media_files(child, category, path)
        elif regular_file(info):
            suffix = Path(name).suffix.casefold()
            if suffix in PROFILE_MEDIA[category] or (category == "demos" and DEMO_SUFFIX.fullmatch(suffix)):
                relative_parts(name)
                yield "/".join(path)


def portable_profile_mappings(directory, stack, game=None):
    if game is None:
        matches = [name for name in os.listdir(directory) if name.casefold() == "openvamparena"]
        if len(matches) != 1:
            raise ValueError("Choose the old userdata or openvamparena profile directory")
        game = matches[0]

    profile, _ = open_dir(stack, directory, game)
    try:
        identity = inspect_file(directory, "qkey")
    except FileNotFoundError:
        pass
    else:
        if not regular_file(identity):
            raise ValueError("Invalid legacy player identity file: qkey")
        yield "qkey", "qkey"

    for name in sorted(os.listdir(profile), key=str.casefold):
        category = name.casefold()
        if category in PROFILE_SETTINGS or category.endswith(".cfg"):
            if not regular_file(inspect_file(profile, name)):
                raise ValueError(f"Invalid legacy profile file: {name}")
            target = category if category in PROFILE_SETTINGS else name
            yield f"{game}/{name}", f"openvamparena/{target}"
        elif category in PROFILE_MEDIA:
            with ExitStack() as folder:
                media, _ = open_dir(folder, profile, name)
                for relative in media_files(media, category):
                    yield f"{game}/{name}/{relative}", f"openvamparena/{category}/{relative}"


def copy_portable_profile(source, destination):
    game = None
    if source.name.casefold() == "openvamparena":
        source, game = source.parent, source.name
    with ExitStack() as stack:
        directory, _ = open_root(stack, source)
        mappings = list(portable_profile_mappings(directory, stack, game))
        if not mappings:
            raise ValueError("The selected old profile has no supported settings or media")
        yield from copy_profile(source, destination, mappings)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Explicitly selected old profile folder")
    parser.add_argument("destination", type=Path, help="Existing portable profile folder")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--file", nargs=2, action="append",
                      metavar=("OLD_RELATIVE_PATH", "NEW_RELATIVE_PATH"))
    mode.add_argument("--portable-layout", action="store_true",
                      help="Import from an old OVA profile into openvamparena/ under the destination userdata")
    args = parser.parse_args()
    try:
        copy = (copy_portable_profile(args.source, args.destination) if args.portable_layout
                else copy_profile(args.source, args.destination, args.file))
        for result in copy:
            print(json.dumps(result), flush=True)
    except (OSError, ValueError) as error:
        print(f"Portable profile copy stopped: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

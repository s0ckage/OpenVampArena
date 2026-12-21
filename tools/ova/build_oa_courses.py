"""Pack playable courses from the OpenArena 0.8.8 distribution for the client."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import sys


def build(distribution, destination):
    files = {}
    with ZipFile(distribution) as release:
        for name in sorted(release.namelist()):
            if not name.startswith("openarena-0.8.8/baseoa/") or not name.endswith(".pk3"):
                continue
            with ZipFile(BytesIO(release.read(name))) as archive:
                for member in archive.namelist():
                    path = Path(member)
                    if path.parent.as_posix() == "maps" and path.suffix.lower() in (".bsp", ".aas"):
                        files[member.lower()] = archive.read(member)
                        if path.suffix.lower() == ".bsp":
                            files["ova_provider_maps/" + path.stem.lower() + ".tag"] = b"oa"
    if not files or "maps/oa_dm1.bsp" not in files:
        raise ValueError("OpenArena stock maps missing")
    with ZipFile(destination, "w") as output:
        for name, data in sorted(files.items()):
            output.writestr(ZipInfo(name), data, compress_type=ZIP_DEFLATED)
    print(sum(name.endswith(".bsp") for name in files), "OA maps", sha256(destination.read_bytes()).hexdigest())


if __name__ == "__main__":
    build(*map(Path, sys.argv[1:]))

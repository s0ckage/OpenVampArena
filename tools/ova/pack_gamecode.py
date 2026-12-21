#!/usr/bin/env python3
"""Create a deterministic PK3 containing the matching OVA QVM modules."""
import argparse
from pathlib import Path
import struct
import zipfile
from hashlib import sha256

from release_asset_policy import AssetPolicy

MODULES = ("cgame", "qagame", "ui")
VM_MAGIC = (0x12721444, 0x12721445)


def pack(vm_dir, output):
    inputs = []
    for name in MODULES:
        module = vm_dir / f"{name}.qvm"
        data = module.read_bytes()
        if len(data) < 32 or struct.unpack_from("<I", data)[0] not in VM_MAGIC:
            raise ValueError(f"Invalid QVM: {module}")
        inputs.append((f"vm/{module.name}", data))

    assets = Path(__file__).resolve().parents[2] / "gamecode/assets"
    policy = AssetPolicy.from_file()
    runtime_shaders = {path.relative_to(assets).as_posix()
                       for path in (assets / "scripts").glob("*.shader") if path.is_file()}
    missing_shaders = sorted(runtime_shaders - policy.gamecode.keys())
    if missing_shaders:
        raise ValueError("Missing runtime shader approval: " + ", ".join(missing_shaders))
    for path in sorted(policy.gamecode):
        data = (assets / path).read_bytes()
        # Git may check out asset text with platform line endings.
        # Accept only the byte representation matching the published digest.
        if path.endswith(('.cfg', '.shader', '.skin')) and sha256(data).hexdigest() != policy.gamecode[path]["sha256"]:
            lf = data.replace(b"\r\n", b"\n")
            data = lf if sha256(lf).hexdigest() == policy.gamecode[path]["sha256"] else lf.replace(b"\n", b"\r\n")
        policy.check(policy.gamecode, path, sha256(data).hexdigest())
        inputs.append((path, data))

    with zipfile.ZipFile(output, mode="x", compression=zipfile.ZIP_DEFLATED) as package:
        for name, data in inputs:
            entry = zipfile.ZipInfo(name)
            entry.create_system = 0  # Match the qualified Windows PK3 metadata.
            entry.compress_type = zipfile.ZIP_DEFLATED
            package.writestr(entry, data)
    with zipfile.ZipFile(output) as package:
        if package.testzip() is not None:
            raise ValueError("QVM package CRC verification failed")
        for name, data in inputs:
            if package.read(name) != data:
                raise ValueError(f"QVM changed in package: {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("vm_dir", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    pack(args.vm_dir, args.output)


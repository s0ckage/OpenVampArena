# SPDX-License-Identifier: MIT
"""Add standalone editors to a clean, unsigned client staging tree."""
import argparse
from pathlib import Path
import shutil

from PIL import Image


def stage(root, art, runtime, notices):
    dest = root / "runtime"
    if not dest.is_dir() or (dest / "client-files.json").exists():
        raise ValueError("Expected an unsigned client staging tree")
    if (dest / "python").exists():
        if not runtime or not notices:
            raise ValueError("Supply Windows Python components and their notices")
        for item in ("Lib/tkinter", "Lib/PIL", "Lib/pillow-13.0.0.dist-info", "tcl",
                     "DLLs/tcl86t.dll", "DLLs/tk86t.dll", "DLLs/_tkinter.pyd"):
            source = runtime / item
            for file in source.rglob("*") if source.is_dir() else (source,):
                if file.is_symlink() or file.suffix == ".pyc":
                    raise ValueError("Invalid runtime file")
                if file.is_file():
                    path = dest / "python" / file.relative_to(runtime)
                    path.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(file, path)
        for notice in ("Pillow.txt", "tk-license.txt", "tcl-license.txt"):
            shutil.copyfile(notices / notice, root / "LICENSES" / notice)
    if (dest / "python").exists():
        shutil.copyfile(Path(__file__).resolve().parents[3] / "code/win32/openvamparena.ico", dest / "editor.ico")
    shutil.copyfile(Path(__file__).resolve().parents[3] / "code/qcommon/graphics_profiles.def", dest / "graphics_profiles.def")
    shutil.copyfile(Path(__file__).with_name("desktop_editor.py"), dest / "desktop_editor.py")
    shutil.copyfile(Path(__file__).with_name("highlight_export.py"), dest / "highlight_export.py")
    shutil.copyfile(Path(__file__).with_name("cvars.json"), dest / "cvars.json")
    with Image.open(art) as image:
        image.convert("RGB").save(dest / "launcher/assets/rocket.bmp")
    shutil.copyfile(Path(__file__).with_name("Desktop.txt"), root / "LICENSES/Desktop.txt")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("root", "art", "--runtime", "--notices"):
        parser.add_argument(arg, type=Path)
    stage(**vars(parser.parse_args()))

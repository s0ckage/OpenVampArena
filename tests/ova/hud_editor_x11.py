#!/usr/bin/env python3
"""Exercise the HUD editor with X11 input in an isolated Xvfb game session."""

import argparse
import ctypes as C
import json
from pathlib import Path
import re
import socket
import struct
import sys
import time
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "ova"))
from check_reference_client import CLIENT_BEGIN, logfile, read_log, spawn, stop
from check_reference_game import free_port, sha256


class XImage(C.Structure):
    _fields_ = [(name, C.c_int) for name in ("width", "height", "xoffset", "format")] + [
        ("data", C.c_void_p),
    ] + [(name, C.c_int) for name in ("byte_order", "bitmap_unit", "bitmap_bit_order", "bitmap_pad",
                                      "depth", "bytes_per_line", "bits_per_pixel")] + [
        (name, C.c_ulong) for name in ("red_mask", "green_mask", "blue_mask")]


class XInput:
    def __init__(self, xtst):
        xlib = C.CDLL("libX11.so.6")
        xtest = C.CDLL(str(xtst))
        display = C.c_void_p
        window = C.c_ulong
        unsigned = C.c_uint
        uint_ptr = C.POINTER(unsigned)
        win_ptr = C.POINTER(window)
        specs = (
            (xlib, "XOpenDisplay", [C.c_char_p], display),
            (xlib, "XDefaultRootWindow", [display], window),
            (xlib, "XQueryTree", [display, window, win_ptr, win_ptr, C.POINTER(win_ptr), uint_ptr], C.c_int),
            (xlib, "XFetchName", [display, window, C.POINTER(C.c_void_p)], C.c_int),
            (xlib, "XFree", [C.c_void_p], C.c_int),
            (xlib, "XSetInputFocus", [display, window, C.c_int, C.c_ulong], C.c_int),
            (xlib, "XStringToKeysym", [C.c_char_p], C.c_ulong),
            (xlib, "XKeysymToKeycode", [display, C.c_ulong], C.c_uint8),
            (xlib, "XFlush", [display], C.c_int),
            (xlib, "XGetGeometry", [display, window, win_ptr, C.POINTER(C.c_int), C.POINTER(C.c_int),
                                    uint_ptr, uint_ptr, uint_ptr, uint_ptr], C.c_int),
            (xlib, "XGetImage", [display, window, C.c_int, C.c_int, unsigned, unsigned,
                                 C.c_ulong, C.c_int], C.POINTER(XImage)),
            (xlib, "XDestroyImage", [C.POINTER(XImage)], C.c_int),
            (xlib, "XCloseDisplay", [display], C.c_int),
            (xtest, "XTestFakeRelativeMotionEvent", [display, C.c_int, C.c_int, C.c_ulong], C.c_int),
            (xtest, "XTestFakeButtonEvent", [display, unsigned, C.c_int, C.c_ulong], C.c_int),
            (xtest, "XTestFakeKeyEvent", [display, unsigned, C.c_int, C.c_ulong], C.c_int),
        )
        for library, name, arguments, result in specs:
            method = getattr(library, name)
            method.argtypes = arguments
            method.restype = result
        self.x = xlib
        self.xt = xtest
        self.display = xlib.XOpenDisplay(None)
        if not self.display:
            raise RuntimeError("No X11 display")
        self.root = xlib.XDefaultRootWindow(self.display)

    def close(self):
        self.x.XCloseDisplay(self.display)

    def game_window(self):
        root, parent = C.c_ulong(), C.c_ulong()
        windows = C.POINTER(C.c_ulong)()
        count = C.c_uint()
        assert self.x.XQueryTree(self.display, self.root, C.byref(root), C.byref(parent),
                                 C.byref(windows), C.byref(count))
        try:
            for i in range(count.value):
                name = C.c_void_p()
                if self.x.XFetchName(self.display, windows[i], C.byref(name)) and name.value:
                    try:
                        if b"openvamparena" in C.string_at(name).lower():
                            self.x.XSetInputFocus(self.display, windows[i], 2, 0)
                            self.x.XFlush(self.display)
                            return windows[i]
                    finally:
                        self.x.XFree(name)
        finally:
            if windows:
                self.x.XFree(windows)
        raise RuntimeError("Game window missing")

    def press(self, key, repeat=1):
        code = self.x.XKeysymToKeycode(self.display, self.x.XStringToKeysym(key.encode("ascii")))
        assert code
        for _ in range(repeat):
            assert self.xt.XTestFakeKeyEvent(self.display, code, 1, 0)
            assert self.xt.XTestFakeKeyEvent(self.display, code, 0, 35)
            self.x.XFlush(self.display)
            time.sleep(.09)

    def move(self, dx, dy):
        assert self.xt.XTestFakeRelativeMotionEvent(self.display, dx, dy, 0)
        self.x.XFlush(self.display)
        time.sleep(.6)

    def click(self):
        assert self.xt.XTestFakeButtonEvent(self.display, 1, 1, 0)
        assert self.xt.XTestFakeButtonEvent(self.display, 1, 0, 60)
        self.x.XFlush(self.display)

    def button_brightness(self, window, x, y):
        image = self.x.XGetImage(self.display, window, x, y, 1, 1, C.c_ulong(-1).value, 2)
        assert image
        try:
            view = image.contents
            assert (view.byte_order, view.bits_per_pixel, view.red_mask) == (0, 32, 0xff0000)
            return sum(C.string_at(view.data, 3))
        finally:
            self.x.XDestroyImage(image)

    def screenshot(self, window, output, dimensions):
        root = C.c_ulong()
        x, y = C.c_int(), C.c_int()
        width, height, border, depth = (C.c_uint() for _ in range(4))
        assert self.x.XGetGeometry(self.display, window, C.byref(root), C.byref(x), C.byref(y),
                                   C.byref(width), C.byref(height), C.byref(border), C.byref(depth))
        w, h = width.value, height.value
        assert (w, h) == dimensions
        image = self.x.XGetImage(self.display, window, 0, 0, w, h, C.c_ulong(-1).value, 2)
        assert image
        try:
            view = image.contents
            assert (view.byte_order, view.bits_per_pixel, view.red_mask, view.green_mask, view.blue_mask) == (
                0, 32, 0xff0000, 0xff00, 0xff)
            pixels = C.string_at(view.data, view.bytes_per_line * h)
            scan = bytearray()
            for row in range(h):
                line = pixels[row * view.bytes_per_line:row * view.bytes_per_line + 4 * w]
                rgb = bytearray(3 * w)
                rgb[0::3], rgb[1::3], rgb[2::3] = line[2::4], line[1::4], line[0::4]
                scan.extend(b"\0" + rgb)
            def chunk(name, data):
                payload = name + data
                return struct.pack(">I", len(data)) + payload + struct.pack(">I", zlib.crc32(payload))
            output.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                               chunk(b"IDAT", zlib.compress(scan)) + chunk(b"IEND", b""))
        finally:
            self.x.XDestroyImage(image)


def wait_for(probe, timeout, description):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        result = probe()
        if result:
            return result
        time.sleep(.2)
    raise RuntimeError(description)


def read_profile(home):
    config = read_log(home / "openvamparena" / "q3config.cfg")
    match = re.search(r'^seta cg_hudProfile "([1-4])"', config, re.M | re.I)
    if not match:
        return None
    slot = match[1]
    profile = re.search(rf'^seta cg_hudLayout{slot} "(v[12][0-9a-f]+)"', config, re.M | re.I)
    if not profile:
        return None
    first = profile[1][2:11]
    return {"slot": int(slot), "health_x": int(first[:3], 16) - 640, "health_y": int(first[3:6], 16) - 480,
            "health_scale": int(first[6:8], 16), "health_visible": first[8] == "1", "encoded": profile[1]}


def run(args):
    args.output.mkdir(parents=True)
    game = args.bin / "openvamparena.x64"
    server_dir = args.server_base or args.bin
    server_bin = server_dir / "openvamparena.ded.x64"
    port = free_port()
    shared = ["+set", "fs_game", "openvamparena", "+set", "fs_basegame", "baseoa",
              "+set", "ova_namePromptDone", "1", "+set", "ova_assetSetupDone", "1",
              "+set", "sv_public", "0", "+set", "net_ip", "127.0.0.1",
              "+set", "protocol", "71", "+set", "net_enabled", "1", "+set", "logfile", "2"]
    server_home = args.output / "server"
    home = args.output / "client"
    server_home.mkdir()
    home.mkdir()
    server = spawn([str(server_bin), *shared, "+set", "fs_basepath", str(args.server_base or args.base), "+set", "fs_homepath", str(server_home), "+set", "net_port", str(port),
                    "+set", "sv_pure", "1", "+set", "g_gametype", "0", "+set", "g_doWarmup", "0",
                    "+set", "bot_enable", "0", "+map", "oacmpdm1"], server_dir, args.output / "server.log")
    dimensions = (640, 480)
    client = None
    x11 = None
    # Emulated software renderers may take tens of seconds for a complete frame.
    frame_timeout = 90
    pictures = {}
    active_renderers = {}
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.settimeout(.3)
            def ready():
                probe.sendto(b"\xff\xff\xff\xffgetinfo ova-hud-editor", ("127.0.0.1", port))
                try:
                    packet, _ = probe.recvfrom(2048)
                    return b"\\mapname\\oacmpdm1" in packet
                except (TimeoutError, ConnectionResetError):
                    return False
            wait_for(ready, 45, "Dedicated did not start")
        command = [str(game), *shared, "+set", "fs_basepath", str(args.base), "+set", "fs_homepath", str(home), "+set", "cl_renderer", args.renderer,
                   "+set", "r_fullscreen", "0", "+set", "r_mode", "-1", "+set", "r_customwidth", "640",
                   "+set", "r_customheight", "480", "+set", "s_initsound", "0", "+set", "com_maxfps", "125",
                   "+set", "cg_drawFPS", "0", "+bind", "F8", "ui_ova_preferences 1", "+bind", "F10", "hudedit",
                   "+connect", f"127.0.0.1:{port}"]
        x11 = XInput(args.xtst)

        def start_client(name, player):
            before = len(CLIENT_BEGIN.findall(read_log(logfile(server_home))))
            process = spawn([*command, "+set", "name", player], args.bin, args.output / f"{name}.log")
            try:
                wait_for(lambda: len(CLIENT_BEGIN.findall(read_log(logfile(server_home)))) > before, 110,
                         f"{name} did not join")
                wait_for(lambda: f"{player}^7 connected (Unknown)" in read_log(logfile(home)), 40,
                         f"{name} did not render the live game")
                active = re.findall(r"^Active renderer: (\w+) on ([^\r\n]+)", read_log(logfile(home)), re.M)
                if not active or active[-1][0] != args.renderer:
                    raise RuntimeError(f"{name}: requested {args.renderer}, active renderer {active[-1:]}")
                active_renderers[name] = active[-1]
                time.sleep(3)
                return process, x11.game_window()
            except BaseException:
                stop(process)
                raise

        def capture(name):
            time.sleep(3)
            path = args.output / f"{name}.png"
            x11.screenshot(window, path, dimensions)
            pictures[name] = sha256(path)

        def editor_visible():
            # Fixed 640x480 HUD fixture: the D in "Drag or arrows" spans these
            # three bright strokes and the surrounding dark editor overlay.
            return (min(x11.button_brightness(window, x, y)
                        for x, y in ((65, 225), (65, 230), (70, 230))) > 470
                    and x11.button_brightness(window, 63, 224) < 180)

        client, window = start_client("first-client", "OvaHudFirst")
        capture("default")
        x11.press("F8")
        # The first settings frame can arrive late on the software renderers.
        wait_for(lambda: 85 <= x11.button_brightness(window, 145, 425) <= 110
                 and 95 <= x11.button_brightness(window, 55, 425) <= 125,
                 frame_timeout, "HUD settings footer did not appear")
        capture("hud-options")
        # Move the in-game cursor to its top-left bound before targeting the
        # visible footer. Split movement to stay inside the grabbed X11 window.
        for _ in range(6):
            x11.move(-140, -100)
        for dx, dy in ((96, 100), (96, 100), (0, 100), (0, 100), (0, 36)):
            x11.move(dx, dy)
        capture("hud-options-focused")
        x11.click()
        wait_for(editor_visible, frame_timeout, "Menu button did not open the live HUD editor")
        capture("editor")
        x11.press("Right", 12)
        x11.press("equal")
        x11.press("2")
        capture("edited-draft")
        x11.press("Return")
        saved = wait_for(lambda: read_profile(home), frame_timeout, "HUD profile did not save during play")
        assert (saved["slot"], saved["health_x"], saved["health_scale"]) == (2, 12, 105), saved
        capture("edited")
        stop(client)
        client, window = start_client("restarted-client", "OvaHudRestart")
        capture("restarted")
        assert read_profile(home) == saved
        x11.press("F10")
        wait_for(editor_visible, frame_timeout, "HUD editor did not reopen after restart")
        capture("reopened-editor")
        x11.press("Right")
        x11.press("s")

        def read_nudged():
            profile = read_profile(home)
            return profile if profile and profile["health_x"] == saved["health_x"] + 1 else None

        nudged = wait_for(read_nudged, frame_timeout, "Restarted editor did not load the saved layout")
        assert (nudged["slot"], nudged["health_scale"]) == (saved["slot"], saved["health_scale"])
        x11.press("r")
        capture("reset-draft")
        x11.press("Return")
        def read_reset():
            profile = read_profile(home)
            return profile if profile and profile["health_x"] == 0 else None

        reset = wait_for(read_reset, frame_timeout, "Reset profile did not save during play")
        assert reset["health_scale"] == 100 and reset["health_visible"]
        capture("reset")
        result = {
            "scope": "Linux Xvfb HUD menu entry, editor and profile persistence",
            "renderer": args.renderer,
            "active_renderers": active_renderers,
            "engine_sha256": sha256(game),
            "server_sha256": sha256(server_bin),
            "saved": saved,
            "reloaded_and_moved": nudged,
            "reset": reset,
            "screenshots": pictures,
        }
        (args.output / "result.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        print(json.dumps(result, indent=2))
    finally:
        if client is not None:
            stop(client)
        if x11 is not None:
            x11.close()
        stop(server)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("bin", "base", "output", "xtst"):
        parser.add_argument(name, type=lambda value: Path(value).resolve())
    parser.add_argument("--server-base", type=lambda value: Path(value).resolve(),
                        help="Freshly extracted dedicated archive with its own binary and game files")
    parser.add_argument("--renderer", choices=("opengl", "opengl2", "vulkan"), default="opengl")
    run(parser.parse_args())

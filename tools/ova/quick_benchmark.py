"""Run the fixed Windows RX 5700 regression matrix in isolated profiles."""

import argparse
import csv
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
import math
import os
from pathlib import Path
import re
import statistics
import subprocess
import time


MATRIX = {
    "01": ("vulkan", 250, False), "02": ("vulkan", 500, False),
    "03": ("vulkan", 0, False), "04": ("vulkan", 0, True),
    "05": ("opengl2", 250, False), "06": ("opengl2", 500, False),
    "07": ("opengl2", 0, False), "08": ("opengl2", 0, True),
    "09": ("opengl", 0, False),
}
WARMUP_SECONDS = 5
MEASURE_SECONDS = 20
RESOLUTION = (1920, 1080)
COLUMNS = (
    "test attempt status renderer fps_limit effects fps low_1_percent "
    "frame_p50_ms frame_p95_ms frame_p99_ms frame_max_ms cpu_p50_ms gpu_p50_ms "
    "present_p50_ms present_p99_ms ram_mib vram_mib frames engine_frames engine_fps duration_s "
    "fps_change_pct p99_change_pct gpu_change_pct warnings trace reason"
).split()
BLOCKING_PREFIXES = (
    "qemu-system", "virtualboxvm", "vboxheadless", "vmware-vmx", "vmwp.", "vmmem",
    "msbuild.", "cl.", "link.", "clang.", "clang-cl.", "lld.", "gcc.", "cc1",
    "make.", "ninja.", "cmake.", "rustc.", "glslang.", "glslangvalidator.",
)
COMMON = {
    "com_busyWait": 0, "com_maxfpsUnfocused": 0, "com_maxfpsMinimized": 0,
    "com_zoneMegs": 256, "r_mode": -1, "r_customwidth": 1920,
    "r_customheight": 1080, "r_fullscreen": 1, "r_swapInterval": 0,
    "r_ext_multisample": 4, "r_fbo": 1, "r_postProcess": 1, "r_frameTraceCalibrate": 0,
    "cg_fov": 90, "cg_drawGun": 1, "cg_draw2D": 0, "cl_ovaReplayHUD": 0,
    "cl_ovaReplayThirdPerson": 0,
    "s_initsound": 0, "developer": 1, "net_enabled": 0, "in_mouse": -1,
    "ova_launcherProvider": "oa", "ova_assetMode": "oa", "logfile": 2,
}
FEATURES = {
    "r_hdr": 1, "r_bloom": 1, "r_colorGrade": 4, "r_adaptiveSharpening": 1,
    "r_flares": 1, "r_pbr": 1, "r_specularMapping": 1, "r_normalMapping": 1,
    "r_parallaxMapping": 1, "r_materialAO": 1, "r_cubeMapping": 1,
    "r_dynamiclight": 1, "r_emissiveMapping": 1, "r_ext_texture_filter_anisotropic": 1,
}
RENDERER_FEATURES = {
    "vulkan": dict.fromkeys((
        "r_vkDepthOfField", "r_vkDepthHaze", "r_vkSunRays", "r_vkContactShadows",
        "r_vkMotionBlur", "r_vkScreenSpaceReflections", "r_vkSSAO", "r_vkToneMap",
    ), 1),
    "opengl2": dict.fromkeys((
        "r_depthOfField", "r_depthHaze", "r_motionBlur", "r_screenSpaceReflections",
        "r_ssao", "r_toneMap", "r_drawSunRays",
    ), 1),
    "opengl": {},
}
ACTIVE_EFFECTS = {
    "vulkan": (
        "r_vkDepthOfFieldActive r_vkDepthHazeActive r_vkSunRaysActive "
        "r_vkContactShadowsActive r_vkBloomActive r_vkColorGradeActive "
        "r_vkSharpeningActive r_vkToneMapActive r_vkFloatHDRActive "
        "r_vkMotionBlurActive r_vkReflectionsActive r_vkSSAOActive "
        "r_vkMaterialAOActive r_vkWorldProbeActive r_vkModelProbeActive"
    ).split(),
    "opengl2": (
        "r_gl2DepthOfFieldActive r_gl2DepthHazeActive r_gl2BloomActive "
        "r_gl2ColorGradeActive r_gl2SharpeningActive r_gl2ToneMapActive "
        "r_gl2MotionBlurActive r_gl2ReflectionsActive r_gl2SsaoActive "
        "r_gl2SsrMaterialActive r_gl2SpecularMapActive"
    ).split(),
    "opengl": ["r_gl1BloomActive"],
}


class InvalidRun(RuntimeError):
    pass


def need(condition, reason):
    if not condition:
        raise InvalidRun(reason)


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def read_log(path):
    return path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""


def cvar(log, name):
    values = re.findall(r'"' + re.escape(name) + r'" is:"([^"]*)"', log, re.IGNORECASE)
    need(values, f"No runtime readback for {name}")
    return re.sub(r"\^[0-9]", "", values[-1])


def percentile(sorted_values, percentile_value):
    return sorted_values[max(0, math.ceil(len(sorted_values) * percentile_value) - 1)]


class ProcessEntry(C.Structure):
    _fields_ = [
        ("size", W.DWORD), ("usage", W.DWORD), ("pid", W.DWORD), ("heap", C.c_size_t),
        ("module", W.DWORD), ("threads", W.DWORD), ("parent", W.DWORD),
        ("priority", W.LONG), ("flags", W.DWORD), ("name", W.WCHAR * 260),
    ]


class MemoryCounters(C.Structure):
    _fields_ = [("size", W.DWORD), ("faults", W.DWORD)] + [
        (key, C.c_size_t) for key in (
            "peak_working_set", "working_set", "peak_paged", "paged",
            "peak_nonpaged", "nonpaged", "pagefile", "peak_pagefile",
        )
    ]


class PdhValue(C.Structure):
    _fields_ = [("status", W.DWORD), ("large", C.c_longlong)]


class PdhItem(C.Structure):
    _fields_ = [("name", W.LPWSTR), ("value", PdhValue)]


class Windows:
    def __init__(self):
        self.kernel = C.WinDLL("kernel32", use_last_error=True)
        self.user = C.WinDLL("user32", use_last_error=True)
        self.graphics = C.WinDLL("gdi32")
        self.pdh = C.WinDLL("pdh")
        self.callback = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        self.kernel.CreateToolhelp32Snapshot.argtypes = (W.DWORD, W.DWORD)
        self.kernel.CreateToolhelp32Snapshot.restype = W.HANDLE
        for name in ("Process32FirstW", "Process32NextW"):
            getattr(self.kernel, name).argtypes = (W.HANDLE, C.POINTER(ProcessEntry))
        self.kernel.CloseHandle.argtypes = (W.HANDLE,)
        self.kernel.K32GetProcessMemoryInfo.argtypes = (W.HANDLE, C.POINTER(MemoryCounters), W.DWORD)
        self.user.EnumWindows.argtypes = (self.callback, W.LPARAM)
        self.user.EnumChildWindows.argtypes = (W.HWND, self.callback, W.LPARAM)
        self.user.GetWindowThreadProcessId.argtypes = (W.HWND, C.POINTER(W.DWORD))
        self.user.GetClassNameW.argtypes = (W.HWND, W.LPWSTR, C.c_int)
        self.user.IsWindowVisible.argtypes = (W.HWND,)
        self.user.GetWindowLongW.argtypes = (W.HWND, C.c_int)
        self.user.GetForegroundWindow.restype = W.HWND
        self.user.SetForegroundWindow.argtypes = (W.HWND,)
        self.user.ShowWindow.argtypes = (W.HWND, C.c_int)
        self.user.GetClientRect.argtypes = (W.HWND, C.POINTER(W.RECT))
        self.user.GetDC.argtypes = (W.HWND,)
        self.user.GetDC.restype = W.HDC
        self.user.ReleaseDC.argtypes = (W.HWND, W.HDC)
        self.graphics.GetDeviceCaps.argtypes = (W.HDC, C.c_int)
        self.user.SendMessageTimeoutW.argtypes = (
            W.HWND, W.UINT, W.WPARAM, W.LPARAM, W.UINT, W.UINT, C.POINTER(C.c_size_t),
        )
        self.user.PostMessageW.argtypes = (W.HWND, W.UINT, W.WPARAM, W.LPARAM)
        self.pdh.PdhOpenQueryW.argtypes = (W.LPCWSTR, C.c_size_t, C.POINTER(W.HANDLE))
        self.pdh.PdhAddEnglishCounterW.argtypes = (W.HANDLE, W.LPCWSTR, C.c_size_t, C.POINTER(W.HANDLE))
        self.pdh.PdhCollectQueryData.argtypes = (W.HANDLE,)
        self.pdh.PdhGetFormattedCounterArrayW.argtypes = (
            W.HANDLE, W.DWORD, C.POINTER(W.DWORD), C.POINTER(W.DWORD), C.c_void_p,
        )
        self.pdh.PdhCloseQuery.argtypes = (W.HANDLE,)
        self.user.SetProcessDPIAware()

    def processes(self):
        handle = self.kernel.CreateToolhelp32Snapshot(2, 0)
        if handle == C.c_void_p(-1).value:
            raise C.WinError(C.get_last_error())
        try:
            entry = ProcessEntry(size=C.sizeof(ProcessEntry))
            more = self.kernel.Process32FirstW(handle, C.byref(entry))
            while more:
                yield entry.pid, entry.name.lower()
                more = self.kernel.Process32NextW(handle, C.byref(entry))
        finally:
            self.kernel.CloseHandle(handle)

    def check_host(self, pid=None):
        busy = [name for current, name in self.processes() if current != pid and
                (name.startswith(BLOCKING_PREFIXES) or name.startswith("openvamparena"))]
        need(not busy, "Conflicting workload: " + ", ".join(busy))

    def classname(self, hwnd):
        value = C.create_unicode_buffer(128)
        self.user.GetClassNameW(hwnd, value, len(value))
        return value.value.lower()

    def windows(self, pid):
        game, edit = [], []

        @self.callback
        def child(hwnd, _):
            if self.classname(hwnd) == "edit" and not self.user.GetWindowLongW(hwnd, -16) & 0x800:
                edit.append(hwnd)
            return True

        @self.callback
        def visit(hwnd, _):
            owner = W.DWORD()
            self.user.GetWindowThreadProcessId(hwnd, C.byref(owner))
            if owner.value == pid:
                name = self.classname(hwnd)
                if "openvamparena" in name and self.user.IsWindowVisible(hwnd):
                    game.append(hwnd)
                elif name == "q3 winconsole":
                    self.user.EnumChildWindows(hwnd, child, 0)
            return True

        self.user.EnumWindows(visit, 0)
        if game and edit:
            return game[0], edit[0]
        return None

    def prepare_window(self, hwnd):
        if self.user.GetForegroundWindow() != hwnd:
            self.user.ShowWindow(hwnd, 9)
            self.user.keybd_event(18, 0, 0, 0)
            self.user.SetForegroundWindow(hwnd)
            self.user.keybd_event(18, 0, 2, 0)
        rect = W.RECT()
        need(self.user.GetClientRect(hwnd, C.byref(rect)), "Cannot inspect the game window")
        need((rect.right, rect.bottom) == RESOLUTION, f"Unexpected viewport {rect.right}x{rect.bottom}")
        self.check_focus(hwnd)

    def check_focus(self, hwnd):
        current = self.user.GetForegroundWindow()
        if current != hwnd:
            owner = W.DWORD()
            self.user.GetWindowThreadProcessId(current, C.byref(owner))
            name = next((name for pid, name in self.processes() if pid == owner.value), "unknown")
            raise InvalidRun(f"Game lost foreground focus to {name} ({self.classname(current)})")

    def refresh_rate(self, hwnd=None):
        dc = self.user.GetDC(hwnd)
        need(dc, "Cannot read monitor refresh rate")
        try:
            refresh = self.graphics.GetDeviceCaps(dc, 116)
            need(refresh > 1, "Monitor refresh rate unavailable")
            return refresh
        finally:
            self.user.ReleaseDC(hwnd, dc)

    def send(self, edit, command):
        value = C.create_unicode_buffer(command)
        result = C.c_size_t()
        written = self.user.SendMessageTimeoutW(edit, 12, 0, C.addressof(value), 2, 1000, C.byref(result))
        need(written and result.value and self.user.PostMessageW(edit, 0x102, 13, 1),
             f"Engine did not accept console command {command}")

    def memory(self, process):
        working_set = MemoryCounters(size=C.sizeof(MemoryCounters))
        need(self.kernel.K32GetProcessMemoryInfo(W.HANDLE(int(process._handle)), C.byref(working_set),
                                                 C.sizeof(working_set)), "RAM counter unavailable")
        query, counter = W.HANDLE(), W.HANDLE()
        need(self.pdh.PdhOpenQueryW(None, 0, C.byref(query)) == 0, "Cannot open Windows GPU performance query")
        try:
            instance = rf"\GPU Process Memory(pid_{process.pid}_*)\Dedicated Usage"
            need(self.pdh.PdhAddEnglishCounterW(query, instance, 0, C.byref(counter)) == 0,
                 "Dedicated GPU memory counter unavailable")
            need(self.pdh.PdhCollectQueryData(query) == 0, "Cannot sample dedicated GPU memory")
            size, count = W.DWORD(), W.DWORD()
            self.pdh.PdhGetFormattedCounterArrayW(counter, 0x400, C.byref(size), C.byref(count), None)
            need(size.value, "No dedicated GPU memory process instances")
            buffer = C.create_string_buffer(size.value)
            need(self.pdh.PdhGetFormattedCounterArrayW(counter, 0x400, C.byref(size), C.byref(count), buffer) == 0,
                 "Cannot read dedicated GPU memory")
            items = C.cast(buffer, C.POINTER(PdhItem))
            values = [items[i].value.large for i in range(count.value) if items[i].value.status in (0, 1)]
            need(values and sum(values) > 0, "No nonzero dedicated GPU memory readback")
            return round(working_set.working_set / 2**20, 2), round(sum(values) / 2**20, 2)
        finally:
            self.pdh.PdhCloseQuery(query)


def wait_for(process, callback, seconds, description):
    until = time.monotonic() + seconds
    while time.monotonic() < until and process.poll() is None:
        result = callback()
        if result:
            return result
        time.sleep(.08)
    raise InvalidRun(description)


def settings(renderer, cap, effects):
    switches = FEATURES | RENDERER_FEATURES[renderer]
    configured = {name: enabled if effects else 0 for name, enabled in switches.items()}
    configured.update(COMMON, cl_renderer=renderer, com_maxfps=cap)
    if renderer == "opengl2":
        configured.update(r_ext_multisample=0, r_ext_framebuffer_object=1, r_ext_framebuffer_multisample=4)
    configured.update({
        "r_vkHalfDof": 0, "r_bloom_intensity": .25, "r_bloomStrength": .175,
        "r_autoExposure": int(effects), "r_depthOfFieldStrength": 50,
        "r_depthHazeStrength": 50, "r_sunRayStrength": 50, "r_motionBlurStrength": 50,
        "r_screenSpaceReflectionStrength": 50, "r_ssaoStrength": 50,
        "r_contactShadowStrength": 50, "r_flareStrength": 50, "r_sharpenStrength": 50,
        "r_ext_max_anisotropy": 8,
    })
    return configured


def read_metrics(path):
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    need(len(rows) >= 100, "Insufficient frame samples")
    need(all(row["focused"] == "1" for row in rows), "Engine recorded unfocused frames")
    need(all(int(row["qpc_frequency_hz"]) > 0 for row in rows), "QPC clock metadata unavailable")
    duration = (int(rows[-1]["start_us"]) - int(rows[0]["start_us"])) / 1e6
    need(MEASURE_SECONDS <= duration <= MEASURE_SECONDS + .12,
         f"Unexpected native trace duration {duration:.4f}s")
    need(not any(int(row["vk_recreate_begin_us"]) >= 0 for row in rows), "Vulkan swapchain changed mid-run")
    presented = [row for row in rows if int(row["present_begin_us"]) >= 0 and int(row["present_end_us"]) >= 0]
    need(len(presented) >= 100, "Insufficient Present timing coverage")
    stamps = [int(row["start_us"]) + int(row["present_end_us"]) for row in presented]
    intervals = sorted(end - start for start, end in zip(stamps, stamps[1:]))
    need(intervals[0] > 0, "Non-positive presentation interval")
    work = sorted(int(row["work_us"]) for row in presented)
    gpu = sorted(int(row["gpu_ns"]) for row in presented if int(row["gpu_ns"]) >= 0)
    present = sorted(int(row["present_end_us"]) - int(row["present_begin_us"]) for row in presented)
    need(len(gpu) >= (len(presented) * .95), "Incomplete native GPU-timestamp coverage on presented frames")
    need(present[0] >= 0, "Invalid Present timing")
    return dict(
        fps=round(1e6 / statistics.mean(intervals), 3),
        low_1_percent=round(1e6 / statistics.mean(intervals[-math.ceil(len(intervals) / 100):]), 3),
        frame_p50_ms=percentile(intervals, .50) / 1000, frame_p95_ms=percentile(intervals, .95) / 1000,
        frame_p99_ms=percentile(intervals, .99) / 1000, frame_max_ms=intervals[-1] / 1000,
        cpu_p50_ms=percentile(work, .50) / 1000, gpu_p50_ms=percentile(gpu, .50) / 1e6,
        present_p50_ms=percentile(present, .50) / 1000, present_p99_ms=percentile(present, .99) / 1000,
        frames=len(intervals), engine_frames=len(rows) - 1,
        engine_fps=round((len(rows) - 1) / duration, 3), duration_s=round(duration, 6),
    )


def run_trial(win, engine, base, reference, root, number, attempt, refresh):
    renderer, cap, effects = MATRIX[number]
    result = dict(test=number, attempt=attempt, renderer=renderer, fps_limit=cap, effects=int(effects))
    home = root / f"{number}-{attempt}"
    game = home / "openvamparena"
    (game / "replays").mkdir(parents=True)
    (game / "q3config.cfg").write_text(
        'seta ova_assetSetupDone 1\nseta ova_namePromptDone 1\nseta ova_titleIntroDone 1\n', encoding="ascii")
    (game / "replays/quickbench.ovareplay").write_bytes(reference["demo"].read_bytes())
    (game / reference["map"].name).write_bytes(reference["map"].read_bytes())
    opts = settings(renderer, cap, effects)
    opts.update(fs_basepath=base, fs_homepath=home, fs_homeconfigpath=home,
                fs_homedatapath=home, fs_homestatepath=home, fs_basegame="baseoa", fs_game="openvamparena")
    argv = [str(engine), *(token for name, value in opts.items() for token in ("+set", name, str(value))),
            "+replay", "quickbench"]
    log = game / "qconsole.log"
    trace = game / "qa"
    child = None
    try:
        win.check_host()
        with (home / "stdio.log").open("wb") as stdio:
            child = subprocess.Popen(argv, cwd=engine.parent, stdout=stdio, stderr=subprocess.STDOUT,
                                     env=os.environ | {"APPDATA": str(home / "roam"),
                                                       "LOCALAPPDATA": str(home / "local")})
            hwnd, edit = wait_for(child, lambda: win.windows(child.pid), 25, "Missing game or console window")
            wait_for(child, lambda: "CL_InitCGame:" in read_log(log), 30, "Replay never loaded")
            win.prepare_window(hwnd)
            need(win.refresh_rate(hwnd) == refresh, "Monitor refresh rate changed")
            requested = ("com_maxfps", "r_ovaMSAAActive", "r_swapInterval", "r_fullscreen", "cl_renderer")
            warm_start = reference["start"]
            win.send(edit, f"replay seek {warm_start}")
            wait_for(child, lambda: f"OVA_REPLAY_VIEW: time={int(warm_start * 1000)} client=" in read_log(log),
                     4, "Warm-up replay seek failed")
            camera = reference["camera_client"]
            win.send(edit, f"replay follow {camera}; " + "; ".join(requested) + "; echo QUICK_WARMUP")
            wait_for(child, lambda: (
                "QUICK_WARMUP" in read_log(log)
                and re.search(rf"OVA_REPLAY_VIEW: time=\d+ client={camera} freecam=0", read_log(log))
            ), 4, "Reference camera was unavailable")
            config = read_log(log)
            need("RX 5700" in config and reference["map_name"] in config, "Unexpected GPU or replay map")
            expected = (str(cap), "4", "0", "1", renderer)
            need(tuple(cvar(config, name) for name in requested) == expected, "Unexpected renderer, cap, MSAA or VSync")
            if renderer == "vulkan":
                need("selected presentation mode: IMMEDIATE," in config,
                     "Vulkan did not select immediate presentation")
            warm_end = time.monotonic() + WARMUP_SECONDS
            while time.monotonic() < warm_end:
                win.check_host(child.pid)
                win.check_focus(hwnd)
                time.sleep(.2)
            win.send(edit, "; ".join(ACTIVE_EFFECTS[renderer]) + f"; replay seek {reference['start']}; "
                     f"frameTrace timed {MEASURE_SECONDS * 1000}")
            wait_for(child, lambda: "frameTrace: recording" in read_log(log), 4, "Timed frameTrace unavailable")
            markers = read_log(log)
            result["active_effects"] = {name: cvar(markers, name) for name in ACTIVE_EFFECTS[renderer]}
            view_marker = f"OVA_REPLAY_VIEW: time={int(reference['start'] * 1000)} client={camera} freecam=0"
            earlier_views = config.count(view_marker)
            memory = None
            start = time.monotonic()
            while "frameTrace: captured" not in read_log(log):
                need(child.poll() is None and time.monotonic() - start < MEASURE_SECONDS + 5,
                     "Timed capture did not complete")
                win.check_host(child.pid)
                win.check_focus(hwnd)
                if memory is None and time.monotonic() - start > MEASURE_SECONDS - 2.0:
                    memory = win.memory(child)
                time.sleep(.25)
            win.check_host(child.pid)
            win.check_focus(hwnd)
            end_log = read_log(log)
            need(end_log.count(view_marker) > earlier_views, "The pinned replay camera or measurement seek was not reached")
            time.sleep(.18)  # Allow asynchronous renderer timestamps to reach the trace.
            win.send(edit, "replay status; frameTrace save")
            wait_for(child, lambda: "frameTrace: saved" in read_log(log), 8, "Trace save failed")
            views = re.findall(r"Replay status: time=(\d+) client=(\d+) freecam=(\d+) paused=(\d+) "
                               r"end=(\d+) speed=([^ ]+)", read_log(log))
            need(views, "Replay end state unavailable")
            final_time, final_client, freecam, paused, ended, speed = views[-1]
            need(int(final_client) == camera and freecam == "0" and (paused == "0" or ended == "1")
                 and float(speed) == 1.0
                 and int(final_time) >= (reference["start"] + MEASURE_SECONDS) * 1000 - 200,
                 "Replay moved off the pinned camera or failed to play the complete clip")
            path, = trace.glob("frame-trace-*.csv")
            result.update(trace=str(path), runtime={name: cvar(config, name) for name in requested})
            need("timed capture reached sample capacity" not in end_log, "Timed trace reached its sample capacity")
            need(memory is not None, "Memory sampling window was missed")
            result.update(ram_mib=memory[0], vram_mib=memory[1])
            result.update(read_metrics(path), status="valid")
            win.send(edit, "quit")
            need(child.wait(timeout=8) == 0, "Client did not exit cleanly")
    except (InvalidRun, OSError, subprocess.TimeoutExpired, ValueError) as error:
        result.update(status="invalid", reason=str(error))
    finally:
        if child and child.poll() is None:
            child.terminate()
            child.wait(timeout=8)
    return result


def compare(results, baseline, calibration):
    previous = baseline.get(results["test"])
    if previous is None:
        results["status"] = "baseline-only"
        return set()
    warnings = set()
    results["calibration_runs"] = 1 + len(calibration)
    results["thresholds_pct"] = {}
    results["reference_metrics"] = {}
    for field, label, default, direction in (
        ("fps", "fps", .05, -1), ("frame_p99_ms", "p99", .10, 1), ("gpu_p50_ms", "gpu", .05, 1),
    ):
        values = [previous[field], *(sample[field] for sample in calibration)]
        old = statistics.median(values) if len(values) >= 3 else previous[field]
        need(old > 0, f"Invalid baseline metric {field}")
        observed = [abs(value / old - 1) for value in values]
        limit = max(default, 3 * statistics.median(observed)) if len(observed) >= 3 else default
        change = results[field] / old - 1
        results["reference_metrics"][field] = old
        results["thresholds_pct"][label] = round(limit * 100, 2)
        results[label + "_change_pct"] = round(change * 100, 2)
        if change * direction > limit:
            warnings.add(label)
    if results["frame_max_ms"] > max(previous["frame_max_ms"] * 1.5, previous["frame_max_ms"] + 2.0):
        warnings.add("spike")
    for field in ("ram_mib", "vram_mib"):
        old = previous[field]
        if results[field] - old > max(old * .10, 64):
            warnings.add(field)
    results["warnings"] = ", ".join(sorted(warnings))
    results["status"] = "warning" if warnings else "valid"
    return warnings


def load_results(record, conditions, label, source=None):
    need(record["conditions"] == conditions, f"Incompatible conditions in {label}")
    need(source is None or record["source"] == source, f"Calibration commit differs in {label}")
    return {item["test"]: item for item in record["summary"] if item["status"] in ("valid", "baseline-only")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("build", "reference", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--gpu", required=True)
    parser.add_argument("--driver", required=True)
    parser.add_argument("--test", choices=MATRIX, action="append")
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--calibration", type=Path, action="append", default=[])
    args = parser.parse_args()
    selected = list(dict.fromkeys(args.test or MATRIX))
    args.build = args.build.resolve(strict=True)
    build_files = [args.build / filename for filename in ("BUILD-INFO.json", "BUILD.json")]
    build_info = next((path for path in build_files if path.is_file()), None)
    need(build_info, "Build requires BUILD-INFO.json or BUILD.json")
    build = json.loads(build_info.read_text(encoding="utf-8-sig"))
    revision = build.get("nativeCommit") or build.get("source") or build.get("commit", "")
    need(re.fullmatch(r"[a-f0-9]{40}", revision), "Full source commit is missing from build metadata")
    need(not build.get("worktreeChanges"), "Build was compiled with local changes")
    base = args.build
    engine = next((path for path in (base / "bin/openvamparena.x64.exe", base / "openvamparena.x64.exe")
                   if path.is_file()), None)
    need(engine and (base / "openvamparena").is_dir() and (base / "baseoa").is_dir(),
         "Use a staged or extracted client with the matching gamecode and baseoa packages")
    manifest = Path(__file__).with_name("quick-benchmark-reference.json")
    ref = json.loads(manifest.read_text(encoding="utf-8-sig"))
    for key in ("demo", "map"):
        name = ref[key]["file"]
        need(Path(name).name == name, f"Invalid reference {key} path")
        path = args.reference / name
        need(path.is_file() and sha(path) == ref[key]["sha256"], f"Reference {key} differs from frozen hash")
        ref[key] = path
    win = Windows()
    win.check_host()
    refresh = win.refresh_rate()
    profile_hash = hashlib.sha256(json.dumps({n: settings(*case) for n, case in MATRIX.items()},
                                                sort_keys=True).encode()).hexdigest()
    conditions = dict(gpu=args.gpu, driver=args.driver, resolution=list(RESOLUTION), msaa=4, vsync=0,
                      reference_sha256=sha(manifest), profile_sha256=profile_hash,
                      refresh_hz=refresh, warmup_s=WARMUP_SECONDS, duration_s=MEASURE_SECONDS,
                      metrics_version=2)
    baseline_record = json.loads(args.baseline.read_text(encoding="utf-8-sig")) if args.baseline else None
    baseline = load_results(baseline_record, conditions, args.baseline) if baseline_record else {}
    if args.baseline:
        need(set(baseline) == set(MATRIX), "Qualified baseline must contain all nine cases")
    if args.calibration:
        need(args.baseline, "Calibration needs a qualified baseline")
    calibrations = []
    if baseline_record:
        baseline_source = baseline_record["source"]
        if args.calibration:
            calibrations = [
                load_results(json.loads(path.read_text(encoding="utf-8-sig")), conditions, path, baseline_source)
                for path in dict.fromkeys(args.calibration)
            ]
        else:
            calibrations = [
                load_results(record, conditions, "embedded baseline calibration", baseline_source)
                for record in baseline_record.get("calibration_runs", [])
            ]
    native = [engine, *(engine.parent.glob("openvamparena_*_x86_64.dll"))]
    need(len(native) == 4, "Expected three matching x64 renderer DLLs")
    report = dict(source=revision, conditions=conditions, artifacts={path.name: sha(path) for path in native},
                  baseline=str(args.baseline) if args.baseline else None,
                  calibration=[str(path) for path in args.calibration], attempts=[], summary=[])
    for path in sorted((base / "openvamparena").glob("pak_ova_gamecode*.pk3")):
        report["artifacts"][path.name] = sha(path)
    root = args.output.resolve() / f"{revision[:8]}-{time.time_ns()}"
    root.mkdir(parents=True)
    print(f"Quick benchmark {revision} in {root}", flush=True)

    def publish():
        json_pending = root / "results.json.new"
        json_pending.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        json_pending.replace(root / "results.json")
        csv_pending = root / "results.csv.new"
        with csv_pending.open("w", encoding="utf-8", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=COLUMNS, extrasaction="ignore")
            writer.writeheader()
            writer.writerows(report["attempts"])
        csv_pending.replace(root / "results.csv")

    for number in selected:
        first = run_trial(win, engine, base, ref, root, number, 1, refresh)
        report["attempts"].append(first)
        final = first
        if first["status"] == "valid":
            samples = [run[number] for run in calibrations if number in run]
            warnings = compare(first, baseline, samples)
            if warnings:
                publish()
                second = run_trial(win, engine, base, ref, root, number, 2, refresh)
                report["attempts"].append(second)
                final = second
                if second["status"] == "valid":
                    repeated = warnings & compare(second, baseline, samples)
                    second["status"] = "regression" if repeated else "transient"
                    second["confirmed_warnings"] = sorted(repeated)
        report["summary"].append(final)
        publish()
        print(f"{number} {final['status']} {final.get('confirmed_warnings', final.get('warnings', ''))} "
              f"{final.get('reason', '')}", flush=True)
        if final["status"] == "invalid":
            return 2
    return int(any(row["status"] == "regression" for row in report["summary"]))


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (InvalidRun, OSError, KeyError, ValueError) as error:
        raise SystemExit(f"Quick benchmark: {error}")

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Capture renderer and MSAA evidence from an installed Linux OVA client."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys


RENDERERS = ("vulkan", "opengl2", "opengl")
SAMPLES = (0, 2, 4, 8)
DISTANCE_MAP = "ova_qa_dof_matte_edge"
DISTANCE_FIXTURE_SHA256 = "63cf72a7dfd6660e2de7685212fb4b8e77f26d357683f5f61b460b0c0c957390"
SOFTWARE_OR_VIRTUAL = re.compile(
    r"llvmpipe|softpipe|lavapipe|swiftshader|software|virgl|vmware|virtualbox|svga",
    re.IGNORECASE,
)


def hex_digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def inspect_capture(log, screenshot, renderer, samples):
    active = re.findall(r"^Active renderer: (\S+) on (.+)$", log, re.MULTILINE)
    observed_renderer, adapter = active[-1] if active else (None, None)
    observed_samples = re.findall(r'^"r_ovaMSAAActive" is:"(\d+)', log, re.MULTILINE)
    actual_samples = int(observed_samples[-1]) if observed_samples else None
    return {
        "requested_renderer": renderer,
        "active_renderer": observed_renderer,
        "adapter": adapter,
        "software_or_virtual": bool(adapter and SOFTWARE_OR_VIRTUAL.search(adapter)),
        "requested_msaa": samples,
        "active_msaa": actual_samples,
        "map_loaded": "CL_InitCGame:" in log,
        "screenshot": screenshot.name if screenshot.is_file() else None,
        "screenshot_sha256": hex_digest(screenshot) if screenshot.is_file() else None,
    }


def distance_case(game, renderer, settle_frames):
    prefix = "vk" if renderer == "vulkan" else "gl2"
    dof = f"r_{prefix}DepthOfFieldActive"
    haze = f"r_{prefix}DepthHazeActive"
    commands = (
        'set activeAction ""', "fixedtime 8", f"wait {settle_frames}",
        "r_ovaMSAAActive", dof, haze, "screenshot native", "wait 12",
        "r_depthOfFieldStrength 100", "wait 25", dof, haze,
        "screenshot far-dof", "wait 12", "r_depthOfFieldStrength 0",
        "r_depthHazeStrength 100", "wait 25", dof, haze, "screenshot depth-haze",
        "wait 12", "r_depthHazeDensity 0", "wait 25", dof, haze,
        "screenshot clear-again", "wait 12", "quit", "",
    )
    (game / "capture.cfg").write_text("\n".join(commands), encoding="utf-8")
    options = {
        **dict.fromkeys(("cg_drawGun", "cg_draw2D", "r_bloom", "r_toneMap", "r_vkToneMap",
                         "r_autoExposure", "r_ssao", "r_vkSSAO", "r_motionBlur", "r_vkMotionBlur",
                         "r_screenSpaceReflections", "r_vkScreenSpaceReflections",
                         "r_vkContactShadows", "r_drawSunRays", "r_vkSunRays", "r_flares",
                         "r_depthOfFieldStrength", "r_depthHazeStrength", "r_chromaticAberrationStrength"), 0),
        "r_hdr": int(renderer == "opengl2"), "r_postProcess": int(renderer == "opengl2"),
        "r_depthOfField": 1, "r_vkDepthOfField": 1, "r_dofFocusDistance": 1,
        "r_dofTransitionDistance": 200, "r_depthHaze": 1, "r_vkDepthHaze": 1,
        "r_depthHazeStart": 640, "r_depthHazeEnd": 900, "r_depthHazeDensity": 1,
        "r_gamma": 1, "r_intensity": 1,
    }
    return options, dof, haze


def inspect_distance_case(log, game, dof, haze):
    screenshots = {}
    for name in ("native", "far-dof", "depth-haze", "clear-again"):
        image = game / "screenshots" / f"{name}.tga"
        screenshots[name] = hex_digest(image) if image.is_file() else None
    states = {
        name: [int(value) for value in re.findall(rf'^"{name}" is:"([01])', log, re.MULTILINE)]
        for name in (dof, haze)
    }
    return {
        "effect_states": states,
        "screenshots_sha256": screenshots,
        "passed": (
            states[dof] == [0, 1, 0, 0] and states[haze] == [0, 0, 1, 0]
            and all(screenshots.values())
            and screenshots["clear-again"] == screenshots["native"]
            and len({screenshots["native"], screenshots["far-dof"], screenshots["depth-haze"]}) == 3
        ),
    }


def run_case(client, output, renderer, samples, resolution, settle_frames, timeout, fixture):
    home = output / f"{renderer}-msaa{samples}"
    game = home / "openvamparena"
    game.mkdir(parents=True)
    (game / "q3config.cfg").write_text(
        'seta ova_assetSetupDone "1"\nseta ova_namePromptDone "1"\n'
        'seta ova_titleIntroDone "1"\n',
        encoding="utf-8",
    )
    options = {
        **dict.fromkeys(("fs_homepath", "fs_homeconfigpath", "fs_homedatapath", "fs_homestatepath"), str(home)),
        "fs_basegame": "baseoa",
        "fs_game": "openvamparena",
        "ova_assetMode": "oa",
        "cl_renderer": renderer,
        "r_mode": -1,
        "r_customwidth": resolution[0],
        "r_customheight": resolution[1],
        "r_fullscreen": 0,
        "r_fbo": 1,
        "r_ext_multisample": samples,
        "r_ext_framebuffer_multisample": samples,
        "g_gametype": 0,
        "bot_enable": 0,
        "net_enabled": 0,
        "s_initsound": 0,
        "com_maxfps": 125,
        "com_maxfpsUnfocused": 125,
        "logfile": 2,
        "activeAction": "exec capture.cfg",
    }
    if fixture:
        shutil.copyfile(fixture, game / f"map_{DISTANCE_MAP}.pk3")
        distance_options, dof, haze = distance_case(game, renderer, settle_frames)
        options.update(distance_options)
        start = ("+map", DISTANCE_MAP)
    else:
        (game / "capture.cfg").write_text(
            f'set activeAction ""\nwait {settle_frames}\nsetviewpos 324 1156 24 180\n'
            f"wait {min(settle_frames, 30)}\nr_ovaMSAAActive\nscreenshot native\n"
            f"wait {min(settle_frames, 25)}\nquit\n",
            encoding="utf-8",
        )
        start = ("+devmap", "oa_dm1")
    args = [str(client / "play.sh")]
    for key, value in options.items():
        args.extend(("+set", key, str(value)))
    args.extend(start)
    log_path = home / "launcher.log"
    with log_path.open("wb") as stream:
        try:
            status = subprocess.run(args, stdout=stream, stderr=subprocess.STDOUT, timeout=timeout)
            exit_code = status.returncode
        except subprocess.TimeoutExpired:
            exit_code = None
    game_log = game / "qconsole.log"
    log = game_log.read_text(errors="replace") if game_log.is_file() else log_path.read_text(errors="replace")
    log = re.sub(r"\^[0-9]", "", log)
    result = inspect_capture(log, game / "screenshots/native.tga", renderer, samples)
    if fixture:
        result["distance_effects"] = inspect_distance_case(log, game, dof, haze)
    result["exit_code"] = exit_code
    result["log"] = (game_log if game_log.is_file() else log_path).relative_to(output).as_posix()
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path, help="Extracted Linux client root with play.sh")
    parser.add_argument("output", type=Path, help="New output directory outside the installation")
    parser.add_argument("--renderer", choices=RENDERERS, action="append")
    parser.add_argument("--samples", type=int, choices=SAMPLES, action="append")
    parser.add_argument("--distance-fixture", type=Path,
                        help="Include the verified OVA Far DOF and Depth Haze QA map")
    parser.add_argument("--width", type=int, default=1280, help="Capture width (default: 1280)")
    parser.add_argument("--height", type=int, default=720, help="Capture height (default: 720)")
    parser.add_argument("--settle-frames", type=int, default=120,
                        help="Frames to allow before positioning the camera (default: 120)")
    parser.add_argument("--timeout", type=int, default=90, help="Per-case time limit in seconds (default: 90)")
    args = parser.parse_args()
    if min(args.width, args.height, args.settle_frames, args.timeout) < 1:
        parser.error("Width, height, settle frames and timeout must be positive.")
    client, output = args.client.resolve(), args.output.resolve()
    if not sys.platform.startswith("linux"):
        parser.error("Run this test in the Linux target environment.")
    if output.is_relative_to(client):
        parser.error("Choose an output directory outside the client installation.")
    binary = client / "bin/openvamparena.x64"
    if not (client / "play.sh").is_file() or not binary.is_file():
        parser.error("The supplied directory is missing the Linux launcher or client binary.")
    fixture = args.distance_fixture.resolve() if args.distance_fixture else None
    if fixture:
        if not fixture.is_file() or hex_digest(fixture) != DISTANCE_FIXTURE_SHA256:
            parser.error("The distance fixture is missing or does not match the published SHA-256.")
        if args.renderer and "opengl" in args.renderer:
            parser.error("The distance fixture requires Vulkan or OpenGL 2.")

    output.mkdir(parents=True)
    resolution = (args.width, args.height)
    report = {
        "client_sha256": hex_digest(binary),
        "requested_resolution": list(resolution),
        "settle_frames": args.settle_frames,
        "case_timeout_seconds": args.timeout,
        "cases": [],
    }
    if fixture:
        report["distance_fixture_sha256"] = DISTANCE_FIXTURE_SHA256
    for renderer in args.renderer or (RENDERERS[:2] if fixture else RENDERERS):
        for samples in args.samples or SAMPLES:
            result = run_case(client, output, renderer, samples, resolution, args.settle_frames, args.timeout, fixture)
            report["cases"].append(result)
            (output / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            print(renderer, samples, result["active_renderer"], result["active_msaa"], result["adapter"])

    return int(not all(
        case["exit_code"] == 0
        and case["active_renderer"] == case["requested_renderer"]
        and case["active_msaa"] == case["requested_msaa"]
        and case["adapter"]
        and not case["software_or_virtual"]
        and case["map_loaded"]
        and case["screenshot"]
        and (not fixture or case["distance_effects"]["passed"])
        for case in report["cases"]
    ))


if __name__ == "__main__":
    raise SystemExit(main())

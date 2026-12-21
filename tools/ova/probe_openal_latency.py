#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Sample OpenAL mixer scheduling and the backend's playback-latency estimate."""

from argparse import ArgumentParser
from ctypes import CDLL, CFUNCTYPE, POINTER, byref, c_byte, c_char_p, c_double, c_int, c_short, c_uint, c_void_p, sizeof, string_at
from hashlib import file_digest
import json
from math import ceil, sin, tau
import os
from pathlib import Path
from random import Random
from statistics import median, pstdev
from time import perf_counter_ns, sleep


def enumerate_devices(library):
    library = CDLL(str(library))
    extension = library.alcIsExtensionPresent
    extension.argtypes, extension.restype = (c_void_p, c_char_p), c_byte
    get_string = library.alcGetString
    get_string.argtypes, get_string.restype = (c_void_p, c_int), c_void_p
    if extension(None, b"ALC_ENUMERATE_ALL_EXT"):
        list_token, default_token = 0x1013, 0x1012
    elif extension(None, b"ALC_ENUMERATION_EXT"):
        list_token, default_token = 0x1005, 0x1004
    else:
        return {"devices": [], "default": None, "enumerationSupported": False}

    default = get_string(None, default_token)
    default = string_at(default).decode("utf-8", errors="replace") if default else None
    entry = get_string(None, list_token)
    names = []
    while entry:
        raw_name = string_at(entry)
        if not raw_name:
            break
        names.append(raw_name.decode("utf-8", errors="replace"))
        entry += len(raw_name) + 1
    return {"devices": names, "default": default, "enumerationSupported": True}


def probe(library, repetitions, rate, hrtf, mode, period, endpoint=None):
    library = CDLL(str(library))

    def bind(name, result, *params):
        function = getattr(library, name)
        function.restype = result
        function.argtypes = params
        return function

    open_device = bind("alcOpenDevice", c_void_p, c_char_p)
    close_device = bind("alcCloseDevice", c_byte, c_void_p)
    make_context = bind("alcCreateContext", c_void_p, c_void_p, POINTER(c_int))
    current_context = bind("alcMakeContextCurrent", c_byte, c_void_p)
    delete_context = bind("alcDestroyContext", None, c_void_p)
    alc_string = bind("alcGetString", c_char_p, c_void_p, c_int)
    alc_integer = bind("alcGetIntegerv", None, c_void_p, c_int, c_int, POINTER(c_int))
    alc_extension = bind("alcIsExtensionPresent", c_byte, c_void_p, c_char_p)
    al_extension = bind("alIsExtensionPresent", c_byte, c_char_p)
    version = bind("alGetString", c_char_p, c_int)
    get_proc = bind("alGetProcAddress", c_void_p, c_char_p)
    get_error = bind("alGetError", c_int)
    gen_source = bind("alGenSources", None, c_int, POINTER(c_uint))
    gen_buffer = bind("alGenBuffers", None, c_int, POINTER(c_uint))
    upload_buffer = bind("alBufferData", None, c_uint, c_int, c_void_p, c_int, c_int)
    source_integer = bind("alSourcei", None, c_uint, c_int, c_int)
    play = bind("alSourcePlay", None, c_uint)
    stop = bind("alSourceStop", None, c_uint)

    device = open_device(endpoint.encode("utf-8") if endpoint else None)
    if not device:
        raise RuntimeError("OpenAL could not open the requested output")
    context = None
    try:
        values = [0x1007, rate] if rate else []  # ALC_FREQUENCY
        supports_hrtf = bool(alc_extension(device, b"ALC_SOFT_HRTF"))
        supports_controls = bool(alc_extension(device, b"ALC_OVA_audio_output"))
        if (mode != -1 or period) and not supports_controls:
            raise RuntimeError("This library does not expose OVA audio controls")
        if supports_controls:
            values.extend((0x7A00, mode, 0x7A01, period))
        if supports_hrtf:
            values.extend((0x1992, int(hrtf)))  # ALC_HRTF_SOFT
        values.append(0)
        context = make_context(device, (c_int * len(values))(*values))
        if not context or not current_context(context):
            raise RuntimeError("Requested audio format or output mode could not start")
        if not al_extension(b"AL_SOFT_source_latency"):
            raise RuntimeError("OpenAL source-latency reports are unavailable")
        address = get_proc(b"alGetSourcedvSOFT")
        if not address:
            raise RuntimeError("The advertised source-latency procedure is unavailable")
        get_timing = CFUNCTYPE(None, c_uint, c_int, POINTER(c_double))(address)
        hz, refresh, active_hrtf = c_int(), c_int(), c_int()
        alc_integer(device, 0x1007, 1, byref(hz))
        alc_integer(device, 0x1008, 1, byref(refresh))
        if supports_hrtf:
            alc_integer(device, 0x1992, 1, byref(active_hrtf))
        output = {}
        if supports_controls:
            for field, attribute in (("exclusive", 0x7A00), ("periodFrames", 0x7A02), ("bufferFrames", 0x7A03)):
                value = c_int()
                alc_integer(device, attribute, 1, byref(value))
                output[field] = value.value
            output["backend"] = alc_string(device, 0x7A04).decode(errors="replace")
        buffer, source = c_uint(), c_uint()
        gen_buffer(1, byref(buffer))
        gen_source(1, byref(source))
        count = max(1, hz.value // 20)
        pcm = (c_short * count)(*(round(96 * sin(tau * 500 * i / hz.value)) for i in range(count)))
        upload_buffer(buffer.value, 0x1101, pcm, sizeof(pcm), hz.value)  # AL_FORMAT_MONO16
        source_integer(source.value, 0x1009, buffer.value)  # AL_BUFFER
        if get_error():
            raise RuntimeError("Test sound could not be preloaded")

        timing = (c_double * 2)()
        rng = Random(987)
        samples = []
        for _ in range(repetitions):
            sleep(rng.uniform(.018, .031))
            start = perf_counter_ns()
            play(source.value)
            while perf_counter_ns() - start < 100_000_000:
                before = perf_counter_ns()
                get_timing(source.value, 0x1201, timing)  # AL_SEC_OFFSET_LATENCY_SOFT
                after = perf_counter_ns()
                offset, delay = timing
                if offset > 0:
                    poll_ms = ((before + after) / 2 - start) / 1e6
                    samples.append({"firstMixObservedMs": poll_ms, "offsetMs": offset * 1000,
                                    "backendPlaybackDelayMs": delay * 1000,
                                    "estimatedPlayCallToOutputMs": poll_ms - offset * 1000 + delay * 1000})
                    break
                sleep(.0005)
            else:
                raise RuntimeError("No mixed sample observed within 100 ms")
            stop(source.value)

        name_token = 0x1013 if alc_extension(None, b"ALC_ENUMERATE_ALL_EXT") else 0x1005
        estimated = sorted(row["estimatedPlayCallToOutputMs"] for row in samples)
        return {"libraryVersion": version(0xB002).decode(),
                "endpoint": (alc_string(device, name_token) or b"").decode(errors="replace"),
                "request": {"endpoint": endpoint, "rateHz": rate, "periodFrames": period, "mode": mode, "hrtf": hrtf},
                "rateHz": hz.value, "mixerRefreshHz": refresh.value,
                "hrtfActive": bool(active_hrtf.value), "efxSupported": bool(alc_extension(device, b"ALC_EXT_EFX")),
                "samples": samples, **output,
                "medianMs": {key: median(row[key] for row in samples) for key in samples[0]},
                "playCallToOutputEstimateMs": {"p95": estimated[ceil(.95 * len(estimated)) - 1],
                                               "p99": estimated[ceil(.99 * len(estimated)) - 1],
                                               "standardDeviation": pstdev(estimated)},
                "measurement": "Software API timing. The OpenAL backend estimates the output delay. No physical loopback."}
    finally:
        if context:
            current_context(None)
            delete_context(context)
        close_device(device)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--driver")
    parser.add_argument("--config", type=Path)
    endpoint = parser.add_mutually_exclusive_group()
    endpoint.add_argument("--device", help="Exact output name reported by --list-devices")
    endpoint.add_argument("--list-devices", action="store_true", help="Record available outputs without starting playback")
    parser.add_argument("--rate", type=int, choices=(0, 44100, 48000, 96000), default=48000)
    parser.add_argument("--mode", type=int, choices=(-1, 0, 1), default=-1,
                        help="-1 for automatic, 0 for shared, 1 for exclusive")
    parser.add_argument("--period", type=int, choices=(0, 32, 64, 128, 256, 512, 1024), default=0)
    parser.add_argument("--samples", type=int, default=64)
    parser.add_argument("--hrtf", action="store_true")
    args = parser.parse_args()
    if args.samples < 1:
        parser.error("At least one sample is required")
    if args.config:
        os.environ["ALSOFT_CONF"] = str(args.config.resolve())
    if args.driver:
        os.environ["ALSOFT_DRIVERS"] = args.driver
    args.output.parent.mkdir(parents=True, exist_ok=True)
    os.environ.update(ALSOFT_LOGLEVEL="3", ALSOFT_LOGFILE=str(args.output.with_suffix(".openal.log").resolve()))
    library = args.library.resolve()
    try:
        if args.list_devices:
            result = enumerate_devices(library)
        else:
            result = probe(library, args.samples, args.rate, args.hrtf, args.mode, args.period, args.device)
    except (OSError, RuntimeError) as error:
        parser.exit(2, f"Audio probe failed: {error}\n")
    with args.library.open("rb") as source:
        result["librarySha256"] = file_digest(source, "sha256").hexdigest()
    args.output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items() if key != "samples"}))


if __name__ == "__main__":
    main()

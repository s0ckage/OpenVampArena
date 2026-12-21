# Low-latency audio development

The reference client uses OpenAL for spatial playback and the software mixer for the existing recording path. With OpenAL unavailable, the Windows native build uses the existing WASAPI or DirectSound output, and SDL builds use their SDL audio driver. The separate experimental build keeps those paths and builds a patched OpenAL Soft 1.25.2 from its pinned source archive. Its Windows WASAPI worker uses the endpoint's reported shared-mode period constraints, event-driven buffers and MMCSS. An exclusive initialization failure retries shared mode with a fresh audio client.

The in-game output status reports the backend, effective mix rate, update period and backend buffer where available. The backend-reported delay is an estimate. The SDL path reports the obtained callback block and rate.

If OpenAL Soft falls back from a requested WASAPI Exclusive context to Shared inside the device backend, the game reports the active Shared mode and marks the fallback. The saved Exclusive request is retained for a later retry.

The Device menu submits HRTF and EFX selections with the output request. The engine saves the selections after the output change succeeds. A rejected device change leaves the previous saved preferences in effect even when the menu has already closed.
While output is disabled or recovery is pending, the menu reports that there is no active output and hides the previous device format and latency. The revised Windows UI QVM was built and viewed in native Vulkan on the RX 5700, once with sound disabled and once with WASAPI Shared active on Realtek. The active menu showed 48000 Hz, 480 frames per update, a 1056-frame buffer and a 22.0 ms estimate above the menu controls. A physical disconnect remains part of device recovery qualification.

| Development CVar | Meaning |
|---|---|
| `s_alOutputMode` | OpenAL automatic (-1), WASAPI shared (0), or WASAPI exclusive request (1). Exclusive playback can prevent other applications from using the output while the game owns it. |
| `s_alOutputRate` | Automatic (0), or request 44100, 48000 or 96000 Hz. OpenAL may choose another rate. |
| `s_alOutputPeriod` | Automatic (0), or request 32, 64, 128, 256, 512 or 1024 frames. The WASAPI engine period is negotiated against the device format and capabilities. |
| `s_ovaAudioBackend`, `s_ovaAudioMode`, `s_ovaAudioRate`, `s_ovaAudioPeriod`, `s_ovaAudioBuffer` | Read-only active values. Period and buffer are in frames. Zero means the output does not report that value. |
| `s_ovaAudioLatency` | Read-only OpenAL estimate in milliseconds. A value of -1 means unavailable. |

The requested output parameters need the vendor extension. A system OpenAL library remains compatible with the existing device and HRTF path. The current development builds have native Windows engine and QVM compile evidence. Verify the menu visually and test its full selection capability before release.

## First Realtek comparison

Each row is the median of 64 synthetic OpenAL calls, with timestamped software polling and no physical capture. The backend value includes the delay OpenAL reports, which depends on the running path. The second timing column adds the software observation and corrects it by the reported playback position.

| Realtek output | Actual mix rate | Period / buffer in frames | Backend estimate | Estimated alSourcePlay to output |
|---|---:|---:|---:|---:|
| Original OpenAL shared | 48000 | 480 / 1536 | 32.00 ms | 27.98 to 28.48 ms |
| Patched WASAPI shared | 48000 | 480 / 1056 | 22.00 ms | 18.78 ms |
| Patched shared, requested 32 frames at 44100 Hz | 44100 | 441 / 970 | 30.55 ms | 27.40 ms |
| Patched WASAPI exclusive, 256 frames requested | 48000 | 256 / 512 | 6.33 ms | 3.61 ms |

The Realtek endpoint supplies a ten-millisecond shared period in the tested formats. Its default-rate run avoids the extra conversion delay observed at 44.1 kHz. The test does not measure acoustic output, game event latency, repetitive underrun performance, USB, standby or high-match load.

The native Windows client also opened Realtek in shared mode at 480/1056 frames and exclusive at 256/512 frames. The software mixer fallback initialized its native WASAPI output. In Debian 13, a separate OpenAL Soft 1.25.2 build ran HRTF over an ALSA virtual File PCM at 48 kHz with 255/768 frames and produced nonzero stereo samples. PipeWire with a virtual stereo sink negotiated 256/512 frames at 48 kHz and recorded three graph errors. The Linux VM had no usable hardware-backed audio endpoint.

A separate OpenAL Soft 1.25.2 build on Debian 12 included PipeWire, PulseAudio, ALSA, OSS, WaveFile and Null. Its maximum ELF symbol requirements are GLIBC_2.34, GLIBCXX_3.4.30 and CXXABI_1.3.11. The exact library has SHA-256 `84c166f7de71414cbbd26a6e19015af269fed174fe164a0437a88aa2032d8900`. A Null playback context on that build initialized HRTF and EFX at 48 kHz with a 512-frame period and a 1536-frame buffer. The build bundle was read back with its matching upstream source, patch and license. The portable library is an input for later client qualification. Linux r2 still uses the distribution OpenAL runtime.

Three native Windows Vulkan exports of the same Rocket highlight passed with the WASAPI prototype. The interactive client opened Realtek with HRTF active, in Shared at full and half replay speed and in Exclusive at full speed. Replay capture used the existing internal recording mixer. Full-speed exports were 2.916667 s video and 2.916644 s audio with a -6.8 dBFS peak. Half speed was 4.416667 s video and 4.416644 s audio with a -7.4 dBFS peak. The tested Rocket cue appeared once in each export. These are container stream durations, with physical playback alignment and other replay scenes tracked separately.

Use `tools/ova/build_openal_soft_windows.py` with the pinned source ZIP and then `tools/ova/probe_openal_latency.py` for direct software A/B measurements. Keep any custom OpenAL bundle with the corresponding source, patch and licenses.

Use `--list-devices` to write an inventory without starting playback. Pass an exact name from that inventory with `--device` for a specific output. The probe records requested and active values independently, reports HRTF and EFX separately, and includes the P95, P99 and standard deviation of the software timing estimate. Unavailable device names are reported as failed tests. The Windows prototype enumerated the Realtek playback endpoint. Exact device selection and the timing fields were also exercised with the Null backend.

## Remaining integration and qualification

Prepare a sufficiently portable Linux OpenAL bundle or use the distribution runtime, validate PipeWire and ALSA on real hardware and detect usable output options before exposing the settings. Test Windows fallback, hotplug, standby and resume, record the device activity and measure CPU, underruns and input/frametimes at 125, 250, 500 and 1000 FPS with 8v8, ten spectators and 100 Hz Pure. Verify HRTF direction and capture synchronization with the same treatment of Replay, MP4, Matchhighlight and live Last-Round boards as the production reference.

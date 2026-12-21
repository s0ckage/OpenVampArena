# Frame scheduling and latency in OpenVampArena 0.9.8.5

The scheduler uses a QPC-derived microsecond clock on Windows and `CLOCK_MONOTONIC` on Linux. It carries the fractional part of each interval across frames. A substantial overrun starts a new interval to avoid a burst of simulation commands. Offline play, remote play and listen servers use the same client cap and deadline calculations, including the optional focus and minimize caps. Dedicated servers use the server tick. `com_maxfps` defaults to 250, accepts a maximum of 1000 and uses 0 for uncapped play.

| Setting | Behaviour |
| --- | --- |
| `com_busyWait 0` | Adaptive hybrid. Sleeps early and uses a short active wait close to the deadline. |
| `com_busyWait 1` | Active wait with nonblocking UDP polling. |
| `com_busyWait 2` | Passive wait until the deadline or network readiness, subject to OS wake precision. |
| `com_priority 0/1/2` | Windows Normal, Above Normal and High. High remains the default. Linux keeps its inherited unprivileged process scheduling policy. |

Windows waits on the high-resolution waitable timer and UDP events together. Timer or event setup failure uses the existing microsecond UDP wait and keeps the original QPC deadline. The listen server continues to send pending fragments and downloads during the wait. The scheduler does not change command timestamps, movement steps or the server tick calculation.

## Low Latency

Open **Settings → Graphics → Low Latency**. Native OVA uses late input sampling and the existing nonblocking Vulkan command-buffer and swapchain flow. GL1 and GL2 share client timing. The optional Vulkan backends are available on the selected adapter when its actual advertised features and entry points are sufficient. Auto selects native pacing until a vendor backend has qualified against it. The engine owns the FPS cap in every mode.

- AMD Anti-Lag 2 uses `VK_AMD_anti_lag` with engine input and present markers. It passes a zero FPS cap and checks the selected GPU and feature through Vulkan. [AMD GPUOpen](https://gpuopen.com/anti-lag-2/) and [Khronos extension specification](https://docs.vulkan.org/refpages/latest/refpages/source/VK_AMD_anti_lag.html)
- NVIDIA Reflex uses `VK_NV_low_latency2` with present-ID and timeline-semaphore support. It issues simulation, input, submit and present markers and uses a bounded semaphore wait. A missing extension, failed optional device or swapchain setup, or failed runtime sleep uses native pacing. [NVIDIA sample](https://github.com/NVIDIA-RTX/NRISamples/blob/main/Source/LowLatency.cpp) and [Khronos extension specification](https://docs.vulkan.org/refpages/latest/refpages/source/VK_NV_low_latency2.html)
- `VK_EXT_present_timing` can report presentation timestamps and schedule presentation against a target. It requires additional surface, present-ID and timestamp interfaces. It remains a candidate for separately qualified instrumentation. [Khronos present timing](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_present_timing.html)

`r_lowLatencyCapabilities` reports the renderer capability mask. `r_lowLatencyActive` reports the currently selected backend. Both are diagnostics. The server protocol and Live Arena Display payload do not carry them. The engine uses the Vulkan driver interface and requires no NVIDIA or AMD SDK runtime.

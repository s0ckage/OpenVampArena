# Vulkan Present investigation for OpenVampArena 0.9.8.7

The older report records a 28.23 ms engine-frame interval and a 26.98 ms Present span. The original matching raw row was not located among the 63 frame traces in the historical QA directory. None of those traces contained a 20 ms engine interval or a 10 ms Present call. The cause of the earlier event remains open.

## Historical controlled samples

Source build `c318ac191bb12623003c10b53c83f6fa186653c2`, RX 5700, 960 × 540, `oa_dm1`, 500 engine FPS, audio and selected post-effects disabled, 3 swapchain images and 2 command-buffer slots. Each case recorded 2,400 focused engine frames, approximately 4.8 seconds.

| Display request | Selected mode | Present calls | Acquire without Submit | Engine P99 (ms) | Max Present (ms) |
|---|---|---:|---:|---:|---:|
| Windowed | IMMEDIATE | 2,400 | 0 | 2.108 | 1.607 |
| Windowed | FIFO_RELAXED | 158 | 2,242 | 2.109 | 0.142 |
| Fullscreen | IMMEDIATE | 2,400 | 0 | 2.109 | 1.965 |
| Fullscreen | FIFO_RELAXED | 158 | 2,242 | 2.107 | 0.118 |

Both synchronized traces have 2,084 rows with only an Acquire pair and 158 with both Fence and Acquire pairs, all without Submit or Present. Every row is focused and no sampled row records recreation. The signatures agree with the asynchronous Acquire branch returning `VK_NOT_READY` or `VK_TIMEOUT` and skipping the render batch. The old CSV has no `VkResult` column. A nonblocking fence timeout would return before Acquire. The engine FPS and duration of executed Present calls cannot provide displayed FPS or scanout latency.

The raw evidence is in `D:/OVA-release-work/ova0987-present-unlimited-qa`. The four case folders contain `qconsole.log` and `openvamparena/qa/frame-trace-*.csv`. The reanalysis script, trace hashes and results are in `D:/OVA-release-work/ova0987-present-investigation`.

## Correlating a recurrence

`interval_us` in row N spans the start of N−1 through the start of N. Compare an interval outlier with the work and API durations in row N−1. Use the current row for work measurements, and inspect the measured limiter wait and scheduling interval near the boundary. Exclude the trace's initial zero interval and unmarked Present calls. The staged Windows report counts executed Present calls and phase signatures separately, and reports the next interval after the longest Present call when available.

Repeat the same warmed demo or scene on the shipping client with pinned driver, refresh rate, resolution, QPC wait mode and foreground coverage. Compare actual Present modes under windowed and fullscreen display requests at matched engine caps and identical workloads. Record the display path, since the fullscreen request alone does not establish an independent flip path. Match engine QPC with a Windows GPU and scheduling trace covering the targeted event.

- Split console-marked fence, acquire, submit, pre-Present, Present, post-Present and swapchain recreation times. When a nonblocking skip repeats, record the precise fence/acquire result if differentiating `VK_NOT_READY` from `VK_TIMEOUT` matters.
- Align the CPU render thread, GPU completion, graphics queue and display events. A ready but descheduled CPU thread during the Present interval supports a scheduling investigation. Occupied GPU work or queue head-of-line delay supports testing GPU saturation and backpressure. A regular relationship to display release at comparable GPU workload supports testing the presentation path.
- Compare graphics load, VRAM budgets and residency events, and process working set, faults and background activity. Record network, audio and physics phases during isolated and combined loads.
- Compare measured limiter wakes and requested versus effective waits with the same traces at a fixed cap and uncapped. No renderer scheduling change follows from the existing mode comparison.
## Native return codes

`2cf02e0c` appends FrameTrace markers for fence timeout and Acquire Not Ready, Timeout and Out of Date. The renderer writes the new markers only during active tracing.

In a focused windowed RX 5700 run with a 500 FPS cap, Immediate reached Present in 1,000 of 1,000 engine frames. FIFO Relaxed reached Present in 66 of 1,000. Acquire returned `VK_NOT_READY` in the remaining 934, and those frames skipped Submit. The traces recorded zero fence timeouts and swapchain recreations. The older 28.23 ms interval remains open. [FrameTrace results](D:/OVA-release-work/ova0987-vk-acquire-outcomes-native/results.json)

# Verification

## Rendering comparison

Use the [Release x64 build](../README.md#building-and-packaging) with the same
compiler, SDK, optimization flags, driver, power plan, refresh rate and DPI.
Record revisions, Windows build, CPU, GPU and device type. Compare the same
view, camera, scene and palette with overlays on. Run without competing builds.

1. In a fresh process for each case, attach the view to a hidden Win32 parent
   at 960×540 and 1920×1080 physical pixels. Run CPU then GPU, repeat in reverse
   order. Check that the requested hardware path actually completed.
2. Feed identical stereo channels at 48 kHz. For sample index n starting at 0,
   set t = n / 48000 seconds. Use radians and the following signal.

   ```text
   0.1*sin(440*t)*exp(-10*fmod(t,0.5))
   + 0.04*sin(2000*t + 600*sin(3*t))
   + 0.01*sin(12000*t + 2000*sin(4*t))
   ```

3. Advance the engine by 1,600 frames and 1/30 second per step. Prime for 90
   steps, paint 30 warm-up frames, then measure 180 paints without sleeping.
   Bypass timer throttling. Time paint through GdiFlush with a steady clock,
   including geometry, overlay and presentation waits. Report median and P95
   per run (sorted samples 91 and 171, one-based). This measures elapsed time,
   including synchronization, rather than GPU execution time.
4. Divide the change in process kernel + user time over the 180-step loop by
   180 (includes synthesis and analysis). Record final working set and private
   commit in MiB. Report both runs or their range. Compare image pairs from
   identical frames without overlays using mean absolute RGB error (0–255)
   and inspect thin lines, gradients and clipping. Compare Release EXE and
   ZIP sizes from identical packaging commands.
5. Separately run the visible app at the same FPS cap with the same audio for
   60 seconds after warm-up. Record delivered FPS, process CPU %, GPU 3D usage,
   dedicated/shared GPU memory and average power when available. Identify the
   counters or meter. Mark missing readings explicitly. Exercise resize, overlay
   toggle, restart, CPU selection, GPU failure and retry. A hidden benchmark
   cannot establish battery life or sustained visible FPS.

### Spectrum baseline

2026-12-14, Windows build 26300, i7-13700KF, RTX 4060, MSVC 19.51,
1080p, default settings. Mean process CPU ms per frame over two runs ranged
from 34.1–44.0 (GDI+) to 7.6 (Direct2D) for Classic Cascade and from
26.2–35.8 to 4.9–5.3 for Joy Division. Working set increased by 32–38 MiB.
These hidden-window results cover the renderer harness. Driver, refresh rate,
power, visible FPS and integrated graphics were unrecorded or untested.

### Campfire and Art Visualizer

2026-12-14, same PC and build settings as the spectrum baseline. Default
palette, overlays enabled. Values are ranges over two runs in milliseconds.
The Campfire GPU runs were repeated after matching transparent gradient edges.

| View | Pixels | CPU time/frame, GDI+ | CPU time/frame, Direct2D | P95 paint, GDI+ | P95 paint, Direct2D |
| --- | --- | ---: | ---: | ---: | ---: |
| Campfire | 1920×1080 | 93.9–94.5 | 4.8–5.9 | 135.9–141.2 | 16.9–17.1 |
| Phase Orbit | 1920×1080 | 24.0–24.4 | 3.2–3.5 | 26.8–26.9 | 17.2–19.3 |
| Pulse Matrix | 1920×1080 | 57.5–59.9 | 3.5–3.8 | 66.0–66.8 | 17.2–17.2 |
| Campfire | 960×540 | 31.1–34.1 | 4.5–4.8 | 33.8–45.1 | 16.9–16.9 |
| Phase Orbit | 960×540 | 10.1–10.4 | 2.2–2.8 | 11.8–12.8 | 17.2–17.2 |
| Pulse Matrix | 960×540 | 33.2–35.2 | 3.4–4.0 | 36.9–38.2 | 17.1–17.2 |

Direct2D added about 30–33 MiB of working set. At 960×540 Phase Orbit
used less CPU but took longer to present. At step 120 without overlays,
mean absolute RGB error was 0.24 for Campfire and 0.22–0.51 across all
36 art scene/palette pairs. The same visible-window and hardware checks
remain outstanding as for the spectrum baseline.

The Campfire rows predate its fire pit bitmap. The table below times
`CampfireEngine::buildFrame` alone in the current scene, with default options,
a 20° angle and no audio. Each value is the median of 25 calls on the same
frame, after 75 silent updates of 1/30 second. Measured 2026-12-23 on the same
PC with MSVC `/O2`. Paint time and process CPU use of the current scene are
unmeasured.

| Pixels | Standard | High quality |
| --- | ---: | ---: |
| 960×540 | 1.09 ms | 1.63 ms |
| 1920×1080 | 3.43 ms | 5.59 ms |
| 3840×2160 | 13.50 ms | 23.37 ms |

## Direct2D allocation and wheel-save comparison

Use the same Release x64 compiler and Direct2D device for both builds. Use a
visible 960×540 window, GPU rendering and the same stereo tones at 48 kHz.
Alternate the order over two runs per build.

- Render 30 warm-up frames and capture 120 frames using the default
  Direct2D hardware target. Count path geometries, gradient stop collections
  and gradient brushes as they are created. Measure CPU-side elapsed time
  through draw submission up to `EndDraw`. Capture the same final frame as
  BGRA from each target and compare RGB channels.
- Attach each real view with its overlay and original paint timer. Request
  1 ms timer resolution in the harness, feed blocks of 480 frames, warm up
  for one second, and count completed `WM_PAINT` calls over eight seconds.
  Calculate process CPU consumption with `GetProcessTimes` and report
  100% as one fully occupied logical processor. This paint rate is separate
  from the monitor's scanout rate.
- Send 180 alternating wheel inputs to Classic Cascade at 10 ms intervals.
  Measure dispatch latency, completed paints and CPU over 2.35 seconds, and
  count calls that successfully write real settings files to a local test
  directory. Send one more input and detach immediately to verify the
  final value is saved.

Windows build 26300, i7-13700KF, MSVC 19.51. Values are ranges from the two runs.

| Visible workload | Paints/s before → after | CPU % of one logical processor before → after |
| --- | ---: | ---: |
| Campfire | 25.0–25.6 → 25.4–25.9 | 9.2–12.9 → 6.6–9.0 |
| Classic Cascade | 25.1–25.7 → 25.5–25.9 | 5.5–13.5 → 10.5–15.0 |
| Classic Cascade with wheel input | 103.8 → 102.9–104.2 | 31.9–35.2 → 23.9–26.6 |

Campfire made 2,280 gradient collections and 2,280 gradient brushes per
120 measured frames before the change. Classic Cascade made 120 of each.
Both reused those resources throughout the measured frames afterward. Path
creation counts held at 3,360 and 7,034, respectively. Median submission time
per frame went from 0.67–0.74 to 0.048–0.062 ms for Campfire and from
0.100–0.102 to 0.049–0.054 ms for Classic Cascade. Classic Cascade's visible CPU
measurements varied between runs. The wheel's 95th-percentile input handling
time decreased from 2.65–2.69 to 0.06–0.12 ms and its writes decreased from
180 to one. The detach check saved the final wheel setting in both builds.
The Classic Cascade frame matched pixel for pixel. Campfire's mean absolute
RGB difference was 0.038 on the 0–255 scale, with a maximum of 3.

### Classic Cascade CPU follow-up

Repeat the visible test without wheel input, keeping the current overlay
identical for both renderers. Run each variant twice and pin the rendering
thread to the same logical processor. After two seconds of warm-up, record
seven seconds of successful GPU paints, process CPU time, and rendering-thread
cycles from `QueryThreadCycleTime` around each paint.

| Renderer | Paints/s | Process CPU % of one logical processor | Mean thread cycles per paint across runs |
| --- | ---: | ---: | ---: |
| Previous | 25.1–25.3 | 10.9–12.7 | 13.95 million |
| Current | 24.9–25.3 | 13.8–18.1 | 13.05 million |

The fixed-core runs used fewer rendering-thread cycles per paint with the
current renderer while logging more process CPU time. Without affinity, the
process CPU comparison moved in the opposite direction. These tests establish
comparable paint rates, with no consistent improvement in Classic Cascade
process CPU usage.

## Spectrum analysis throughput

Build the portable core for x64 Release. Link a standalone harness against
`vizrack_builtin_core` and keep timing and signal generation outside the
engine. For each of 44.1, 48 and 96 kHz, repeat a 1,600-frame block using
`p = 2πi / sampleRate` for sample index `i` within the block.

```text
left  =  0.1 sin(440p) + 0.07 sin(1900p)
right = -0.1 sin(440p) + 0.08 sin(16000p)
```

Warm both engines for 100 blocks. Measure 3,000 calls to Cumulative Spectrum's
`ingest` and 12,000 calls to the 3D spectrum's `update` separately. Reuse the
same input buffers, use the default animation step and exclude drawing from
the timed loops. Alternate the order of the before/after runs. After timing,
compare analyzed duration and band powers, and compare the point count and
coordinate checksum of a 960×540 3D frame.

On Windows build 26300, i7-13700KF, MSVC 19.51, the median elapsed times from
five runs per build were:

| Sample rate | Cumulative Spectrum | 3D spectrum |
| --- | ---: | ---: |
| 44.1 kHz | 156.40 → 96.99 ms | 98.09 → 91.95 ms |
| 48 kHz | 155.01 → 98.39 ms | 99.13 → 91.18 ms |
| 96 kHz | 188.51 → 105.95 ms | 96.46 → 89.23 ms |

Analyzed durations, 3D point counts and coordinate checksums matched at all
three rates. The largest absolute change in band power was (4.59 × 10⁻¹¹).
These measurements cover engine throughput in isolation.

## Oscilloscope frame rate

Use the real Win32 message loop and the view's own timer for this check.
The renderer microbenchmark above deliberately bypasses both.

1. Attach the Release x64 oscilloscope view to a 1920×1080 client with
   GPU selected, captions on, scale 70 and smoothing 1. Set 120 FPS.
2. Feed 400 stereo samples per tick at 48 kHz via the ring. For time t in
   seconds use the following fixture, starting at t = 0.

   ```text
   L = 0.1*sin(440*t) + 0.04*sin(2000*t + 600*sin(3*t)) + 0.01*sin(12000*t + 2000*sin(4*t))
   R = 0.15*sin(700*t)
   ```

3. After one second of warm-up, count completed WM_PAINT callbacks over
   60 seconds using a steady clock. Verify the GPU stayed active. Record
   refresh requests separately from completed paints and divide the latter
   by actual elapsed time. Repeat in history mode. Switch to CPU, resize,
   toggle captions, switch 120 → 30 → 120 and detach. Confirm the pacing
   thread stops at 30 FPS and on teardown.
4. Record display refresh and window visibility. Off-screen paints measure
   application throughput. Check distinct displayed frames separately using
   presentation tracing on a visible, unoccluded 120 Hz or faster display.

On 2026-12-14, Windows build 26300, i7-13700KF and RTX 4060, the off-screen
1080p test on a 60 Hz desktop produced these results with captions enabled.

| Mode | Refresh requests | Completed paints | Paints/s |
| --- | ---: | ---: | ---: |
| Waveform | 7,197 | 7,197 | 119.94 |
| History | 7,198 | 7,198 | 119.96 |

Physical 120 Hz presentation remains [pending](ROADMAP.md#pending-verification).

### Renderer coverage

On 2026-12-14 the Release application opened and exited with default GPU
and explicit CPU settings in Oscilloscope, Rhythm Ripple, Star Guitar and
Cumulative Spectrum. The 960×540 image comparison without captions gave
mean absolute RGB differences of 0.86 and 0.18 for waveform and history,
0.15 for Rhythm Ripple, 0.18 for Star Guitar and 1.30 for Cumulative Spectrum
(1.41 with the plot scaled to 150%).

## Reference track comparison

Verified on 2026-12-10 with the Release x64 build of `82fbd1a` on Windows build
26300. The [WAV regression test](../tests/test_main.cpp) runs under `ctest`.

The compressed-file check used a two-second stereo PCM16 WAV at 48 kHz with
900 Hz on the left and 3,600 Hz on the right, at peak sample values of 12,000
and 7,000 respectively. Encode copies with FFmpeg using
`libmp3lame` for MP3, `flac` for FLAC, `aac` in MP4 for M4A, `aac` in ADTS for
AAC, and `wmav2` in ASF for WMA. Use 192 kbit/s for the lossy encodes. Run
`analyzeReferenceTrack` on the source and each copy. Require `loaded` for each
file, normalize the 30 band powers by their sum, and sum the absolute
differences against the WAV. The pass limit was 0.00001 for lossless audio and
0.02 for lossy audio.

| File | Sum of absolute band-share differences | Result |
| --- | ---: | --- |
| MP3 | 0.000148267 | Pass |
| FLAC | 0 | Pass |
| M4A (AAC) | 0.000637297 | Pass |
| AAC (ADTS) | 0.000637297 | Pass |
| WMA (WMA v2) | 0.000112307 | Pass |

The cumulative spectrum startup and shutdown smoke test passed. To verify the
file dialog, open **Load reference track…**, select one of
the encoded files, and verify that its name and orange curve appear. Reopen the
dialog and cancel to check that the selected reference stays in place.

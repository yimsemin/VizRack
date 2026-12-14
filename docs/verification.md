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

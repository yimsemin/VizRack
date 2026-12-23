# Built-in Visualizer Core

## Purpose and current scope

The Windows EXE uses the portable built-in visualizer core. A future browser
build can use the same signal processing and scene code. The core owns the
following behavior.

- Oscilloscope waveform and history computation.
- Art-visualizer low/mid/high-band and stereo response computation.
- Campfire beat/frequency response, ten-second silence decay, rising turbulence,
  lifetime-based embers, star trails around one shared celestial rotation axis, a
  shooting star roughly once per minute, and a horizontally rotating view of the
  fire pit at a fixed elevation. Glowing gas, logs and stones share a depth buffer.
- 3D spectrum: the hand-written 1024-point FFT, 40 logarithmic bands, the 72-slot
  time-history buffer, frame-time-based slice advance, the quarter-view
  perspective surface (`CLASSIC CASCADE`) and the non-fading hidden-line ridge
  stack (margins, edge clamping, contrast curve and pen jitter — `JOY DIVISION`),
  plus the depth/height 0–100 options (50 is the reference value; each style
  has a different response curve), Joy Division's tilt, the Classic Cascade
  orbit camera (float yaw/pitch, perspective, back-to-front slice ordering
  from any side).
- Shape layout and animation state for the six art scenes.
- Shared palette names and base colors in `visualizer_palette.h`. Art and 3D
  spectrum interpret the same colors for their geometry. Their settings slots
  preserve the original palette assignments. The Windows menu uses the three
  base accent colors as a preview and sorts choices by name.
- Star Guitar: [band detection, object mapping and ambient scenery](STAR_GUITAR_FREQUENCY_BANDS.md),
  plus parallax geometry and grow-in animation.
- Rhythm Ripple: three-band envelope hit detection, merging of band detections
  within 12 ms of the first hit, and the geometry and timing of ripples.
  The first detection sets the start time and later detections can refine its
  size. Sync delay applies to audio hits at their position in the input batch.
  Clicks drop a ripple immediately.
- Option defaults and correction of invalid values.
- The spectrum engines share a radix-2 FFT. The 3D spectrum caches its band
  mapping by sample rate, and Cumulative Spectrum measures both channels with
  one complex transform. See [the analysis benchmark](https://github.com/yimsemin/VizRack/blob/main/docs/verification.md#spectrum-analysis-throughput).
- Cumulative Spectrum: a stereo power spectrum averaged over active audio in
  roughly one-third-octave bands. Reference mode aligns total power over bands
  covered by both spectra. The silence gate, pause and reset preserve the
  measurement boundaries. The optional live line shows the latest completed
  FFT window on the reference scale. With the reference hidden, the live line
  and the cumulative comparison each use their strongest band as 0 dB.
- The platform-neutral minimal drawing commands.

WASAPI, Win32 windows and menus, Direct2D, GDI+, VST3 and file storage stay Windows-only. A
future web build's audio input, Canvas, browser storage and offline cache belong
to the web adapter.

## Code ownership

| Location | Responsibility | Forbidden dependencies |
| --- | --- | --- |
| `src/builtin/draw_list.*` | Colour/point and minimal render-command contract | OS, graphics API, DOM |
| `src/builtin/visualizer_palette.h` | Shared palette names and base colors | OS, UI, localization |
| `src/builtin/radix2_fft.h` | FFT shared by the spectrum engines | OS, graphics API, I/O |
| `src/builtin/art_visualizer_engine.*` | Analysis, scenes, palettes, animation | Win32/GDI+, WASAPI, VST3, I/O |
| `src/builtin/campfire_engine.*` | Beat analysis, flame/log/ember/smoke/star geometry and animation | Win32/GDI+, WASAPI, VST3, I/O |
| `src/builtin/oscilloscope_engine.*` | Waveform, circular history, option correction | Win32/GDI+, WASAPI, VST3, I/O |
| `src/builtin/spectrum3d_engine.*` | FFT, logarithmic bands, time-axis history, two shapes and palettes | Win32/GDI+, WASAPI, VST3, I/O |
| `src/builtin/star_guitar_engine.*` | Eight-sub-band peak detection, layer/object mapping, parallax scenery geometry | Win32/GDI+, WASAPI, VST3, I/O |
| `src/builtin/rhythm_ripple_engine.*` | Band onset detection, ripple geometry and animation | Win32/GDI+, WASAPI, VST3, I/O |
| `src/builtin/cumulative_spectrum_engine.*` | Silence gate, cumulative stereo band power, analyzed time, spectrum chart geometry | Win32/GDI+, WASAPI, VST3, I/O |
| `src/builtin/frequency_response.*` | Numeric FR export parsing and interpolation | Filesystem, OS, UI |
| `src/ui/gdi_draw_list_renderer.*` | Translate shared commands into GDI+ calls | Scene/DSP formulas |
| `src/ui/gpu_draw_list_renderer.*` | Translate shared commands into Direct2D calls | Scene/DSP formulas |
| `src/ui/draw_list_presenter.*` | Frame pacing, GPU selection and CPU fallback | Scene/DSP formulas |
| `src/ui/gdi_back_buffer.*` | Win32 back buffer rebuilt only on resize | Scene/DSP formulas |
| `src/ui/*_view.*` | Ring input, timers, menus, keyboard, text overlays | Scene duplication |

The `vizrack_builtin_core` CMake target is declared before the VST3 and Windows
targets. Configuring the top-level CMake on a non-Windows platform currently
produces only this core target, so a platform header that leaks in by mistake is
caught early. The Windows EXE links the same static library.

## Execution flow

```text
WASAPI capture thread
    │  StereoFrameRing (float32 L/R, non-blocking)
    ▼
Win32 built-in view timer
    │  copies a bounded batch into reusable input buffers
    ▼
Shared C++ engine
    │  analysis and state update → DrawList
    ▼
GDI+ or Direct2D command translator
    │  reused back buffer
    ▼
Win32 child HWND
```

Cumulative Spectrum reads up to the ring's capacity per refresh to measure
elapsed audio time independently of the UI refresh rate. It discards its
partial FFT window at input gaps and keeps completed measurements.

In a future web build the middle `shared C++ engine → DrawList` does not change.
The front is replaced with user-permitted browser audio input and the back with
Canvas 2D or another browser renderer. A new scene or response formula edited
once in `src/builtin` is therefore used by both products.

### Cumulative Spectrum references

In comparison mode the orange line is the selected reference and the bars are
the captured signal. 0 dB represents the reference's total power. The reference
stays fixed. The bars use a common gain calculated from the bands covered by
both spectra. Bars and the live curve cover the measured range, including
bands outside the selected reference. The orange curve ends at the last band
with reference data. The legend below the title identifies the active reference
and any live or headphone estimate curves. The elapsed analysis time appears
next to the status. Hover over a band to read its frequency range, captured
level, reference level and difference. The chart shows 0 to −40 dB. The hover
readout still reports levels below that range. With the reference hidden,
0 dB represents the strongest band across the captured and FR-estimated spectra.

- Default: [Elowsson & Friberg, AES 9762, §3.2](https://www.diva-portal.org/smash/get/diva2%3A1108529/FULLTEXT02#page=6).
  Integrate the fitted power density over the full VizRack bands inside the
  published 30 Hz–15.7 kHz range.
- [AES75 Music-Noise](https://aes.org/standards/AES75/). The app ships only the
  30 band powers measured by the same engine from the official 48 kHz mono
  PCM16 WAV. This is a loudspeaker test signal.

The right-click menu groups references and frequency guides under their own
headings. Each preset submenu offers a selection command and a source link.

Choose **Load reference track…** to use a local WAV, MP3, FLAC, M4A, AAC, or WMA
file, depending on the Windows media features and codecs installed. VizRack
measures the file in the background using the same active-audio analysis as
playback. The file is never played. Mono files are measured as equal left and
right channels. For multichannel files VizRack measures front left and right.
When analysis completes, the orange curve becomes the track's average spectrum
and the chart shows its file name. Playback measurements keep accumulating
during analysis unless paused. **Cancel track analysis** keeps the previous
reference, as does a failed import. The track reference lasts until you select
another reference or close VizRack.

The default uses [Robert Harley's ten frequency regions](https://www.crutchfield.com/learn/homeaudio/introguideexcerpt.html).
The Stereophile guide uses J. Gordon Holt's broad divisions, with boundaries at
160 Hz and 1.3 kHz and labels shown from 20 Hz to 20 kHz.
[Midrange definition](https://www.stereophile.com/content/sounds-audio-glossary-glossary-i-m) ·
[Treble definition](https://www.stereophile.com/content/sounds-audio-glossary-glossary-t-u)

The selected guide labels the chart and hover readout independently of the
measured bands and reference levels.

### Headphone frequency response comparison

Right-click Cumulative Spectrum and open **Headphone FR comparison**.

- **Load measurement and target…** reads two response files. Select the raw
  measurement first and a target intended for the same measurement rig second.
  Files may use [Squiglink's REW text format](https://documentation.squig.link/squigglers/managing-a-database)
  or [AutoEq's numerical CSV format](https://github.com/jaakkopasanen/AutoEq/blob/master/autoeq/csv.py).
  For stereo measurements, use the source's averaged curve when available.
- **Load target deviation…** reads the AutoEq result CSV's `error` column
  (measured response minus the target), or a two-column file containing Hz and
  signed dB deviation. For example, use the header `frequency,deviation_db`
  followed by rows such as `20,4` and `20000,-3`.

The pink line uses the audio already accumulated. At each one-third-octave
band center, the engine interpolates the response on a log-frequency axis and
applies its deviation as a power gain of 10^(dB/10). It matches total power
over the covered bands to compare spectral balance at a common scale. The pink
line stops outside the imported frequency range. The hover readout shows the estimated level and its
change from the captured spectrum. The estimate uses one curve for the stereo
average and does not send equalization to the audio device.

## The `DrawList` contract

The current commands are a vertical gradient, a radial ellipse gradient, a line,
a polyline, an arc, a filled or outlined ellipse, a filled or outlined polygon,
a filled rectangle and a premultiplied ARGB bitmap. Bitmap rows run top to
bottom in a reusable pixel buffer owned by the draw list. Commands hold
no GDI+ or Canvas objects. For the radial ellipse gradient, `primary` is the
centre colour and `secondary` is the edge colour. Text stays in the adapter
because it is close to menu and status display and to localization.

When building a new scene, prefer combining existing commands. If a new command
is genuinely required, that is a renderer-contract change, not a simple scene
edit: every renderer and its tests must change in the same commit. This rule
prevents editing one adapter and breaking another.

Shared source alone does not automatically guarantee pixel-identical output.
Direct2D, GDI+ and Canvas can differ in anti-aliasing, line caps and alpha compositing, so
once a web renderer exists, add per-command contract tests and
representative-scene image comparisons.

## Performance design

To keep runtime cost down, this split follows these principles:

- The view reads from the ring straight into the engine's fixed arrays instead of
  building a separate temporary sample vector.
- The oscilloscope's latest waveform and roughly 15-second history use a
  fixed-size circular buffer rather than `memmove`.
- Scene scratch vectors and the `DrawList` are reserved once to their maximum,
  then cleared each frame to reuse the capacity.
- Rendered point counts are capped at 2,048 per oscilloscope channel and 720 per
  art-scene path.
- The Win32 compatible DC and bitmap are created only when the window size
  changes, not every frame.
- GDI+ solid pens and brushes are reused within a frame rather than created per
  command.
- Art-scene decay and phase advance use the measured frame interval, so behaviour
  differs less across refresh rates.
- Campfire's natural motion and decay also use the measured frame interval, and
  the fire pit bitmap follows the shorter client edge up to 4320 pixels.
  Stones and logs use four samples per pixel in the lower part of the scene.
  Partly covered edge pixels blend in the flame behind them.
  Optional high quality extends that sampling to the flames, uses four times
  the segments per tongue and resolves occlusion before averaging the samples.
  Short overlapping flames keep the centre lit even at minimum flame amount.
  Each attachment supplies a fresh ignition seed. Successive flames start
  at different angles and distances from the centre. A nearby
  flame can join the same rising path. The logs and a single ring of
  separate stones occlude the fire according to their depth.
  Embers update lifetime
  and velocity in a fixed array; the stars share one deterministic elliptical
  rotation transform and delayed pulses held in a fixed array. The shooting star
  is likewise reserved as a single fixed state, so no new container is allocated
  per frame.

This core does not run in the audio callback; it runs at UI refresh time. Because
the sample count, shape count and bitmap size are bounded, CPU and memory use do
not grow without limit as the window grows or the process runs longer. Campfire's
bitmap cost rises with the window up to its size limit. `PULSE MATRIX` emits the
most shape commands, roughly 1,000; it is tested to stay within the reserved
capacity even in a large window.

Compare renderer changes using the [rendering protocol](https://github.com/yimsemin/VizRack/blob/main/docs/verification.md#rendering-comparison).

## Changing a built-in feature

1. Edit scenes, analysis, palettes or options in `src/builtin`.
2. If only existing `DrawPrimitive`s were used, the Win32 adapter normally needs
   no change.
3. If the command contract changed, update every renderer in the same commit.
4. In `VizRackTests`, verify every scene and palette, valid coordinates and point
   ranges, option correction, and capacity reuse across repeated frames.
5. Run the [local Windows checks](../README.md#building-and-packaging) and
   verify visual changes by hand with real audio.
6. Once a web target exists, bind the native and web builds to the same CI change
   conditions.

The field names and meanings of persisted settings must also be shared by both
adapters. The browser storage format itself may differ, but the option structs
and defaults passed to the engine must follow the shared headers. Campfire's
flame response, amount, speed, merging, star travel speed, star idle brightness, star music response and
ember amount and intensity are all 0–100 values in `CampfireOptions`,
range-corrected by the engine. The flame-response default is 20; the previous
strong response corresponds to about 80. Both `flameSpeed` and `flameMerge`
default to 50. `flameAmount` selects 4–19 ignition sites, with 9 at the default
of 50. Speed scales ignition and decay from half to double speed.
Merging controls how far and how early adjacent flames converge. The engine wraps
`yawDegrees` to 0–359°.

## Minimum work for a future web build

Starting web work needs a thin connection layer, not a rewrite or a translation
of the shared engine.

1. Compile `vizrack_builtin_core` to Emscripten/WebAssembly.
2. Add a small binding that exposes the PCM input span, `update`, `buildFrame` and
   option read/write.
3. Write a renderer that translates `DrawList` commands into Canvas 2D calls.
4. Implement the permission-gated audio input and the UI and storage in the
   browser adapter.
5. Decide static-asset caching, offline start and deployment configuration in the
   web adapter.

VST3 hosting is not part of this path. Browser security policy also means you
cannot assume unconditional system-wide audio capture the way the Windows EXE
has; that is a product constraint of the web input adapter, not of the shared
core.

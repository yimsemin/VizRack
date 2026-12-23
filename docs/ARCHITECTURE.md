# VizRack Architecture

## Invariants

VizRack is a monitoring-only host. It reads a Windows render endpoint through
WASAPI shared loopback and feeds a copy to one selected built-in visualization
or whitelisted visualization VST3. VST output is discarded. It never creates
a render client, changes the default endpoint, inserts itself into the playback graph or requires a
virtual audio driver.

The shared visualization contract is stereo float32 input. Built-in views are
GDI/GDI+ or Direct2D child HWNDs; external plug-ins require a Windows x64 VST3 Audio Effect and
a Win32 `IPlugView`. Multichannel capture selects only Front Left/Front Right.
The application intentionally has no generic VST scanner.

## Components

| Component | Responsibility |
| --- | --- |
| `App` | Lifetime, selected plug-in transition, settings and shutdown |
| `MainWindow` | Win32 frame, title/menu state and visualization child parent |
| `WasapiCapture` | Loopback capture, format conversion, device events and reconnect |
| `StereoFrameRing` | Fixed-capacity SPSC audio transfer |
| `builtin::*Engine` | Platform-neutral analysis and scene geometry, one per built-in visualizer — see the "Code ownership" table in `docs/BUILTIN_VISUALIZER_CORE.md` for the current list and what each owns |
| `builtin::DrawList` | Minimal renderer-neutral primitive and point buffer contract |
| Built-in `*View` adapters | Win32 input, timers, menus and text overlays |
| `GdiDrawListRenderer` / `GdiBackBuffer` | GDI+ command translation and size-stable back buffering |
| `DrawListPresenter` / `GpuDrawListRenderer` | Frame pacing, renderer selection, Direct2D hardware drawing and GDI interop for overlays |
| `VstHost` | VST3 factory, processing, state and editor lifetime |
| `plugin_catalog` | Stable IDs, matching rules, search locations, labels and official URLs |
| `core/i18n` | UI string catalog (English/Korean) and language resolution |
| `plugin_discovery` | Definition-scoped enumeration and compatibility validation |
| `plugin_storage` | Per-ID location and state paths |
| `atomic_file` | Shared write-through replacement for persistent files |
| `ReconnectPolicy` | Bounded retry state and delays |
| `Logger` | Diagnostics and size-based rotation |

## Data flow and threads

```text
Windows audio engine
       │ WASAPI shared loopback (read only)
       ▼
Capture thread
  event wait → mix-format conversion → Front L/R
       │ non-blocking SPSC ring
       ├─ built-in selected → Win32 UI timer → recent audio batch
       │       → portable built-in engine → DrawList → Direct2D or GDI/GDI+ back buffer
       │
       └─ VST3 selected → VST processing thread
            newest backlog → preallocated 2,048-frame buffers
                 │ selected VST3 process(); output discarded
                 ▼
            Win32 UI thread → IPlugView/OpenGL child → controller edits
```

The capture thread performs no file I/O or UI work. If the consumer falls
behind, old monitoring frames are dropped instead of blocking capture or
accumulating latency. Only the selected visualization consumes the ring. The
VST processing thread sends periodic silence while idle so meters can preserve
their decay behavior; the built-in view needs no additional worker thread.

Star Guitar and Rhythm Ripple consume the latest contiguous batch along with
its sample rate. The ring identifies skipped frames and WASAPI stream
boundaries. On a break, the views reset the detectors before feeding the next
batch. Existing scenery and visible ripples can continue animating.

## Built-in portability boundary

`src/builtin` is a standard C++20 target with no Windows, graphics-API, VST3, I/O
or application-lifetime dependency. It owns the behaviour a future browser build
must keep identical — analysis, histories, animation, scenes, palettes, option
normalization, geometry — and the Win32 views only feed it samples and render the
resulting `DrawList`. Ownership table, performance constraints and the
change procedure: [`BUILTIN_VISUALIZER_CORE.md`](BUILTIN_VISUALIZER_CORE.md).

## Localization

The UI ships in English (the neutral default) and Korean. `App::initialize`
resolves `Settings::uiLanguage` (`auto` / `en` / `ko`) through `resolveUiLanguage()`
— `auto` reads the first OS preferred UI language, falling back to English — and
calls `setUiLanguage()` before the window is built. View ▸ Language switches
it live and rebuilds the menu bar.

Every user-facing string comes from `core/i18n`: `tr(Str)` for UTF-8, `trw(Str)`
for the wide strings Win32 needs. The catalog is the X-macro list in
`core/i18n_strings.inc` — one `VIZRACK_STR(Id, "English", "한국어")` row per string,
expanded into the `Str` enum and both language tables, so a half-translated row
fails to compile; a `test_main.cpp` case checks every `Str` is non-empty in both
languages. Format placeholders are `std::format`-style (`{}`) composed with
`std::vformat`, so a translation can reorder arguments. A diagnostic is
English-only: the UI localizes just the MessageBox title and shows the English
detail beneath it. Localized captions can include a portable engine's canonical
preset name or an official product or work name as data.

The string rules to follow when adding UI text are in `AGENTS.md` ▸ Localization.

## UI conventions

The menu bar is `File` (Exit only) · `View` (visualizer options, output device,
always-on-top, borderless, overlay text, opacity, language) · `Plug-in` (the catalog) · `Help` — the
conventional Windows grouping, so Exit lives in File rather than mixed into a
settings catch-all. The borderless window has no bar; its right-click / F10 /
Alt context menu is the `View` popup with Exit spliced onto the end for that
one call (`MainWindow::showContextMenu`), since it is otherwise unreachable
while borderless.

A `PluginKind::builtIn` catalog entry is a single item directly under
`Plug-in`. Clicking the name activates it immediately (`kCommandPluginSelectBase`).
Each `PluginKind::vst3` entry has a submenu with `Auto-detect and use`, file and
folder pickers, and a link to the install page.

Built-in overlay text uses the GDI+ fonts `overlayTitleFont()` and
`overlaySmallFont()` from `src/ui/overlay_font.h`. They use the Windows system
font Segoe UI at 18 and 16 logical pixels, respectively, and scale with the
window DPI. The options hint sits at the bottom right, and Cumulative Spectrum
labels use the scaled chart coordinates.
Pass stylized titles through `overlayCaps()`. `Settings::showOverlayText`
(View ▸ Show overlay text) controls each view's `drawOverlay` call, which draws
captions such as the title and control hint. Chart labels and readouts drawn
with the visualization stay visible.

The canvas right-click menu and **View ▸ Visualizer options…** open the same
built-in options. The latter also appears in the borderless window menu. The
menu starts with visualizer-specific controls and ends with **Rendering** and
**Restore default options**. Restoring defaults applies to the current
visualizer. Cumulative Spectrum keeps the measured audio and pause state, and
has a separate **Clear analysis history** command. The shared options hint is
`Str::HintRightClickOptions`. A mouse gesture may change the same value directly — Classic
Cascade turns with a left drag (`WM_LBUTTONDOWN` captures the mouse, `WM_MOUSEMOVE` feeds
yaw/pitch into the engine, `WM_LBUTTONUP` persists). The wheel changes perspective immediately
and saves the latest value after 180 ms of wheel inactivity or on teardown.
The menu offers the same controls. Rhythm Ripple's left click drops one extra ripple
at the cursor (`dropRippleAt`) — an action, not a setting. Elsewhere a left click only moves
keyboard focus to the view (`WM_LBUTTONDOWN` → `SetFocus`). `C` cycles through
the same alphabetical order as the palette menu in each view that offers palettes.

## Audio capture and recovery

`IAudioClient` uses shared loopback, event callbacks and `NOPERSIST`. Endpoint
mix formats supported by the converter are PCM16, packed PCM24,
valid-bits-in-PCM32 and float32. `WAVE_FORMAT_EXTENSIBLE` channel masks locate
Front L/R; without a mask, channels 0 and 1 are used.

`IMMNotificationClient`, capture failures and `WM_POWERBROADCAST` request
reinitialization. Retry delay grows from 500 ms to 16 seconds and resets after
a device event or successful connection. The producer stays non-blocking while
a plug-in is switched or audio is reconnecting.

## Plug-in model

`PluginDefinition` is the only plug-in-specific configuration surface. Its kind
selects the built-in or VST3 activation path, and it contains a filesystem-safe
immutable ID, display/vendor/class metadata,
optional binary marker, dedicated search files/directories, edition label,
official URL and an optional `inspiration` string. Discovery checks only the
selected definition's saved location and search locations, then validates AMD64
PE, marker and VST3 factory data.

A non-empty `inspiration` identifies the artist or work credited by a built-in.
The localized credit appears in the overlay and under Help ▸ Credits, which
also notes that the credited names stay with their owners and outside VizRack's
MIT License.

The `Plug-in` menu-bar label is static (`Str::MenuPlugin`); the overlay text
shows which visualizer is running. A `PluginKind::vst3`
entry's submenu has a **Properties...** item
(`kCommandPluginPropertiesBase`, `App::showPluginProperties`) that re-runs
discovery on demand and shows name/version/edition/module path in a dialog —
this is where `editionForStatus`'s mvMeter2 GPU/noGPU detection surfaces,
without needing a per-plugin special case in the menu-bar label itself.

The first catalog entry remains `builtin-oscilloscope`, so a fresh portable data
folder always starts without an external dependency. `builtin-art-visualizer`
adds six switchable scenes and uses the shared palettes. `builtin-campfire` adds a dedicated
procedural flame whose natural motion continues without audio. Beat transients change
flame height without widening its base, high frequencies emit rising embers, and stars
share one celestial rotation axis and leave fading elliptical trails in the same
direction. A beat schedules pulses for different subsets of stars with short delays
instead of flashing the whole sky at once. A deterministic random timer emits one brief
shooting star roughly once per minute. After ten seconds without an audible signal the
fire and its surrounding glow settle to a small idle state. The scene has no horizon or
ground plane. Drag horizontally or press the left and right arrow keys to rotate
the fire pit at a fixed elevation. The right-click menu offers 15° steps and a
reset. Portable settings store the angle in `campfireYawDegrees`. The engine
projects stones and logs into a depth buffer and integrates light from rising
volumes of gas up to the nearest visible surface along each viewing ray.
Right-click options control flame response, amount, growth and fade speed, merging,
star speed/brightness/response and ember
amount/intensity on a normalized 0–100 scale; those values are additive fields in the
portable settings schema. High quality is off by default. It smooths flame
edges at the cost of extra processing and memory, especially at 4K.

### GPU rendering

All built-ins use `DrawListPresenter`. Each saves its GPU preference in
`artGpu`, `campfireGpu`, `spectrum3dGpu`, `joyDivisionGpu`, `starGuitarGpu`,
`rhythmRippleGpu`, `oscilloscopeGpu` or `cumulativeSpectrumGpu` (default true).
Direct2D failure replays the same frame through GDI+ until GPU retry or
reattachment. Both paths apply the same DPI scale to the cumulative spectrum
plot, with readouts and hover labels drawn separately from optional captions.
The Direct2D renderer keeps bounded gradient brush caches per render target
and sends path vertices in batches. See [the rendering benchmark](https://github.com/yimsemin/VizRack/blob/main/docs/verification.md#direct2d-allocation-and-wheel-save-comparison).

### Refresh rates

Art, Campfire and both cascade views target 30 FPS, dropping to 15 after
eight consecutive paints above 33 ms and recovering after 30 below 25 ms.
Their audio timer continues at 16 ms. Star Guitar and Rhythm Ripple request a
paint every 16 ms (about 60 updates per second). Cumulative Spectrum polls
audio every 50 ms (20 times per second) and repaints on changes. Timer
intervals and target rates describe frame requests. The display, message
loop, and renderer determine delivered frames.

Oscilloscope waveform and history share the renderer setting and
15 / 30 / 60 / 120 FPS selection. The default is 60 FPS.
Direct2D uses immediate presentation. At 120 FPS a pacing thread posts
at most one pending refresh to the UI thread every 8.33 ms, bypassing the
10 ms minimum of SetTimer. The UI thread reads audio and paints. Changing
rates or destroying the window stops and joins the thread. The other three
rates use window timers. See [frame-rate verification](https://github.com/yimsemin/VizRack/blob/main/docs/verification.md#oscilloscope-frame-rate).

### Spectrum views

`builtin-spectrum3d` and `builtin-joydivision` share one `Spectrum3dEngine`: a
hand-written 1024-point radix-2 FFT feeds 40 log-spaced bands whose newest spectrum is
pushed to the front of a fixed 72-slice history buffer while older slices recede. The
slice cadence follows elapsed time so scrolling stays consistent across refresh rates.
`builtin-spectrum3d` renders a quarter-view perspective **surface** — filled strips
between consecutive time slices plus rib outlines (`CLASSIC CASCADE`).
`builtin-joydivision` stacks hidden-line ridge curves at full strength (no depth fade)
inside a centred plot box, with the outer band edges held flat on the baseline, a
crest-to-trough contrast curve and a deterministic per-slice pen tremble (`JOY
DIVISION`). Style is fixed per catalog entry. Both styles read the
`depth` and `heightScale` knobs (normalized 0–100, `50` is the reference look) and the
shared palette through their own color treatments. `joydivision` adds `tilt`;
Classic Cascade is an orbit camera with float `yaw` (degrees, wrapped to (-180, 180]),
`pitch` (clamped to [-90, 90]) and `perspective` (0–100, camera distance), so any side of
the surface, including from behind, can be shown. Slices draw farthest first and the
order flips when the camera passes behind the surface, so age fading reads as the trail
vanishing toward the viewer. Each is an additive `spectrum3d*` / `joyDivision*` field in
the settings schema; the pre-orbit `spectrum3dRotation` / `spectrum3dTilt` knobs are still
read and converted to yaw / pitch.

The `mvmeter2` definition uses
TBProAudio/mvMeter2 factory metadata and accepts both the GPU and noGPU x64 modules.
Renderer-specific binary markers are intentionally not required because both editions
expose compatible factory metadata.
`mvmeter2` is a plug-in ID, not an application ID.

Switching follows one transaction:

1. Retain the current kind, descriptor and definition.
2. Stop the current consumer and save VST3 state when applicable.
3. Detach the built-in view or VST3 editor and unload the module when applicable.
4. Attach and start the target kind.
5. Commit selection and VST3 location only after success.
6. If activation fails, restore the previous built-in view or VST3 instance.

Adding a plug-in that satisfies the existing processing contract normally
requires only one catalog entry. A different bus, sample format or editor
contract must be represented as a host capability and implemented centrally;
do not add parallel plug-in-specific menu, discovery or storage paths.

## Editor sizing

The view is hosted in a clipped child HWND. `IPlugFrame::resizeView`,
`IPlugViewContentScaleSupport`, `WM_DPICHANGED` and `onSize` cover plug-in and
host sizing. When `canResize()` is false, the frame removes its external resize
border and maximize button, then follows the view's requested size exactly.
This prevents clipped content and unused margins while preserving a plug-in's
own resize control.

All built-in views always fill the same clipped parent and accept any positive
host size, so they share window/menu behavior without VST3 sizing code.

## Portable state

All paths derive from `GetModuleFileNameW`:

```text
data/
├─ settings.json
├─ plugins/<plugin-id>/
│  ├─ location.txt
│  ├─ plugin-state.bin
│  └─ plugin-state.corrupt.bin
├─ logs/vizrack[.N].log
└─ crash-*.dmp
```

Settings, location and state writes share the atomic-file helper. The state
envelope stores a version, VST class ID, separate component/controller blobs
and CRC32. Invalid state is quarantined and the plug-in starts with defaults.
Missing state on first use is normal and silent. Restore diagnostics for a
successfully opened plug-in are written only to the log, not the window status.
Stable IDs isolate state across plug-ins; never rename a released ID without an
explicit migration. If the settings file is unreadable or uses an unsupported
schema, VizRack uses temporary defaults and preserves the file. There is no
AppData or registry fallback.

## Shutdown order

1. Stop and join WASAPI capture.
2. Stop and join VST processing (`setProcessing(false)`, then `setActive(false)`).
3. Save VST3 state when portable storage is writable.
4. Remove `IPlugView` and clear its frame, or destroy the built-in child view.
5. Release VST objects, unload the module and save window settings.

This prevents callbacks into destroyed UI or plug-in objects.

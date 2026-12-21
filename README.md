<!-- README.ko.md mirrors the introduction, Getting started, and Portable storage. -->

# VizRack

English · [한국어](README.ko.md)

VizRack is a portable Windows visualizer for system audio, with waveforms,
spectrum charts, and music-reactive scenes.

## Getting started

VizRack requires an x64 PC running Windows 10 version 1703 or later, or Windows 11.

1. Download `VizRack-win-x64.zip` from [Releases](https://github.com/yimsemin/VizRack/releases) and extract it to a writable folder.
2. Run `VizRack.exe` and play audio. Choose a visualizer from **Plug-in**.

Open the current visualizer's options by right-clicking the display. In
borderless mode, press `F10` or tap `Alt` to open the window menu.

If the visualization does not respond, check **View ▸ Output device**.

## Portable storage

VizRack stores settings, plug-in locations, and logs in `data/` next to
`VizRack.exe`. Playback samples stay in memory. To start with defaults, quit
VizRack and rename `data/`. The troubleshooting log is `data/logs/vizrack.log`.

## Optional external visualizers

Install the Windows x64 VST 3 build of
[mvMeter2](https://www.tbproaudio.de/products/mvmeter2) or
[AnSpec](https://www.voxengo.com/product/anspec/). Select **Auto-detect and use**
under its **Plug-in** submenu, or select the plug-in file or folder there.

## Building and packaging

Install Visual Studio Build Tools 2026 with **Desktop development with C++**,
the Windows SDK, CMake 4.2 or later, and Git. In Developer PowerShell, check
out the pinned Steinberg VST 3 SDK with its submodules:

```powershell
git clone --branch v3.8.1_build_84 --depth 1 --recurse-submodules --shallow-submodules https://github.com/steinbergmedia/vst3sdk.git external/vst3sdk
```

Use `-DVIZRACK_VST3_SDK_PATH=<path>` during CMake configuration to reuse an
existing SDK checkout at the pinned revision.

```powershell
cmake --preset vs2026-x64
cmake --build --preset release
ctest --preset release
$smoke = Start-Process .\out\latest\VizRack.exe -ArgumentList --smoke-test -Wait -PassThru
if ($smoke.ExitCode -ne 0) { throw "Smoke test failed ($($smoke.ExitCode))" }
```

The Release build writes the app to `out/latest/`. Create the portable ZIP and
its checksum under `tmp/package/`:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
```

[Architecture](docs/ARCHITECTURE.md) · [Visualizer core](docs/BUILTIN_VISUALIZER_CORE.md) ·
[Roadmap](docs/ROADMAP.md) · [Release process](docs/RELEASE_PROCESS.md)

## Credits

- **Joy Division** — inspired by Joy Division.
- **Star Guitar** — inspired by The Chemical Brothers and Michel Gondry's “Star Guitar”.

The credited names and works belong to their respective owners.

## License

VizRack's code and app icon are licensed under the [MIT License](LICENSE).
See [Third-party notices](THIRD_PARTY_NOTICES.md) for the Steinberg VST 3 SDK
and other components. VST is a registered trademark of Steinberg Media
Technologies GmbH.

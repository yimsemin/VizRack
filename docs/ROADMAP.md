# Roadmap

## Pending verification

- **High refresh display.** Check distinct visible frames at 120 Hz or higher
  with the [oscilloscope frame-rate procedure](verification.md#oscilloscope-frame-rate).

- **Entry-level integrated graphics.** Run the [rendering comparison](verification.md#rendering-comparison)
  on a Windows x64 PC with only an integrated GPU. Check sustained 30 FPS at
  720p and 1080p, shared memory, power, and recovery after GPU failure.
  The i7-13700KF test PC exposes only an RTX 4060.

## Implemented

- **Built-in visualizer settings.** Open options from View or the visualization,
  restore the current view's defaults, and preview the shared palettes.
  See [UI conventions](ARCHITECTURE.md#ui-conventions).

- **GPU rendering.** All built-in views have independent GPU/CPU selection.
  See [rendering and fallback](ARCHITECTURE.md#gpu-rendering).

- **Cumulative Spectrum.** Compare the measured frequency balance with a built-in
  reference spectrum and overlay an estimate based on headphone frequency response.
  See [Cumulative Spectrum references](BUILTIN_VISUALIZER_CORE.md#cumulative-spectrum-references)
  and [headphone frequency response comparison](BUILTIN_VISUALIZER_CORE.md#headphone-frequency-response-comparison).

- **Reference track comparison.** Load a local audio file and compare its average
  spectrum with playback. See [Cumulative Spectrum references](BUILTIN_VISUALIZER_CORE.md#cumulative-spectrum-references)
  for supported formats and controls, and [verification](verification.md#reference-track-comparison)
  for the tested formats and remaining UI checks.

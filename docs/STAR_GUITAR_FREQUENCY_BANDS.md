# Star Guitar frequency bands

Star Guitar pans several layers of scenery across the screen at different
speeds. The following mapping uses the band edges in
`src/builtin/star_guitar_engine.h`.

| Band | Range | Object | Layer | Right-click control |
| --- | --- | --- | --- | --- |
| 0 | Below 80 Hz | Signal marker | Near | Low sensitivity |
| 1 | 80–300 Hz | Pine tree | Near | Low sensitivity |
| 2 | 300 Hz–1 kHz | Tree | Mid | Mid sensitivity |
| 3 | 1–4 kHz | Telephone pole | Mid | Mid sensitivity |
| 4 | 4–6 kHz | Stepped building | Far | Treble sensitivity |
| 5 | 6–10 kHz | Plain building | Far | Treble sensitivity |
| 6 | 10–16 kHz | Star | Sky | Air sensitivity |
| 7 | Above 16 kHz | Diagonal star | Sky | Air sensitivity |

## Audio response

Each band has a fourth-order filter at each applicable edge. Left and right
are filtered separately, then combined as RMS energy in 20 ms blocks. A band
above the sample rate's Nyquist frequency is disabled. Adjacent filters
overlap near their shared cutoff, and a sky band must have enough energy
relative to both neighbors to spawn a star. Instruments can contribute
energy to several bands at once.

A band triggers on a rise above its recent level, subject to an absolute
floor and a minimum interval between hits. Its reference follows higher
levels immediately and releases over time, so a steady note doesn't keep
triggering while the reference catches up. Trigger timing comes from the
audio block. Object size follows the level at detection.

Each of the four right-click sensitivity controls shares a pair of bands.
Higher values require a smaller rise. The midpoint is weighted by band
group, and the endpoints use the same thresholds across groups.

## Ambient scenery

The ground layers fill lulls with smaller objects on jittered timers. The
near layer fills with pines, the middle layer with trees or poles, and the
far layer with buildings. Only audio detections create stars. A full
second of silence creates one oversized building in the near layer. All
objects share the same grow-in animation.

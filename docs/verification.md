# Verification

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

The cumulative spectrum startup and shutdown smoke test passed. Interactive
verification remains open because the Windows automation tool denied access to
VizRack. To check the file dialog, open **Load reference track…**, select one of
the encoded files, and verify that its name and orange curve appear. Reopen the
dialog and cancel to check that the selected reference stays in place.

# Validation

## No licensed file required

The CTest target checks 45 graph schedules (five sizes, three flow fractions and three consecutive history banks), graph indices, invalid parameters and rejection of unrelated files. It was run on Windows x64, Android ARM64 and Debian under WSL2. The Linux check did not measure GPU performance.

## Reproducible GPU test

Use [tests/motion.py](../tests/motion.py) with the [replay CLI](../README.md#try-an-interpolation). Python 3 is sufficient. Use a separate output path for each multiplier. A textured target moves 16 pixels per input interval over eight intervals. The script counts the generated frames, checks that the target advances inside the correct interval, and measures its center against the expected position.

| Multiplier | Predictions | Adreno 840 median error | RTX 3080 Ti median error |
|---|---:|---:|---:|
| 2× | 8 | 0.079 px | 0.099 px |
| 3× | 16 | 0.179 px | 0.214 px |
| 4× | 24 | 0.239 px | 0.279 px |

This simple target checks time ordering. It does not predict how hair or occlusions will look in games. The CLI's timer includes upload, readback and waiting for the queue. It excludes file I/O.

## Run Lab

We rendered a runner on a road and withheld independently rendered frames at intermediate times. With the same 720p 30 FPS input and full flow resolution on both GPUs, the standalone tool produced 60, 120 and 180 intermediates. The mean absolute RGB channel differences between Android and Windows were 0.288, 0.285 and 0.285 on a 0–255 scale. The Android 4× midpoint matched 2× byte-for-byte. All 60 2× center crops matched those saved from the original Android prototype.

For the quality comparison we used 640 × 640 crops from 60 midpoint predictions at each resolution. The background band is 4–24 pixels outside the rendered silhouette at 720p, scaled to 8–48 pixels at 1440p. The table shows mean absolute luma error against the true render, averaging equally over predictions. Lower is better.

| Method | 720p | 1440p |
|---|---:|---:|
| Android 3.1 with experimental guard | 9.005 | 9.084 |
| Windows Lossless Scaling 4.0 | 8.678 | 8.422 |
| Android 4.0 | 8.683 | 8.410 |

On the 1440p crops the Android 4.0 output differed from the Windows Lossless Scaling 4.0 application by 0.399 RGB levels on average. Agreement with another implementation and fidelity to ground truth are different measurements.

## Limits of the Android preview

On two 1440p Xbox clips we held out every other picture, predicting 30 frames from a 15 FPS input. With 85% flow, average luma error in the 24–48 px outer band improved from 2.650 to 2.243. In the 0–8 px outer band it increased from 5.528 to 5.785. These results depend on the estimated silhouette and the larger motion of the held-out test.

The separate XStreaming Android preview on a 165 Hz Adreno 840 tablet averaged 59.77, 89.84 and 119.77 video-layer presentations per second in approximately eight-second 1440p Xbox runs with 30 FPS detected, 85% flow and FSR enabled. These are SurfaceFlinger presentation rates. They do not establish the number of unique visible pictures, long-term performance, power draw or input latency.
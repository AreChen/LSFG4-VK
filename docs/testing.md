# Validation

## No licensed file required

The CTest target checks 45 graph schedules (five sizes, three flow fractions and three consecutive history banks), graph indices, invalid parameters and rejection of unrelated files. It was run on Windows x64, Android ARM64 and Debian under WSL2. The Linux check did not measure GPU performance.

## Model import regression

CTest builds an in-memory PE fixture with the expected resource IDs and fake bytecode. It checks rejection of the unsupported payload, truncated sections, invalid offsets and oversized directory counts. No model is bundled. To test an owner-supplied file on the CPU:

~~~sh
build/ff4-tests "/path/to/Lossless.dll"
~~~

The optional test accepts the supported file, appends one unrelated byte in memory and checks that it still passes. It then changes bytes in DXBC payloads and checks rejection. These cases passed on Windows x64 and Linux under WSL2. The Android arm64 target was cross-compiled.

The Windows GPU regression used the same 512×320 input from `tests/motion.py`, 100% flow, original preprocessing, mixed FP16 and the same licensed file on an RTX 3080 Ti. Compared with the previous local build, all generated RGBA files matched byte for byte.

| Multiplier | Generated frames | Median position error |
| --- | ---: | ---: |
| 2× | 8 | 0.118 px |
| 3× | 16 | 0.227 px |
| 4× | 24 | 0.271 px |

This checks for changes in the replay output on one input sequence. The [desktop streaming measurements](https://github.com/AreChen/XStreamingDesktop/tree/2b7c806b39b034b38be30db711db2accda34290b) are separate host tests.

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

## Android pyramid performance

An Android host can supply a compute queue at construction for an optional, synchronous first-pass probe. It compares a 32 × 32 workgroup with our 16 × 16 RGBA8 mip builder on cleared internal history images. It uses up to 8 × 6 workgroups, one warm-up each and three timed samples per path. The tiled path must reduce the median GPU time by more than 15%. If usable timestamps are unavailable, the original path stays selected when supported. If the device only supports the smaller group, that is the only candidate. Other LSFG device requirements still apply.

Run Lab used 61 procedurally rendered 1280 × 720 inputs at 30 Hz, 60 separately rendered reference midpoints and 2× interpolation. GPU time sums timestamps from preparation through synthesis. It excludes host staging, decode, presentation and scheduling. At 75% we ran original, tiled, tiled, original and pooled 120 pairs per path per device. Outputs repeated byte-for-byte and automatic selection reproduced the faster output on each device. Other scales used one run per path.

| GPU | Flow | Original median | Tiled median | Faster |
| --- | ---: | ---: | ---: | --- |
| Adreno 650 | 75% | 109.87 ms | 74.92 ms | Tiled |
| Adreno 840 | 75% | 7.03 ms | 8.10 ms | Original |
| Adreno 840 | 85% | 7.91 ms | 9.15 ms | Original |
| Adreno 840 | 100% | 9.35 ms | 10.45 ms | Original |

Both devices reported a 1024-invocation limit, 32 KiB shared memory and 48 valid timestamp bits. At 75% the first pass fell from 43.26 to 7.95 ms on Adreno 650, but rose from 0.25 to 1.32 ms on Adreno 840. A separate short test on the tablet compared 1.1 plus extensions against the normal 1.2 path and produced identical outputs at 6.25 and 6.24 ms respectively at 70% flow. No Adreno 7xx device has been measured here.

At 75% on Adreno 650, the mean absolute RGB difference between paths was 0.0360 on the 0–255 scale. 99.95% of channel values changed by at most one, with a maximum of 22. Mean frame PSNR against ground truth was 28.1963 dB before and 28.1964 dB after. In the band 4–24 pixels outside the geometry mask, mean absolute RGB error was 9.1629 before and 9.1624 after. Rounding can change individual pixels and interpolation artifacts remain possible.

## Mixed precision and edge protection

The following results use the same 720p running sequence at 75% flow and 2×. On Adreno 840 with original preprocessing, median GPU time fell from 7.00 to 5.72 ms with mixed FP16. A second pass measured 7.00 and 5.71 ms. Mean frame PSNR against the 60 true midpoints changed from 28.1962 to 28.1963 dB. The mean absolute RGB difference between outputs was 0.114 on the 0–255 scale. Individual pixels can differ. The timing excludes decode, display and host transfers. Power was not measured.

On this tablet, enabling the experimental guard with mixed FP16 changed median time from 5.71 to 5.80 ms. Mean error 4–24 pixels outside the runner went from 9.1614 to 9.1592, while mean PSNR went from 28.1963 to 28.1935 dB. This scene shows no meaningful overall quality gain. The guard stays off by default.

### Standalone motion checks at 75% flow

These measurements use the 512 × 320 moving target, eight input pairs and the replay flags below. Each run passed frame count and ordering checks. Entries are median center errors in pixels. Android outputs for the explicit paths matched the corresponding earlier device replay byte for byte.

| GPU | Options | 2× | 3× | 4× |
| --- | --- | ---: | ---: | ---: |
| Adreno 650 | `--guard --pyramid=tiled` | 0.275 | 0.472 | 0.519 |
| Adreno 840 | `--mixed-fp16 --guard --pyramid=original` | 0.280 | 0.464 | 0.537 |
| RTX 3080 Ti | Defaults, auxiliary passes excluded | 0.261 | 0.458 | 0.581 |
| RTX 3080 Ti | `--mixed-fp16` | 0.265 | 0.452 | 0.564 |
| RTX 3080 Ti | `--mixed-fp16 --guard --pyramid=tiled` | 0.265 | 0.452 | 0.564 |

On Vulkan 1.1 the explicit mixed-precision request was rejected. In automatic mode without guard at 2×, the phone selected tiled and the tablet selected original. These checks test the standalone runtime. They do not measure screen refresh or sustained streaming throughput.

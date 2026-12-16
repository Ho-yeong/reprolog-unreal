# Performance

Measured game thread time of Reprolog, in milliseconds per frame. One millisecond is 1/16 of a frame at 60 fps.

| | Average | Slowest 1% of frames | Slowest frame |
|---|---|---|---|
| Reprolog app not running, 60 fps | 0.003 | 0.017 or more | 0.026 |
| Reprolog app running, 60 fps | 0.024 | 0.10–0.12 or more | 0.25 |
| Reprolog app not running, about 158 fps | 0.003 | 0.006 or more | 0.05 |
| Reprolog app running, about 157 fps | 0.011 | 0.07 or more | 0.20 |

Saving a bug bookmark takes about 28 ms once, for the screenshot at 1920 x 1080. At 60 fps that is one frame of about 44 ms.

How it was measured:

- UE 5.5.4, Development editor build run with `-game`, Third Person template, one player, 1920 x 1080
- AMD Ryzen AI 9 HX 370, NVIDIA GeForce RTX 5080 Laptop GPU
- Two recorded Input Actions with the stick moving all the time, two watched player values, all other settings at their defaults
- About 40 seconds per run at 60 fps and 75 seconds without a limit. The run at 60 fps with the app was done three times; the table has the highest values.
- The time of the background thread that writes the files is not included.

Not measured: packaged games, multiplayer, games with many watched values or the Gameplay Ability System.

## Measure your own game

Reprolog adds its own columns to the engine's CSV profiler, in every build except Shipping.

1. Run `csvprofile start` in the console, play, then run `csvprofile stop`.
2. Open the file in `Saved/Profiling/CSV` and look at the columns that start with `Reprolog/`.

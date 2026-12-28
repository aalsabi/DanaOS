# Measurement scope

Run `tools/bench -n 30` from the project root after a Release build. Each sample starts DanaShell, draws a 1920×1080 background and two Qt windows on the offscreen platform, writes a PNG in a temporary directory, and exits.

The recorded 30-process sample had a median of **214.50 ms** and a nearest-rank P95 of **266.33 ms**. The [raw data](results/bench.json) includes PNG compression and process overhead. These times cannot be substituted for interactive search latency, frame timing, login time or Delver startup.

The native lifetime test opens and closes 100 windows and checks the active pointer afterward. Real idle CPU, memory, frame pacing, handle growth and boot-to-ready latency are unmeasured. Recheck those on a live session using the same output geometry, hardware, driver and power settings. Collect compositor-only and full-shell baselines independently.

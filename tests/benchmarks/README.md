# Simulator benchmarks

Each world stresses one suspect of the 2026-11-27 performance review, and `benchmark_quit` steps it and quits.

```sh
cd tests/benchmarks
python3 generate_worlds.py                  # regenerates worlds/ (committed)
make -C controllers/benchmark_quit
python3 run_benchmarks.py --json out.json   # xvfb-run, --mode=fast, median of 5 runs
```

`run_benchmarks.py` uses `$WEBOTS_HOME/webots`, `BENCHMARK_STEPS` sets the number of steps (default 2000) and
`--worlds`, `--repeat` select what to run.

| World | Suspect |
|---|---|
| `chain_40` | `setMatrixNeedUpdate` on a 40-link chain (F6) |
| `box_pile_300` | contact lookup and the contact vector (F5, F9) |
| `sensors` | GPU readback, per-camera render setup, lidar buffers (F2, F3, F4) |
| `proto_heavy_500` | EXTERNPROTO lookup for 500 PROTO instances (F7) |

The `dump` controller argument (used by `box_pile_300`) prints every box position with 17 significant digits, to compare
two runs bit for bit.

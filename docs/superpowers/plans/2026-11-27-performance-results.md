# Performance results

Results of `2026-11-27-performance-verify-and-fix.md`. Branch `perf-verify-and-fix`, release build, 2000 steps per run, fast mode.

## Baseline

### Timings

Medians of 5 runs from `run_benchmarks.py`, made on an otherwise idle build. Other agents were compiling later on, so
only the relative figures below are reliable.

| World | median ms | min ms | Suspect |
|---|---|---|---|
| `chain_40` | 2813 | 2664 | `setMatrixNeedUpdate` (F6) |
| `box_pile_300` | 1270 | 1254 | contact lookup (F5, F9) |
| `sensors` | 13022 | 12918 | readback, camera setup, lidar buffers (F2, F3, F4) |
| `proto_heavy_500` | 1998 | 1962 | EXTERNPROTO lookup (F7) |

### How the profile was taken

`perf` cannot be used here: `kernel.perf_event_paranoid` is 4 and `sudo` needs a password, so `perf record` fails with
"Failure to open any events". The profile is a sampling profile taken with gdb instead (`gdb` runs `webots-bin`, an
external loop sends SIGINT every ~30 ms, a Python hook records the call stack of thread 1 and continues). Thread 1 is the
Qt main thread, which runs `WbSimulationWorld::step()`, ODE and the rendering calls.

- `bin/webots-bin` is linked with `-s`, but it still exports enough dynamic symbols that gdb resolves the `Wb*`, `wren::` and
  ODE names. Only a few frames show as `??`. The build was not changed.
- Self time is the function at the top of the stack. Inclusive ("incl") share is the share of samples that have the
  function anywhere in the stack, so it covers the function and everything it calls.
- Sample counts: `chain_40` 443, `box_pile_300` 929 (three runs), `sensors` 474, `proto_heavy_500` 406 (eight loads of one step).
  The standard error of a share `p` is about `sqrt(p(1-p)/n)`: 0.5% at `n` = 929 and `p` = 3%.
- Stopping the process every 30 ms perturbs absolute timings but not the shares of main-thread time.
- Only the main thread is sampled. Worker threads (llvmpipe rasterizers) are not.
- `sensors` runs on Mesa llvmpipe (software GL) under xvfb, so its GL shares are not representative of a GPU.

### Top 15 self-time symbols

`chain_40` (443 samples)

| # | Symbol | Self |
|---|---|---|
| 1 | `_dFactorLDLT` (ODE) | 22.8% |
| 2 | `_dSolveL1T` (ODE) | 19.6% |
| 3 | `_dSolveL1` (ODE) | 18.3% |
| 4 | `wren::Transform::setMatrixDirty() const` | 6.8% |
| 5 | `__strcmp_evex` | 3.8% |
| 6 | `wren::Renderable::setMatrixDirty() const` | 2.9% |
| 7 | `__si_class_type_info::__do_dyncast` | 2.9% |
| 8 | `__dynamic_cast` | 2.7% |
| 9 | `__vmi_class_type_info::__do_dyncast` | 2.5% |
| 10 | `dLCP::dLCP(...)` (ODE) | 2.5% |
| 11 | `WbGroup::setMatrixNeedUpdate()` | 2.3% |
| 12 | `_dDot` (ODE) | 2.0% |
| 13 | `WbNode::notifyFieldChanged()` | 1.6% |
| 14 | `??` in `libQt6Core` | 1.6% |
| 15 | `QObject::sender() const` | 1.1% |

`box_pile_300` (929 samples)

| # | Symbol | Self |
|---|---|---|
| 1 | `dxSimpleSpace::collide(...)` (ODE) | 59.3% |
| 2 | `dBoxBox` (ODE) | 10.9% |
| 3 | `dAreConnectedExcluding` (ODE) | 2.3% |
| 4 | `dJointGetType` (ODE) | 2.3% |
| 5 | `__syscall_cancel_arch` | 1.9% |
| 6 | `dxReallocateWorldProcessContext` (ODE) | 1.9% |
| 7 | `__strcmp_evex` | 1.8% |
| 8 | `WbSimulationCluster::odeNearCallback` | 1.8% |
| 9 | `WbSimulationCluster::findContactProperties` | 1.6% |
| 10 | `__si_class_type_info::__do_dyncast` | 1.6% |
| 11 | `QtPrivate::equalStrings(QStringView, QStringView)` | 1.3% |
| 12 | `__dynamic_cast` | 1.3% |
| 13 | `dxJointContact::type() const` | 1.1% |
| 14 | `__vmi_class_type_info::__do_dyncast` | 0.9% |
| 15 | `WbGeometry::setColliding()` | 0.9% |

`sensors` (474 samples)

| # | Symbol | Self |
|---|---|---|
| 1 | `__syscall_cancel_arch` (futex wait in `pthread_cond_wait`) | 50.2% |
| 2 | `??` in `libgallium` (Mesa llvmpipe) | 26.2% |
| 3 | `futex_wake` | 8.4% |
| 4 | `__memcpy_avx512_unaligned_erms` | 3.6% |
| 5 | `__lll_lock_wake` | 2.3% |
| 6 | `futex_wait` | 1.5% |
| 7 | `??` in `webots-bin` | 1.3% |
| 8 | `??` in `libQt6Gui` | 0.4% |
| 9 | `wren::glstate::setTextureInterpolation` | 0.4% |
| 10 | `wren::Transform::updateFromParent()` | 0.4% |
| 11 | `dxSimpleSpace::collide` (ODE) | 0.4% |
| 12 | `__pthread_mutex_cond_lock` | 0.4% |
| 13 | `wren::StaticMesh::render` | 0.2% |
| 14 | `wren::Scene::partitionByVisibility` | 0.2% |
| 15 | `wren::PostProcessingEffect::Pass::apply()` | 0.2% |

In `sensors` 54% of the main thread's time is in `pthread_cond_wait` below `libgallium`: the thread waits for llvmpipe's
rasterizer threads. `WbRobot::renderCameras()` is 94.3% inclusive, `WbWrenCamera::render()` 94.1%.

`proto_heavy_500` (406 samples, world load plus one step)

| # | Symbol | Self |
|---|---|---|
| 1 | `__syscall_cancel_arch` | 30.5% |
| 2 | `??` in `libqjpeg` | 11.6% |
| 3 | `??` in `libQt6Core` | 7.6% |
| 4 | `__lll_lock_wake` | 6.9% |
| 5 | `futex_wait` | 5.4% |
| 6 | `??` in `libgallium` | 4.9% |
| 7 | `futex_wake` | 4.4% |
| 8 | `_int_free_chunk` | 1.7% |
| 9 | `QObjectPrivate::connectImpl` | 1.5% |
| 10 | `__dynamic_cast` | 1.5% |
| 11 | `QObject::~QObject()` | 1.5% |
| 12 | `__GI___access` | 1.2% |
| 13 | `__memset_avx512_unaligned_erms` | 1.2% |
| 14 | `__memcpy_avx512_unaligned_erms` | 1.2% |
| 15 | `??` in `libLLVM` | 1.0% |

This profile covers startup too (Qt, GL context, textures). It shows no single dominant symbol, so it does not point at
the EXTERNPROTO lookup. It does not isolate it either: the `proto_heavy_500` benchmark before and after Task 5 is the
real test.

### Shares of interest

| Function | World | Inclusive share | Self share |
|---|---|---|---|
| `wren::FrameBuffer::initiateCopyToPbo` (GPU readback start; `glReadPixels` is inlined in `libgallium`, so no `glReadPixels` frame is visible) | `sensors` | 29.5% | n/a |
| `wren::FrameBuffer::copyContents` (map and memcpy of the readback) | `sensors` | 2.5% | n/a |
| `wren::Scene::prepareRender` | `sensors` | 0.4% | 0% |
| `WbGroup::setMatrixNeedUpdate` | `chain_40` | 14.0% | 2.3% |
| `WbSimulationCluster::findContactProperties` | `box_pile_300` | 3.0% (28 of 929) | 1.6% |
| `WbController::streamSizeManagement` | `sensors` | 0% (0 of 474) | 0% |

Other figures from the same profiles:

- `chain_40`: `WbSolid::applyPhysicsTransform()` is 29.3% inclusive, and 24.2% of that is
  `updateTranslationAndRotation()`; `wr_transform_set_position_and_orientation` is 10.2%. ODE (`dWorldStep`) is 67.0%.
- `box_pile_300`: `dxSimpleSpace::collide` is 91.8% inclusive, of which `odeNearCallback` is 32.4%. The broad phase of
  the simple space (all pairs) dominates the world, which is not one of the suspects.
- `sensors`: `initiateCopyToPbo` is mostly the main thread waiting for llvmpipe to finish the render before the copy, so
  on a real GPU it would be a different cost. `WbController::writeAnswer` is 2.7% inclusive, 2.5% of that is
  `dispatchAnswer` (camera data).

### 1 thread vs 4 threads

`WorldInfo.optimalThreadCount 4` on copies of the worlds. The preference `General/numberOfThreads` is already 32, which
is above 4, so it does not limit the world. The preference file was not changed. 5 runs each, interleaved, other
agents compiling meanwhile:

| World | 1 thread (ms) | 4 threads (ms) |
|---|---|---|
| `chain_40` | 2462, 2124, 3289, 2732, 2561 (median 2561, spread 55%) | 1924, 1920, 1893, 1937, 1993 (median 1924, spread 5%) |
| `box_pile_300` | 1279, 1281, 1232, 1218, 1279 (median 1279, spread 5%) | 1723, 1748, 1783, 1775, 1796 (median 1775, spread 4%) |

- `chain_40` is about 25% faster with 4 threads (the 1-thread runs are noisy, the 4-thread runs are not). It is the
  case with one big island, where the ODE solve (`dSolveLCP`, 65.7% inclusive) dominates.
- `box_pile_300` is about 39% slower with 4 threads: the cost is in collision detection (`dxSimpleSpace::collide`), which
  is not threaded, and the threads add overhead.
- Multithreading is not a fix. The default stays at 1.

### Determinism with 4 threads

`tests/physics/worlds/determinism.wbt` with `optimalThreadCount 4` added to its `WorldInfo`, run twice through
`test_suite.py` (the suite compares the ODE dif export of two consecutive runs of the world): it reports
`OK: determinism` both times, as it does at 1 thread. The "port in use" failure the suite also prints comes from other
Webots instances running on this machine, not from the test.

`test_suite.py` imports `cache/cache_environment.py`, which needs a git remote for `cyberbotics/webots` and network
access. This clone only has `origin` (the fork), so the import was stubbed out for this run (`runpy` wrapper); nothing
in the repository was changed.

### Reproducibility of `box_pile_300` (final positions, 17 significant digits)

| Threads | Runs | Result |
|---|---|---|
| 1 | 4 | byte-identical dumps |
| 4 | 4 | byte-identical dumps |
| 1 vs 4 | 1 each | all 300 boxes differ (e.g. `box_0` x = -2.0000002590907702 at 1 thread, different at 4) |

So each thread count is reproducible with itself, but 4 threads gives different results from 1 thread. A world saved
and replayed with a different thread count does not give the same trajectory. This is the reproducibility cost of
multithreading.

`benchmark_quit` needed a fix to print the dump at all: the output was lost when the simulation quit right after the
`printf`. It now calls `fflush(stdout)` and steps three more times before quitting so that the simulator reads it.

## Measurement gates

### Task 7: `findContactProperties` (F9) — gate passes

Gate: self plus children share of `findContactProperties` in the `box_pile_300` profile, threshold 2%.

Measured: 3.0% inclusive (28 of 929 samples; about 2.0% to 4.2% at 95% confidence), 1.6% self. This is above the
threshold, so Step 2 of Task 7 goes ahead. The margin is small: the lookup is worth roughly 3% of this world's time, so
the expected gain on `box_pile_300` is at most about 3%.

### Task 8: `streamSizeManagement` (F10) — gate does not pass

Gate: `QByteArray::prepend` / `memmove` under `streamSizeManagement` in the `sensors` profile with a local controller,
threshold 1%.

Measured: 0 of 474 samples have `streamSizeManagement` (or `prepend`, or a `memmove` below it) in the stack, so less than
0.2% observed and under 0.7% at 95% confidence. All of `WbController::writeAnswer` is 2.7%, and 2.5% of that is
`dispatchAnswer`. Under the threshold: "F10: measured under 1%, not changed". Stop Task 8.

## Results

Medians of 5 runs of 2000 steps each, `--mode=fast`, release build, software GL, before (Baseline) and after Tasks 2-7:

| World | Before | After | Change | Run-to-run spread (after) |
|---|---|---|---|---|
| `chain_40` | 2813 ms | 2709 ms | -3.7% | 10.5%, within noise |
| `box_pile_300` | 1270 ms | 1234 ms | -2.8% | 2.0% |
| `sensors` | 13022 ms | 13123 ms | +0.8% | 9.5%, no change |
| `proto_heavy_500` | 1998 ms | 1888 ms | -5.5% | 2.7% |

The speed-ups are small. `chain_40` spends 67% in ODE's solver and `box_pile_300` 59% in `dxSimpleSpace::collide`, and
neither is among the plan's suspects. The value of this branch is mostly the two undefined-behaviour fixes (F4, F5) and
the removal of avoidable work, not throughput. F1 (multithreading) stays off: 4 threads were 25% faster on `chain_40` and
39% slower on `box_pile_300`, and their results differ bit for bit from the 1-thread results. F2/F3 (GPU readback and
per-camera setup) were only measured, on software GL, so the numbers do not describe a real GPU.

Tasks 2-7 each have a test, all of which pass together with the full suite (365 worlds OK).
Task 8 (F10) was not done: measured under 1%.

## Known limits (from the final review)

- **F7 cache:** the EXTERNPROTO declarations are re-read when the modification time or the size of the file changes. A
  same-size edit within the timestamp granularity of the file system (1-2 s on FAT/exFAT and some network file systems)
  is not seen. `proto_extern_reload` pins the size change only.
- **`camera_tcp_extern`:** the image is uniform and four pixels are checked, so it detects a lost or short packet but not
  a block of a multiple of 4 bytes that is duplicated or reordered.
- **`lidar_resolution_change`:** a runtime `horizontalResolution` edit only takes effect after a reload, and the
  controller is local, so the TCP buffers of the lidar are not exercised. The test is a regression pin under ASan.
- **F8:** `scheduler_receive_meta`, `scheduler_receive_data` and `scheduler_receive_image` now share one TCP receive that
  retries when a signal interrupts it and exits with "Connection to Webots lost" on a closed connection. Before, a closed
  connection made the meta read spin.

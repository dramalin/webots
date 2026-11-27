# Simulator Performance: Verify and Fix Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Measure the suspected bottlenecks from the 2026-11-27 code review with reproducible benchmarks, fix the confirmed CPU-side ones and the three undefined-behaviour bugs found along the way, and record before/after numbers.

**Architecture:** Start with a benchmark harness: generated worlds that each stress one suspect, plus a runner that times a fixed number of steps in `--mode=fast`. It records a baseline. Each fix is a small, independent change, verified with the existing test suite and the benchmark that targets it. Fixes that need a profile to justify them (Tasks 7–8) have a measurement gate: if the profile does not show the cost, the task records the numbers and does not change the code. The GPU-side items (blocking single-PBO readback, per-camera `Scene::prepareRender`, 6-pass spherical cameras) are only measured here. Changing them is a renderer redesign and needs its own spec.

**Tech Stack:** C++ (Qt 6, ODE, WREN), C (libController), Python 3 (benchmark runner), Linux `perf`, `xvfb-run`.

**Spec:** No separate spec. The findings this plan works from are in the conversation of 2026-11-27 and are restated in the "Findings" table below.

## Findings (input to this plan)

| # | Suspect | Location | Task |
|---|---------|----------|------|
| F1 | ODE runs single-threaded unless the user raises both the preference and `WorldInfo.optimalThreadCount` | `src/webots/engine/WbSimulationWorld.cpp:336-340` | 1 (measure only) |
| F2 | GPU readback blocks: one PBO, read back straight away | `src/wren/FrameBuffer.cpp:154,177` | 1 (measure only) |
| F3 | `Scene::prepareRender` runs once per sensor render | `src/wren/Scene.cpp:349-359` | 1 (measure only) |
| F4 | Lidar: `new[]`/`delete` mismatch, and a heap allocation on every step | `src/webots/nodes/WbLidar.cpp:112-113,200,317,323,341-342` | 2 |
| F5 | `QVector::reserve()` then a write through `data()`, which is undefined behaviour | `src/webots/engine/WbSimulationCluster.cpp:678-686` | 3 |
| F6 | `setMatrixNeedUpdate` walks the whole subtree for each moving Solid, about N²/2 visits for an N-link chain | `src/webots/nodes/WbPose.cpp:164`, `WbGroup.cpp:234`, `WbSolid.cpp:2115` | 4 |
| F7 | EXTERNPROTO lookup re-reads the parent file and compiles a regex for every PROTO instance | `src/webots/vrml/WbProtoManager.cpp:119,236-257` | 5 |
| F8 | The TCP and pipe receive loops cap each `recv` at 4 KB | `src/controller/c/scheduler.c:331-357` | 6 |
| F9 | `findContactProperties` does a linear scan with QString compares for every colliding pair | `src/webots/engine/WbSimulationCluster.cpp:202-217` | 7 (gated) |
| F10 | `streamSizeManagement` prepends to the answer buffer, moving it every step | `src/webots/control/WbController.cpp:1141-1149` | 8 (gated) |

## Global Constraints

- Coding style: the Webots wiki "Coding-Style". C/C++ must pass `clang-format` with `dependencies/.clang-format-9`, run as `cp dependencies/.clang-format-9 .clang-format`. CI uses clang-format 14.
- No user-visible behaviour change. Simulation results must stay bit-identical: `tests/physics/worlds/determinism.wbt` must pass after every task.
- Do not change any default. In particular, leave the `General/numberOfThreads` default and the `WorldInfo.optimalThreadCount` default alone.
- New files need the Apache-2.0 license header used by the neighbouring files, because `tests/sources/test_license.py` checks for it.
- Commits: imperative mood, no `Co-Authored-By` trailer. Work on branch `perf-verify-and-fix` in a worktree off `main-dev`.
- Full check: `make -j$(nproc)`, then `cd tests && xvfb-run -a ./test_suite.py` with `LIBGL_ALWAYS_SOFTWARE=true`, then `python -m unittest discover -s tests/sources`.

## Review Focus

1. **A Pose that moves while a descendant was read in between.** This is F6. After the early exit, a child's `matrix()` must still match the moved parent when someone reads the child between two parent moves in the same step. This is pinned by the invariant check in Task 4, Step 1.
2. **Bounding-object Poses under a Solid whose own flag is already dirty.** `WbSolid::setMatrixNeedUpdate` also dirties `boundingObject()`, so the early exit must not skip that. Pinned by Task 4, Step 1 (the bounding-object assertion).
3. **A world file edited and reloaded during one session.** The F7 cache must not serve the EXTERNPROTO URLs from before the edit. Pinned by Task 5, Step 1 (`proto_extern_reload`).
4. **A lidar whose resolution changes at runtime, through supervisor field edits.** The F4 buffers must resize, not overflow. Pinned by Task 2, Step 1.
5. **A remote (TCP) controller receiving a camera image larger than 4 KB in one step.** F8 must still reassemble it correctly when `recv` returns partial reads. Pinned by Task 6, Step 1.

---

### Task 1: Benchmark harness and baseline

**Files:**
- Create: `tests/benchmarks/generate_worlds.py`
- Create: `tests/benchmarks/run_benchmarks.py`
- Create: `tests/benchmarks/controllers/benchmark_quit/benchmark_quit.c` and its `Makefile`, which uses `resources/Makefile.include` like the other test controllers
- Create: `tests/benchmarks/README.md`
- Create (generated, committed): `tests/benchmarks/worlds/{chain_40.wbt,box_pile_300.wbt,sensors.wbt,proto_heavy_500.wbt}`
- Create: `docs/superpowers/plans/2026-11-27-performance-results.md`

**Interfaces:**
- Produces: `run_benchmarks.py [--worlds NAME...] [--steps N] [--repeat R] [--json OUT]`. It prints one line per world: `<world> median_ms=<float> min_ms=<float>`. With `--json` it also writes `{world: {median_ms, min_ms, runs:[...]}}`. Every later task cites these numbers.
- Produces: `benchmark_quit`, a Supervisor controller that runs `BENCHMARK_STEPS` basic time steps (from the environment, default 2000) and then calls `wb_supervisor_simulation_quit(0)`.

- [ ] **Step 1: Write `generate_worlds.py`**
  It writes the four worlds. Each has `WorldInfo { basicTimeStep 8 }` and a `Robot { supervisor TRUE controller "benchmark_quit" }`.
  - `chain_40`: one Robot holding a 40-link serial `HingeJoint` chain. Each link is a `Solid` with a `Box` boundingObject and `Physics`, and a motor drives every joint with a sine so all links move every step. This targets F6.
  - `box_pile_300`: 300 `Solid` boxes with physics, dropped into a floor box. It uses 3 contact materials and 3 `ContactProperties` entries in `WorldInfo`. This targets F9 and the contact path in F5.
  - `sensors`: four 640×480 `Camera`s, one `Camera` with `projection "spherical"` and a 270° FOV, one rotating `Lidar` with 4 layers and 1024 horizontal resolution, and a 150-box scene. The controller enables every sensor at `basicTimeStep`. This targets F2, F3 and F4.
  - `proto_heavy_500`: 500 instances of `webots://projects/objects/factory/containers/protos/WoodenBox.proto`, declared with one `EXTERNPROTO`. It sets `BENCHMARK_STEPS=1` so that load time dominates. This targets F7.

- [ ] **Step 2: Write `run_benchmarks.py`**
  - For each world, run `xvfb-run -a ../../webots --mode=fast --batch --stdout --stderr --minimize --no-rendering <world>` R times (default 5) under `LIBGL_ALWAYS_SOFTWARE=true`, and record the wall time.
  - Fail with exit 1 if Webots exits with a non-zero code.
  - Run Python with `-I` style isolation: no imports from `tests/`.

- [ ] **Step 3: Build and run the baseline**
  Run: `make -j$(nproc) && cd tests/benchmarks && python3 generate_worlds.py && make -C controllers/benchmark_quit && python3 run_benchmarks.py --json baseline.json`
  Expected: four lines with `median_ms`, and the run-to-run spread (max/min) under 10%. If the spread is larger, raise `--steps` until it is under 10%.

- [ ] **Step 4: Profile F1–F3 (measure only)**
  - Run `perf record -g` on `chain_40` and `sensors`. Use `make debug` symbols or `-fno-omit-frame-pointer`.
  - Rerun `chain_40` and `box_pile_300` with `WorldInfo.optimalThreadCount 4` and the preference set to 4.
  - Record the following in `2026-11-27-performance-results.md` under "Baseline":
    - the top 15 self-time symbols per world;
    - the share spent in `glGetBufferSubData`/`glReadPixels`, `Scene::prepareRender`, `WbGroup::setMatrixNeedUpdate` and `findContactProperties`;
    - the 1-thread vs 4-thread timings;
    - whether `determinism.wbt` still passes with 4 threads;
    - reproducibility with 4 threads: run `box_pile_300` twice and have `benchmark_quit` print every box's final position to 17 significant digits. Do the two runs match bit for bit? Then do the same comparison at 1 thread.
  - Multithreading is reported as an option with its reproducibility cost. It is not a fix. The default stays at 1 (see Global Constraints).

- [ ] **Step 5: Commit**
  `git add tests/benchmarks docs/superpowers/plans/2026-11-27-performance-results.md && git commit -m "Add simulator performance benchmarks and baseline profile"`

---

### Task 2: Lidar buffers use matching allocation and are reused across steps (F4)

**Files:**
- Modify: `src/webots/nodes/WbLidar.hpp` (members `mTemporaryImage`, `mTcpImage`, `mTcpCloudPoints`)
- Modify: `src/webots/nodes/WbLidar.cpp:50,83-84,108-116,200,317-323,337-355,413`
- Test: `tests/api/worlds/lidar_*.wbt` (existing); new `tests/api/worlds/lidar_resolution_change.wbt` with controller `tests/api/controllers/lidar_resolution_change/lidar_resolution_change.c`

**Interfaces:**
- Produces: `std::vector<float> mTemporaryImage, mTcpImage;` and `std::vector<WbLidarPoint> mTcpCloudPoints;`. Call sites use `.data()`, and an empty vector replaces the `NULL` state.

- [ ] **Step 1: Write the failing test `lidar_resolution_change`**
  - A supervisor sets the Lidar's `horizontalResolution` from 512 to 1024, then 256, while the lidar and its point cloud are enabled. A second robot reads it.
  - After each change, assert that `wb_lidar_get_horizontal_resolution` equals the new value. Also assert that every value in `wb_lidar_get_range_image` is finite and in `[minRange, maxRange]` or `INFINITY`, for 5 steps.
  - End with `ts_send_success()`.
- [ ] **Step 2: Run it against the current build under AddressSanitizer**
  Run: `make -j$(nproc) debug CFLAGS+=-fsanitize=address` (or the project's ASan flag if one exists), then `cd tests && ./test_suite.py api/worlds/lidar_resolution_change.wbt api/worlds/lidar_rotating.wbt`
  Expected: an ASan `alloc-dealloc-mismatch` report, or a FAIL. Record which one.
- [ ] **Step 3: Replace the three raw arrays with `std::vector`**
  - Size `mTemporaryImage` with `resize(actualHorizontalResolution() * height())` where line 200 allocates it.
  - In `copyAllLayersToMemoryMappedFile`, `resize` `mTcpImage` only when `mIsRemoteExternController`. `resize` is a no-op when the size is unchanged, so the per-step allocation goes away.
  - Size `mTcpCloudPoints` in `C_LIDAR_ENABLE_POINT_CLOUD`, and `clear()` plus `shrink_to_fit()` it on disable.
  - Delete the manual `delete` lines in the destructor.
- [ ] **Step 4: Run the lidar tests and the benchmark**
  Run: `cd tests && ./test_suite.py api/worlds/lidar_*.wbt` under ASan, then a release build and `python3 tests/benchmarks/run_benchmarks.py --worlds sensors`
  Expected: all PASS, no ASan report, and `sensors` no slower than baseline (within noise).
- [ ] **Step 5: Commit** `git commit -m "Fix lidar buffer new[]/delete mismatch and reuse buffers across steps"`

---

### Task 3: Size the contact vector before ODE writes into it (F5)

**Files:**
- Modify: `src/webots/engine/WbSimulationCluster.cpp:678-690`
- Test: `tests/physics/worlds/contact_points.wbt`, `determinism.wbt`, `collision_multiple_trimesh.wbt` (existing)

- [ ] **Step 1: Run the existing contact tests under ASan with `_GLIBCXX_ASSERTIONS`/Qt asserts.** Record whether `QVector::data()` past `size()` trips an assertion. Writing past `size()` is undefined behaviour either way, so this fix is not gated on the result.
- [ ] **Step 2: Replace `reserve(maxContactPoints)` with `resize(maxContactPoints)`.** The `thread_local` vector only grows, so `resize` reallocates only when `maxContactPoints` grows.
- [ ] **Step 3: Run** `cd tests && ./test_suite.py physics/worlds/contact_points.wbt physics/worlds/determinism.wbt physics/worlds/collision_multiple_trimesh.wbt` and the `box_pile_300` benchmark.
  Expected: PASS, and timing within noise of baseline.
- [ ] **Step 4: Commit** `git commit -m "Resize the contact vector before letting ODE write into it"`

---

### Task 4: Stop re-dirtying an already dirty Pose subtree (F6)

**Files:**
- Modify: `src/webots/nodes/WbAbstractPose.hpp` (add `bool isMatrixDirty() const { return mMatrixNeedUpdate && mVrmlMatrixNeedUpdate; }`)
- Modify: `src/webots/nodes/WbPose.cpp:164-167`, `src/webots/nodes/WbSolid.cpp:2115-2122`
- Test: new `tests/physics/worlds/pose_matrix_invalidation.wbt` with controller `tests/physics/controllers/pose_matrix_invalidation/pose_matrix_invalidation.c`

**Interfaces:**
- Produces: `bool WbAbstractPose::isMatrixDirty() const`.

**Invariant the early exit relies on (verify it in Step 2 before coding):** *a Pose whose two flags are both dirty has only dirty Pose descendants.*
- It holds today if every path that clears a flag also clears it on all ancestors first. `updateMatrix()` calls `upperPose()->position()`, which recomputes the parent first. `vrmlMatrix()` must do the same.
- It also requires that nothing other than `setMatrixNeedUpdate()` and the constructor sets the flags. The only direct setters are `WbPose.cpp:165`, `WbSkin.hpp:59` and `WbAbstractPose.cpp:40-41`.
- If any path breaks the invariant, do not use the early exit. Use a per-step generation counter instead: skip a node already visited with the current `WbSimulationState` step number.

- [ ] **Step 1: Write the failing-if-wrong test `pose_matrix_invalidation`**
  - A supervisor moves the top Solid of a 10-deep Pose/Solid chain that has a `boundingObject` `Pose` on each Solid.
  - It moves it twice in the same step with `wb_supervisor_field_set_sf_vec3f` on `translation`, and reads `wb_supervisor_node_get_position` of the deepest node in between.
  - After each move, assert that the deepest node's position equals parent translation + the accumulated offsets, within 1e-9. Also do this through a `HingeJoint` endpoint (`WbBasicJoint::setMatrixNeedUpdate`) and through a `Slot`.
- [ ] **Step 2: Verify the invariant.** Read `WbAbstractPose::vrmlMatrix()` (`WbAbstractPose.cpp:244+`) and `WbTransform.cpp:133`, and `grep` for other writers of `mMatrixNeedUpdate`/`mVrmlMatrixNeedUpdate`. Write the conclusion, with file:line references, in the commit message body.
- [ ] **Step 3: Run the test on the current code.** Expected: PASS. This is the reference behaviour that must not change.
- [ ] **Step 4: Add the early exit**
  - In `WbPose::setMatrixNeedUpdate`: `if (isMatrixDirty()) return;` before setting the flag.
  - In `WbSolid::setMatrixNeedUpdate`: return early when `isMatrixDirty()`. This is correct because the bounding object's Poses are dirtied in the same call as the Solid's own flag, so they are dirty too.
  - Leave the other overrides (`WbLidar`, `WbTrack`, `WbPropeller`, `WbBasicJoint`, `WbSlot`) unchanged. They reach the guarded Pose/Solid calls.
- [ ] **Step 5: Run** `cd tests && ./test_suite.py physics/worlds/pose_matrix_invalidation.wbt physics/worlds/determinism.wbt && ./test_suite.py -g physics && ./test_suite.py -g api`, then the `chain_40` benchmark.
  Expected: all PASS. `chain_40` should be faster, and `WbGroup::setMatrixNeedUpdate` self-time in `perf` should fall. Record both numbers.
- [ ] **Step 6: Commit** `git commit -m "Skip re-invalidating an already dirty pose subtree"`

---

### Task 5: Parse each parent file's EXTERNPROTO declarations once (F7)

**Files:**
- Modify: `src/webots/vrml/WbProtoManager.hpp:186` and its private members
- Modify: `src/webots/vrml/WbProtoManager.cpp:236-257`
- Test: new `tests/parser/worlds/proto_extern_reload.wbt` with its controller; existing `tests/parser`, `tests/protos` groups

**Interfaces:**
- Produces, as private members:
  - `struct ExternProtoFileCache { QDateTime lastModified; qint64 size; QHash<QString, QString> urlByModelName; };`
  - `QHash<QString, ExternProtoFileCache> mExternProtoFileCache;` keyed by the resolved local path (for web URLs, the `WbNetwork` cache path).
- `findExternProtoDeclarationInFile(const QString &url, const QString &modelName)` keeps its signature.

- [ ] **Step 1: Write the test `proto_extern_reload`**
  - The supervisor controller loads a world that declares `EXTERNPROTO ".../A/MyBox.proto"` and asserts that the node's `size` field has A's value.
  - It then rewrites the world file to point at `.../B/MyBox.proto`, which has a different default size, calls `wb_supervisor_world_reload()`, and asserts the new value.
  - The test keeps its state across the reload in a file under the controller directory, following the pattern of other reload tests. `grep -l world_reload tests/*/controllers -r` shows them.
- [ ] **Step 2: Run** `cd tests && ./test_suite.py parser/worlds/proto_extern_reload.wbt`. Expected: PASS on current code, which is the reference.
- [ ] **Step 3: Implement the cache**
  - On lookup, `QFileInfo` the path. If there is no entry, or `lastModified` or `size` differ, re-read the file once.
  - Parse every line with one `static const QRegularExpression` matching `^\s*(?:IMPORTABLE\s+)?EXTERNPROTO\s+"([^"]*\.proto)"` (MultilineOption).
  - Key each captured URL by its file base name: the text after the last `/` or `\`, minus `.proto`. Keep only the first occurrence of a name, which is what the old `it.next()`-first behaviour did.
  - Return `urlByModelName.value(modelName)`.
  - On an unreadable file, keep the existing `WbLog::error` and return an empty string. Do not cache that result.
- [ ] **Step 4: Run** `cd tests && ./test_suite.py -g parser && ./test_suite.py -g protos && ./test_suite.py parser/worlds/proto_extern_reload.wbt`, then the `proto_heavy_500` benchmark.
  Expected: all PASS, and `proto_heavy_500` load time falls. Record the numbers.
- [ ] **Step 5: Commit** `git commit -m "Cache EXTERNPROTO declarations per parent file"`

---

### Task 6: Receive controller data in one call where possible (F8)

**Files:**
- Modify: `src/controller/c/scheduler.c:331-357`
- Test: existing remote-controller tests (`grep -rl "extern" tests/*/worlds` with an `<extern>` controller run over TCP). If none run over TCP, add `tests/api/worlds/camera_tcp_extern.wbt`, which `test_suite.py` runs with `WEBOTS_CONTROLLER_URL=tcp://localhost:1234/...`.

- [ ] **Step 1: Write or identify the TCP image test.** A 640×480 camera on an `<extern>` robot is reached over TCP. Assert that a known pixel of a fixed colored box matches across 20 steps.
- [ ] **Step 2: Run it on current code.** Expected: PASS (reference).
- [ ] **Step 3: Remove the 4096 cap** in `scheduler_receive_data` and `scheduler_receive_image`. Ask for `size - curr_size` in each call.
  - Keep the loop, because `recv`/pipe reads may return short.
  - Add a `<= 0` return check that reports `"Connection to Webots lost"` through the existing error path and exits. Without it the loop now spins forever on a closed socket.
- [ ] **Step 4: Run** the TCP test and `cd tests && ./test_suite.py -g api`. Expected: PASS.
- [ ] **Step 5: Commit** `git commit -m "Read controller packets without a 4 KB per-call cap"`

---

### Task 7: Contact-properties lookup (F9), gated on measurement

**Files:**
- Modify, if the gate passes: `src/webots/engine/WbSimulationCluster.cpp:202-217` and its `.hpp`

- [ ] **Step 1: Gate.** In the Task 1 profile of `box_pile_300`, check the self plus children share of `findContactProperties`. If it is under 2%, write "F9: measured X%, not changed" in the results doc, commit the doc, and stop this task.
- [ ] **Step 2: If 2% or more:** before each step's collision pass, build a `QHash<QPair<QString,QString>, const WbContactProperties*>` that holds both orderings, keeping the first match as the current loop does. Rebuild it only when `WorldInfo`'s contactProperties change: connect to its existing field-changed signal. `findContactProperties` becomes a hash lookup.
- [ ] **Step 3: Run** `cd tests && ./test_suite.py -g physics` and the `box_pile_300` benchmark. Expected: PASS, faster.
- [ ] **Step 4: Commit** `git commit -m "Look up contact properties by material pair"`

---

### Task 8: Answer-stream size prefix (F10), gated on measurement

**Files:**
- Modify, if the gate passes: `src/webots/control/WbController.cpp:1130-1150` and `WbDataStream`

- [ ] **Step 1: Gate.** Profile `sensors` with a local controller. If `QByteArray::prepend` / `memmove` under `streamSizeManagement` is under 1%, record that and stop.
- [ ] **Step 2: If 1% or more:** write a 4-byte placeholder at the start of the stream when it is created for the local path, and fill it in place in `streamSizeManagement` instead of calling `prepend`. The wire format must stay byte-identical.
- [ ] **Step 3: Run** `cd tests && ./test_suite.py -g api && ./test_suite.py -g other_api` and the `sensors` benchmark. Expected: PASS.
- [ ] **Step 4: Commit** `git commit -m "Write the answer size in place instead of prepending it"`

---

### Task 9: Results, full check, merge

**Files:**
- Modify: `docs/superpowers/plans/2026-11-27-performance-results.md`

- [ ] **Step 1: Rerun all benchmarks.** `python3 tests/benchmarks/run_benchmarks.py --json after.json`. Add a before/after table per world to the results doc.
- [ ] **Step 2: Write "Next: renderer"** in the results doc. It gives the measured share for F2, F3 and the spherical camera passes, and recommends whether a follow-up spec is worth it: a double-buffered PBO with fences, and one `prepareRender` per step shared by all sensor viewports.
- [ ] **Step 3: Full check.** Run `cp dependencies/.clang-format-9 .clang-format && python -m unittest discover -s tests/sources -v` and `cd tests && LIBGL_ALWAYS_SOFTWARE=true xvfb-run -a ./test_suite.py`. Expected: all pass.
- [ ] **Step 4: Commit** `git commit -m "Record performance results after the fixes"`, then merge with `git merge --no-ff` into `main-dev`, rerun the full check if the tree differs, and remove the worktree and branch.

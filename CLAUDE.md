# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Webots is an open-source robot simulator (C/C++/Qt simulator, ODE physics, WREN renderer) plus controller libraries for C, C++, Python, Java and MATLAB. Setup of the development environment is documented in the GitHub wiki (https://github.com/cyberbotics/webots/wiki); coding style: https://github.com/cyberbotics/webots/wiki/Coding-Style. Upstream PRs target `master`. In this fork, work lands on `main-dev`, and `master` tracks upstream.

## Build

`WEBOTS_HOME` defaults to the repo root (set by the top-level `Makefile`).

```sh
make -j$(nproc)            # release build (default): dependencies, simulator, controller libs, projects, docs
make -j$(nproc) debug      # gdb symbols
make -j$(nproc) distrib    # release + packaging, warnings treated as errors
make clean | make cleanse  # cleanse also removes downloaded dependencies
./webots path/to/world.wbt # run the built simulator
```

Subtrees have their own Makefiles (e.g. `make -C src/webots`, `make -C src/controller`, `make -C projects`); a controller in a project is built with `make` in its folder, using `resources/Makefile.include`.

### Per-platform builds

Each platform builds only on itself. There is no supported cross-compile: the Windows Makefiles hardcode MSYS2 `/ucrt64` paths and detect the OS from `uname`.

- **Linux** (this WSL, Ubuntu 26.04):
  - Install the dependencies with `sudo ./scripts/install/linux_compilation_dependencies.sh`. `dependencies/Makefile.linux` downloads Qt and the other prebuilt libraries during `make`.
  - `make distrib` builds a `.tar.bz2` and a snap. It builds a `.deb` only on Ubuntu 22.04.
  - Under WSLg, OpenGL goes through Mesa to D3D12, so rendering timings there are not representative.
- **Windows**:
  - Use the MSYS2 **UCRT64** shell. Install the dependencies with `./scripts/install/msys64_installer.sh --all`.
  - `make distrib` also needs Inno Setup 6 (`./scripts/install/inno_setup_installer.sh`, then `INNO_SETUP_HOME`). It produces `distribution/webots-<version>_setup.exe`.
- **macOS**:
  - Needs the Xcode command-line tools and Homebrew `swig`. `dependencies/Makefile.mac` downloads Qt.
  - `make distrib` also needs `npm i -g appdmg`. It produces an ad-hoc signed `.dmg` that is not notarized.

### Windows builds in CI (fork `dramalin/webots`)

Development happens on `main-dev`, which is the fork's default branch. `.github/workflows/windows_dev_build.yml` is a manual-only workflow. It never creates a release.

```sh
gh workflow run windows_dev_build.yml -R dramalin/webots --ref main-dev   # -f target=webots_target: compile check only, no artifact
gh run watch -R dramalin/webots
gh run download -R dramalin/webots -n webots-windows-setup                # the installer .exe (kept 7 days)
```

Upstream's `test_suite_windows.yml` builds and attaches an installer only on PRs labelled `test distribution` or `test suite`. Pushing `R20*`/`nightly_*` tags makes it create a GitHub release, so do not push such tags to the fork.

A full Windows `distrib` takes about 25 minutes on a standard runner. That is free because the fork is public.

## Tests

Simulation tests (need a built Webots; on headless Linux CI uses `xvfb-run` and `LIBGL_ALWAYS_SOFTWARE=true`):

```sh
cd tests
./test_suite.py                         # everything
./test_suite.py --nomake                # skip recompiling test controllers
./test_suite.py -g api                  # one group: api, cache, other_api, physics, protos, parser, rendering
./test_suite.py api/worlds/gps.wbt      # single world(s)
../webots api/worlds/gps.wbt            # run one test world interactively
```

Each test is a world (`tests/<group>/worlds/*.wbt`) whose robot controller (`tests/<group>/controllers/<name>/`) asserts with `tests/lib/ts_assertion.h` / `ts_utils.h` (`ts_setup(argv[0])`, `ts_assert_*`, `ts_send_success()`); the `test_suite_supervisor` in `tests/default` drives the worlds and collects results in `tests/output.txt`.

Source checks (lint/style, run in CI by `tests_sources.yml`):

```sh
cp dependencies/.clang-format-9 .clang-format     # CI uses clang-format 14 with this config
pip install -r tests/sources/requirements.txt
python -m unittest discover -s tests/sources -v   # all: clang-format, cppcheck, pep8, license headers, line endings, PROTO, project structure…
python -m unittest tests/sources/test_pep8.py -v  # just one check (run from repo root, WEBOTS_HOME set)
```

## Architecture

See `docs/ARCHITECTURE.md` for diagrams of the world loading, simulation step and controller protocol. Summary:

- **Simulator** — `src/webots/`, Qt C++ classes prefixed `Wb`:
  - `nodes/`: one class per VRML/Webots node (`WbGps`, `WbCamera`, …); `nodes/utils/` holds shared helpers (`WbConcreteNodeFactory`, `WbNodeUtilities`, etc.).
  - `vrml/`, `editor/`, `scene_tree/`, `gui/`: parsing, editing and UI.
  - `engine/`: simulation loop, controllers, supervisor.
  - `ode/`: physics integration over the bundled `src/ode`.
  - `wren/`: rendering glue to `src/wren`.
- **Node definitions** — `resources/nodes/*.wrl` declare each built-in node's fields. These definitions must stay in sync with the `Wb*` node class and with its reference doc in `docs/reference/<node>.md`.
- **Controller ↔ simulator protocol**:
  - Controllers are separate processes linked against libController (`src/controller/c`).
  - Each step they exchange binary request/answer packets with the simulator. The message codes are defined in `src/controller/c/messages.h`.
  - On the simulator side, a device node implements `writeConfigure()` (initial state), `handleMessage(QDataStream&)` (controller → simulator) and `writeAnswer(WbDataStream&)` (simulator → controller).
  - On the controller side, the matching device file in `src/controller/c/<device>.c` does the reverse.
  - A new API function or device field therefore usually touches all of these: the node class, its `.wrl`, `messages.h`, the C device file and the public header `include/controller/c/webots/*.h`. It also needs the bindings and the docs (see the wiki's "Adding a new API function / node").
- **Language bindings** — all wrap the C library:
  - C++: `src/controller/cpp` with headers in `include/controller/cpp`.
  - Python: pure ctypes in `lib/controller/python/controller`.
  - Java: SWIG, `src/controller/java/controller.i`.
  - MATLAB: generated by `src/controller/matlab/mgenerate.py`.
- **Assets** — `projects/` holds the PROTO models (robots, devices, objects, vehicles), sample worlds and controllers. `resources/` holds the Makefile includes, icons, translations, web streaming client and templates.
- **Docs** — `docs/guide` and `docs/reference` (Markdown served at cyberbotics.com/doc); CI checks them with `tests_doc.yml`.

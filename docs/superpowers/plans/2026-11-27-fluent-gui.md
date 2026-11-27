# Fluent GUI Restyle Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** add the Fluent Dark and Fluent Light themes to the Webots desktop GUI, and with them the Fluent layout across the main window, all dialogs and wizards, file dialogs and the HTML robot windows. On Windows, also add a custom title bar and Mica.

**Architecture:**
- **Theme detection:** a Fluent theme is detected once, at startup, from the `qproperty-layoutStyle: "fluent"` value its `.qss` sets on `WbMainWindow`. The result is cached in a new static helper, `WbFluentStyle`, which every Fluent-only C++ branch queries.
- **Look:** colours, shapes and icons come from two new `.qss` files and four generated PNG icon folders.
- **Structure:** layout changes are small C++ branches in the existing classes.
- **Robot windows:** they learn the theme from a URL parameter and share one CSS file.

**Tech stack:**
- Qt 6.5.3 Widgets (C++17), QSS
- Win32 DWM (Windows only)
- HTML/CSS/JS for robot windows
- Node.js and `@resvg/resvg-js` + `@fluentui/svg-icons` (MIT) to render icons
- Python `unittest` for source checks

**Spec:** `docs/superpowers/specs/2026-11-27-fluent-gui-design.md`. Mockups: `docs/superpowers/specs/2026-11-27-fluent-gui-mockup.html` (main window, option C) and `docs/superpowers/specs/2026-11-27-fluent-gui-subpages-mockup.html`.

## Global Constraints

- **Old themes:** Classic, Dusk and Night must look and behave exactly as before. Every C++ change is inside an `if (WbFluentStyle::isEnabled())` branch, or is a no-op for the old themes.
- **No feature or action changes:** the toolbar keeps exactly today's actions. The only addition is the maximize button that moves from the hidden simulation-view title bar.
- **Dark palette:**

  | Role | Value |
  |---|---|
  | window | `#202020` |
  | layer | `#272727` |
  | control | `#2C2C2C` |
  | stroke | `rgba(255,255,255,.07)` |
  | text | `#FFFFFF` |
  | secondary text | `rgba(255,255,255,.72)` |
  | accent | `#60CDFF` |
  | text on accent | `#003A57` |
  | dialog footer | `#1C1C1C` |

- **Light palette:**

  | Role | Value |
  |---|---|
  | window | `#F3F3F3` |
  | layer | `#F9F9F9` |
  | control | `#FFFFFF` |
  | stroke | `rgba(0,0,0,.06)` |
  | text | `#1B1B1B` |
  | accent | `#005FB8` |
  | text on accent | `#FFFFFF` |
  | dialog footer | `#F3F3F3` |

- **Shapes and sizes:**
  - radius 4 px on controls, 8 px on cards
  - card gap 8 px
  - dialog padding 24 px; footer padding 20 px vertical × 24 px horizontal
  - buttons 32 px high, at least 96 px wide
  - dialog title 20 px / 600; message box title 18 px
- **Theme files:** `resources/webots_fluent_dark.qss` (`/* theme-name: Fluent Dark */`) and `resources/webots_fluent_light.qss` (`/* theme-name: Fluent Light */`).
- **Icon folders:**
  - Fluent Dark: `resources/icons/fluent_on_dark` (enabled) and `resources/icons/fluent_on_dark_disabled`
  - Fluent Light: `resources/icons/fluent_on_light` and `resources/icons/fluent_on_light_disabled`
  - Disabled glyphs are drawn at 40% opacity.
- **Defaults:** `General/theme` defaults to `webots_fluent_dark.qss` on all platforms.
- **Toolbar text labels:**
  - "Open", "Save", "Reload", "Add node"
  - "Run" on the Real-time button while paused; "Pause" on the Pause button while running in real-time or fast mode
  - Every other toolbar button is icon-only with a tooltip.
- **Windows-only code:** inside `#ifdef _WIN32`. Everything else must compile on Linux and macOS.
- **New source files:** add them to `src/webots/Makefile`. Classes with `Q_OBJECT` go in `QT_SOURCES`, the rest in `OTHER_SOURCES`. Every new file carries the Apache licence header that `tests/sources/test_license.py` checks.
- **Build:** always build through ccache, in debug mode, during development. Run `export WEBOTS_HOME=$PWD CCACHE_BASEDIR=/home/drama/prog CCACHE_MAXSIZE=20G`, then:
  - full build: `make -j10 debug CC="ccache gcc" CXX="ccache g++"`
  - after C++ edits: `make -j10 -C src/webots debug CC="ccache gcc" CXX="ccache g++"`

  A new worktree needs `git submodule update --init` (for `src/glm` and `src/stb`) before its first build.

  `CCACHE_BASEDIR` lets every worktree under `/home/drama/prog` share the cache. Debug keeps `assert` active. A `release` build happens only in Task 9.
- **QSS box model (from the Wave 1 review):** QSS `padding` doesn't move children inside a plain `QWidget`'s layout. Set layout contents margins in C++ (for example `#fluentDialogFooter` 24/20/24/20, `#fluentSegment` 2). Any `QWidget` subclass that should show a QSS background, border or radius needs `setAttribute(Qt::WA_StyledBackground)`; a class used as a QSS type selector needs `Q_OBJECT`.
- **Commits:** imperative mood, no `Co-Authored-By` or any Claude attribution line.
- **Format:** C++ is formatted with `dependencies/.clang-format-9` (copied to `.clang-format` as CI does) and must pass `tests/sources/test_clang_format.py`.

## Review Focus

1. **Theme switching between old and Fluent themes and back** (needs a restart): no Fluent layout, icons, native-dialog setting or robot-window parameter may leak into an old theme. Owned by Task 4 (`isEnabled` false unless the QSS sets it) and checked by Task 9's before/after screenshot comparison.
2. **Maximizing a dock, or hiding the simulation view, in the Fluent layout:** the window-level toolbar stays visible and working, and restoring brings the layout back. Owned by Task 5, step "maximize / hide check".
3. **The play pair in all three simulation states**, including switching state from the menu or keyboard rather than the toolbar: the accent and the label follow the state. Owned by Task 5, state table check.
4. **A robot window opened with no `theme` parameter**, as it is under an old theme or for an extern controller's window: it looks exactly as before. Owned by Task 3's test `test_generic_without_theme_unchanged`.
5. **Message boxes and dialogs created before the main window exists** (splash screen errors, first-run `WbNewVersionDialog`): they must not crash or look half-styled. `WbFluentStyle` must work before `WbMainWindow` is built. Owned by Task 4: `WbGuiApplication` sets the flag from the loaded theme before any dialog exists.

---

## File structure

| File | Responsibility |
|---|---|
| `src/webots/widgets/WbFluentStyle.hpp/.cpp` (new) | Static Fluent flag, plus helpers: `decorateDialog`, `isFluentDark` |
| `src/webots/widgets/WbWizardStepIndicator.hpp/.cpp` (new) | Step-indicator header widget for `QWizard` |
| `src/webots/gui/WbFluentTitleBar.hpp/.cpp` (new) | Windows custom title bar widget (platform-neutral code, used only on Windows) |
| `resources/webots_fluent_dark.qss`, `resources/webots_fluent_light.qss` (new) | Themes |
| `resources/icons/fluent_on_{dark,light}{,_disabled}/` (new, generated) | Icons, plus `LICENSE` (MIT, Fluent UI System Icons) |
| `scripts/fluent_icons/` (new) | `package.json`, `icon_map.json`, `generate.mjs`, `README.md` |
| `resources/projects/plugins/robot_windows/generic/fluent.css`, `fluent_theme.js` (new) | Shared robot-window Fluent styles and theme reader |
| `tests/sources/test_fluent_theme.py` (new) | Source checks: theme coverage, icon completeness, robot-window wiring |
| `resources/images/themes/fluent_dark.png`, `fluent_light.png` (new) | First-run previews (Task 9) |
| Modified | `WbMainWindow`, `WbGuiApplication`, `WbSimulationView`, `WbTreeItem`, `WbPreferences`, `WbNewVersionDialog`, `WbRobotWindow`, `WbMessageBox`, the five wizards, `generic.*`, 19 project robot-window HTML files, `src/webots/Makefile` |

---

## Wave 0 — set-up (controller, not a subagent)

### Task 0: worktree, dependencies, baseline

- [ ] **Step 1:** Create the worktree `../webots-fluent-gui` on a new branch `fluent-gui` from `main-dev` (superpowers:using-git-worktrees).
- [ ] **Step 2:** The owner runs, once:

  ```
  sudo scripts/install/linux_compilation_dependencies.sh && sudo apt install -y clang-format cppcheck xdotool x11-apps imagemagick
  ```

  Check with `dpkg -s cmake swig libzip-dev clang-format xdotool imagemagick` that all are installed.
- [ ] **Step 3:** Baseline build in the worktree.
  - Run the full build from Global Constraints → Build, logging to the scratchpad.
  - Expected: exit 0 and `bin/webots-bin` exists.
- [ ] **Step 4:** Baseline screenshots under the three old themes. Write a capture script, `capture.sh`, in the scratchpad (not in the repo); Task 9 reuses it.
  - Open `projects/robots/gctronic/e-puck/worlds/e-puck.wbt` with the window at 1400×900.
  - For each theme, set `General/theme` in `~/.config/Cyberbotics/Webots-R2025a.conf` and capture the window with `xdotool search --name Webots` + `import -window <id>`.
  - Save to the scratchpad as `before-<theme>.png`.

## Wave 1 — independent of each other (run in parallel)

### Task 1: Fluent icon sets

**Files:**
- Create:
  - `scripts/fluent_icons/package.json`
  - `scripts/fluent_icons/icon_map.json`
  - `scripts/fluent_icons/generate.mjs`
  - `scripts/fluent_icons/README.md`
  - `resources/icons/fluent_on_dark/*.png`
  - `resources/icons/fluent_on_dark_disabled/*.png`
  - `resources/icons/fluent_on_light/*.png`
  - `resources/icons/fluent_on_light_disabled/*.png`
  - one `LICENSE` in each of the four folders
- Test: `tests/sources/test_fluent_theme.py`

**Interfaces:**
- Produces: the four folders with these PNG file names:
  - every name loaded as `enabledIcons:<name>.png` or `disabledIcons:<name>.png` in `src/webots/**/*.cpp`
  - every `url(enabledIcons:…)` / `url(disabledIcons:…)` in `resources/webots_night.qss`
  - the scene-tree category icons `node_robot.png`, `node_device.png`, `node_light.png`, `node_solid.png`, `node_geometry.png`, `node_appearance.png`, `node_joint.png`, `node_world.png`
  - `node.png`, `proto.png`, `field.png`
- Disabled folders need only the names used through `disabledIcons:`.

Steps:

- [ ] **Step 1: Write the failing test** `TestFluentTheme.test_icon_sets_complete` in `tests/sources/test_fluent_theme.py`.
  - **Gather the required names:**
    - `enabled` = names matched by `r'enabledIcons:([A-Za-z0-9_\-]+\.png)'` in `src/webots/**/*.cpp`, plus `url\(enabledIcons:([^)]+)\)` in `resources/webots_night.qss`, plus the 8 `node_*.png` names
    - `disabled` = the same with `disabledIcons:`
  - **Assert:**
    - every enabled name exists in `fluent_on_dark` and `fluent_on_light`
    - every disabled name exists in both `_disabled` folders
    - each folder has a `LICENSE` file containing `MIT License`
    - every PNG opens with `PIL.Image`, is square, and is at least 64 px
  - Use the same header, `WEBOTS_HOME` handling and `unittest` style as `tests/sources/test_icons.py`.
- [ ] **Step 2: Run** `cd $WEBOTS_HOME && python3 -m unittest tests.sources.test_fluent_theme.TestFluentTheme.test_icon_sets_complete -v`.
  - Expected: FAIL (folders missing).
- [ ] **Step 3: Write `icon_map.json`.** It is an object `{ "<webots name without .png>": "<fluent icon base name>" }`, for example `"open_button": "folder_open"`, `"save_button": "save"`, `"real_time_button": "play"`, `"pause_button": "pause"`, `"fast_button": "fast_forward"`, `"step_button": "next"`, `"reset_simulation_button": "previous"`, `"node_robot": "bot"`.
  - Pick the closest glyph in `@fluentui/svg-icons` for every required name.
  - The checkbox check mark, spin-box arrows and tree branches use `checkmark`, `chevron_up`, `chevron_down` and `chevron_right`.
- [ ] **Step 4: Implement `generate.mjs`.**
  - For each map entry, read `node_modules/@fluentui/svg-icons/icons/<fluent>_20_regular.svg`.
  - Set `fill` to `#FFFFFF` (on_dark) or `#1B1B1B` (on_light).
  - Render with `@resvg/resvg-js` at 128×128 with `fitTo: {mode:'width', value:128}`.
  - Write `<webots name>.png` into the enabled folder.
  - Render the disabled set with the same colour at `opacity="0.4"` on the root `<svg>`.
  - Copy the package's `LICENSE` into each folder.
  - Pin both npm packages to exact versions in `package.json`.
  - `README.md` says: `npm ci && node generate.mjs`, run from `scripts/fluent_icons`.
- [ ] **Step 5: Run** `cd scripts/fluent_icons && npm ci && node generate.mjs`, then the Step 2 command.
  - Expected: PASS.
- [ ] **Step 6:** Check visually. Render a contact sheet of `fluent_on_dark` on `#202020` into the scratchpad (for example with `montage` from ImageMagick, or a small HTML page screenshotted with headless Chrome) and look at it. Every glyph must read as the action it stands for.
- [ ] **Step 7: Commit.**
  - Add `scripts/fluent_icons`, but not `node_modules`: add `scripts/fluent_icons/.gitignore` containing `node_modules/`.
  - Add `resources/icons/fluent_on_*` and the test.
  - Message: `Add Fluent icon sets generated from Fluent UI System Icons`.

### Task 2: Fluent Dark and Fluent Light themes

**Files:**
- Create: `resources/webots_fluent_dark.qss`, `resources/webots_fluent_light.qss`
- Test: `tests/sources/test_fluent_theme.py` (add methods)

**Interfaces:**
- Consumes: the icon folder names from Task 1.
- Produces:
  - QSS properties for later tasks:

    | Selector | Property |
    |---|---|
    | `WbMainWindow` | `qproperty-layoutStyle: "fluent"` |
    | `WbMainWindow` | `qproperty-enabledIconPath`, `qproperty-disabledIconPath` (the Task 1 folders) |
    | `WbMainWindow` | `qproperty-coreIconPath: "icons/core"` |
    | `WbMainWindow` | `qproperty-toolBarAlign: "left"` |

  - Object names that later tasks set, so this task must style them:
    - `#fluentToolBarArea` — the window-level toolbar strip
    - `#fluentSegment` — the play group
    - `QToolButton#fluentAccentButton` — the accented play button
    - `#fluentCard` — panes, the scene tree card, the 3D card and the field editor wrapper
    - `#fluentDialogFooter` — the dialog button band
    - `#fluentDialogTitle`, `#fluentMessageTitle`, `#fluentMessageIcon`
    - `WbWizardStepIndicator`
    - `#fluentTitleBar`, plus `QToolButton#fluentCaptionButton` and `QToolButton#fluentCloseButton`
  - Every existing `Q_PROPERTY(QColor)` (`WbTextBuffer`, `WbTreeView`, `WbNewVersionDialog`, `WbSplashScreen`) is set.

Steps:

- [ ] **Step 1: Write failing tests:**
  - **`test_themes_cover_night_selectors`:** every selector of `webots_night.qss` (text before `{`, comments stripped, whitespace normalised) is present in both Fluent files.
  - **`test_theme_headers_and_properties`:**
    - the first line is `/* theme-name: Fluent Dark */` or `/* theme-name: Fluent Light */`
    - each file contains `qproperty-layoutStyle: "fluent"`
    - `enabledIconPath` is `"icons/fluent_on_dark"` (dark) or `"icons/fluent_on_light"` (light), and the disabled paths are the `_disabled` folders
  - **`test_themes_use_palette`:** the dark file contains `#202020`, `#272727`, `#60CDFF` (case-insensitive) and no `#444` window background. The light file contains `#F3F3F3`, `#F9F9F9`, `#005FB8`.
- [ ] **Step 2:** Run the three tests. Expected: FAIL.
- [ ] **Step 3: Write the two themes.**
  - Start from `webots_night.qss` (dark) and `webots_classic.qss` (light).
  - Re-colour with the Global Constraints palette and apply the shapes: control radius 4 px, cards 8 px, `QMainWindow::separator` 8 px transparent, `QSplitter#horizontalSplitter::handle` 8 px transparent.
  - Text inputs: 1 px bottom border in secondary text, 2 px accent on `:focus`.
  - Thin scrollbars without arrows.
  - Selected tree and list items get a subtle fill plus `border-left: 3px solid <accent>`.
  - Tabs get an underline indicator (`QTabBar::tab:selected { border-bottom: 3px solid <accent>; }`, no tab boxes).
  - `QPushButton:default` and `#fluentAccentButton` use accent fill and accent text colour.
  - `#fluentDialogFooter` uses the footer colour, 1 px top stroke and padding 20/24.
  - `#fluentDialogTitle { font-size: 20px; font-weight: 600; }`, `#fluentMessageTitle { font-size: 18px; font-weight: 600; }`
  - `#fluentCard` uses the layer colour, 8 px radius and 1 px stroke.
  - `#fluentTitleBar` is 40 px with a transparent background; `#fluentCloseButton:hover` uses `#C42B1C`.
  - Font: `font-family: "Segoe UI Variable Text", "Segoe UI";` on `QWidget` in both files. Platforms without these fonts fall back to the system default.
- [ ] **Step 4:** Run the tests. Expected: PASS.
- [ ] **Step 5: Commit.** `Add Fluent Dark and Fluent Light themes`.

### Task 3: Robot windows — shared Fluent CSS and theme reader

**Files:**
- Create:
  - `resources/projects/plugins/robot_windows/generic/fluent.css`
  - `resources/projects/plugins/robot_windows/generic/fluent_theme.js`
- Modify:
  - `resources/projects/plugins/robot_windows/generic/generic.html`, `generic.css`, `device_widget.js`, `timeplot_widget.js`
  - the 19 files from `find projects -path '*plugins/robot_windows/*' -name '*.html'`
- Test: `tests/sources/test_fluent_theme.py` (add methods)

**Interfaces:**
- Produces: the page contract with Task 4.
  - The URL may carry `&theme=fluent_dark` or `&theme=fluent_light`.
  - `fluent_theme.js` reads `new URLSearchParams(location.search).get('theme')`.
  - When the value starts with `fluent_`, it sets `document.documentElement.dataset.theme` to that value; otherwise it does nothing.
  - Every rule in `fluent.css` is scoped under `html[data-theme^="fluent"]`.

Steps:

- [ ] **Step 1: Write failing tests:**
  - **`test_fluent_css_scoped`:** every selector in `fluent.css` starts with `html[data-theme^="fluent"]`.
  - **`test_robot_windows_link_fluent`:**
    - `generic.html` links `fluent.css` and `fluent_theme.js`
    - each of the 19 project HTML files links `webots://resources/projects/plugins/robot_windows/generic/fluent.css` and `…/fluent_theme.js`, before its own stylesheet. Installed project windows are served at `/~WEBOTS_HOME/projects/…`, so a relative `../generic/` path does not resolve
  - **`test_generic_without_theme_unchanged`:** compare `git show main-dev:<file>` with the working copy for `generic.css`. The only allowed changes are additions inside `html[data-theme^="fluent"]` blocks: strip those blocks and the rest must equal the original.
- [ ] **Step 2:** Run the tests. Expected: FAIL.
- [ ] **Step 3: Write `fluent_theme.js`** (the contract above, run synchronously in `<head>`).
- [ ] **Step 4: Write `fluent.css`.**
  - Custom properties for both palettes: `html[data-theme="fluent_dark"]` and `html[data-theme="fluent_light"]`.
  - `font-family: "Segoe UI Variable Text","Segoe UI",system-ui,sans-serif`.
  - Buttons, selects and inputs.
  - `input[type=checkbox]` restyled as a 36×18 toggle with `appearance:none`.
  - `input[type=range]` as a Fluent slider: 4 px track, accent fill, 20 px thumb.
  - The generic menu as a navigation list with a selected accent bar.
  - `.device` as a card: layer colour, 8 px radius, 1 px stroke, 12 px padding.
- [ ] **Step 5: Update the generic window.**
  - Add the `<link>` and `<script>` tags to `generic.html`.
  - In `timeplot_widget.js`, read the plot line and background colours from the CSS variables `--fluent-accent` and `--fluent-layer` when `document.documentElement.dataset.theme` is set; otherwise keep today's colours.
  - Don't change the DOM structure.
- [ ] **Step 6:** Add the two tags to each of the 19 project HTML files. Override clashing hard-coded colours only inside `html[data-theme^="fluent"]` blocks in that window's own CSS.
- [ ] **Step 7:** Run the tests. Expected: PASS.
- [ ] **Step 8: Screenshot** with headless Chrome. Open `generic.html` served by `python3 -m http.server` from `resources/projects/plugins`, with `?name=x&theme=fluent_dark`, `…fluent_light` and no theme. With no robot connected the page shows its empty state; check the menu, fonts and colours, and that the no-theme view matches `main-dev`.
- [ ] **Step 9: Commit.** `Add Fluent styles to robot windows`.

## Wave 2 — C++ (Task 4 first, then 5–8 in parallel)

### Task 4: `WbFluentStyle`, defaults, first-run dialog, native dialogs, robot-window parameter

**Files:**
- Create: `src/webots/widgets/WbFluentStyle.hpp`, `src/webots/widgets/WbFluentStyle.cpp`
- Modify:
  - `src/webots/gui/WbGuiApplication.cpp` (`updateStyleSheet`, Windows dark-mode condition)
  - `src/webots/gui/WbMainWindow.hpp/.cpp` (`layoutStyle` property)
  - `src/webots/core/WbPreferences.cpp:98-104`
  - `src/webots/gui/WbNewVersionDialog.cpp`
  - `src/webots/gui/WbRobotWindow.cpp:45`
  - `src/webots/Makefile`

**Interfaces:**
- Produces, in `WbFluentStyle.hpp`:
  - `class WbFluentStyle`, all static:
    - `static bool isEnabled();`
    - `static void setEnabled(bool enabled);`
    - `static bool isDark();` (true for Fluent Dark)
    - `static void setDark(bool dark);`
    - `static void decorateDialog(QDialog *dialog);` (implemented in Task 7; this task declares it with an empty body that returns at once when `!isEnabled()`)
  - Other properties:
    - `WbMainWindow` gets `Q_PROPERTY(QString layoutStyle MEMBER mLayoutStyle READ layoutStyle WRITE setLayoutStyle)`, default `"classic"`.
    - `WbRobotWindow` URLs get `&theme=fluent_dark|fluent_light` when enabled.
- Consumes: Task 2's QSS property.

Steps:

- [ ] **Step 1: Implement `WbFluentStyle`** (static `bool` members, `decorateDialog` stub) and add it to `OTHER_SOURCES`.
- [ ] **Step 2: Set the flag early.** In `WbGuiApplication::updateStyleSheet()`, after `mThemeLoaded` is read, call:
  - `WbFluentStyle::setEnabled(mThemeLoaded.startsWith("webots_fluent_"))`
  - `WbFluentStyle::setDark(mThemeLoaded == "webots_fluent_dark.qss")`

  This is Review Focus 5: the flag is valid before any dialog exists.
- [ ] **Step 3: Cross-check against the QSS.** Add the `layoutStyle` property to `WbMainWindow`. After the existing second `style()->polish(this)`, `assert(WbFluentStyle::isEnabled() == (layoutStyle() == "fluent"))`. This catches a Fluent `.qss` file that doesn't match its name.
- [ ] **Step 4: Native dialogs.** In `WbGuiApplication`, right after `updateStyleSheet()` in the constructor (`WbGuiApplication.cpp:97`), when `WbFluentStyle::isEnabled()` call `QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs)`.
- [ ] **Step 5: Windows dark title bar.** Change the condition at `WbGuiApplication.cpp:590` so that it holds for every theme except `webots_classic.qss` and `webots_fluent_light.qss`.
- [ ] **Step 6: Default theme.** In `WbPreferences.cpp`, set `setDefault("General/theme", "webots_fluent_dark.qss")` in all three platform branches.
- [ ] **Step 7: First-run dialog.** In `WbNewVersionDialog.cpp`:
  - Add Fluent Dark and Fluent Light at the front of `gThemeNamesAndDescription`, with object names `fluent_dark` and `fluent_light`, and raise `NUMBER_OF_THEMES` to 5.
  - Make Fluent Dark the checked default.
  - The `"webots_" + objectName + ".qss"` mapping already yields the right file names.
  - The radio text must not be built from `objectName`; check `WbNewVersionDialog.cpp:76` and use the display name.
- [ ] **Step 8: Robot window URL.** In `WbRobotWindow.cpp:45`, when `WbFluentStyle::isEnabled()`, append `"&theme=" + QString(WbFluentStyle::isDark() ? "fluent_dark" : "fluent_light")` to the URL, before the Safari `#random` suffix.
- [ ] **Step 9: Build and run.**
  - Run the after-C++-edits build from Global Constraints → Build. Expected: exit 0.
  - Run Webots with `General/theme=webots_fluent_dark.qss` and with `webots_night.qss`. Both start, and the Fluent one shows the new colours and icons.
- [ ] **Step 10: Commit.** `Detect Fluent themes and make Fluent Dark the default`.

### Task 5: Main-window Fluent layout (toolbar, cards, play pair)

**Files:**
- Modify:
  - `src/webots/gui/WbSimulationView.hpp/.cpp` (`createToolBar`, `updatePlayButtons`, constructor layout)
  - `src/webots/gui/WbMainWindow.hpp/.cpp` (window-level toolbar area, dock cards)

**Interfaces:**
- Consumes: `WbFluentStyle::isEnabled()`, and Task 2's object names.
- Produces:
  - `QToolBar *WbSimulationView::toolBar() const;`
  - `void WbSimulationView::setTitleBarVisible(bool visible);`

Steps:

- [ ] **Step 1: Toolbar order and labels.** In `createToolBar()`, when Fluent, add the existing actions in this order:
  - **left:** scene-tree toggle, Open, Save, Reload, separator, Add
  - **centre:** expanding spacer, a `QWidget#fluentSegment` that holds Reset, Step, the `mPlayAnchor` position and Fast as `QToolButton`s (or the run of actions drawn as one group; builder's choice per the spec), then `WbSimulationStateIndicator`, then an expanding spacer
  - **right:** Rendering, Take screenshot, Movie, Animation, the sound anchor and volume slider, Restore viewpoint, View menu, maximize/restore simulation view

  More details:
  - Open, Save, Reload and Add get `Qt::ToolButtonTextBesideIcon` with the labels "Open", "Save", "Reload" and "Add node", set on the tool button, not on the shared `QAction` text.
  - All icon-only buttons must have a non-empty `toolTip()`.
  - The classic branch keeps today's code unchanged.
- [ ] **Step 2: Play pair.** The accented button uses the `*_on_accent.png` icon variants (`real_time_button_on_accent`, `pause_button_on_accent`, `fast_button_on_accent`); the other button uses the normal icon. In `updatePlayButtons()`, when Fluent:

  | State | Accented button (`objectName` `fluentAccentButton`, `Qt::ToolButtonTextBesideIcon`) | Label |
  |---|---|---|
  | paused | Real-time | "Run" |
  | real-time | Pause | "Pause" |
  | fast | Pause | "Pause" |

  The other button of the pair gets object name `menuButton` and `Qt::ToolButtonIconOnly`. Call `style()->unpolish/polish` on both buttons after changing the object name.
- [ ] **Step 3: Maximize button.** Add a tool button at the far right that emits the existing `needsMaximize()` or `needsMinimize()`. Its icon is `dock_maximize_button.png` or `dock_minimize_button.png`, following the maximized state that `WbMainWindow` already tracks (`mMaximizedWidget`). Expose the state through `WbSimulationView::setMaximized(bool)`, which `WbMainWindow::maximizeDock/minimizeDock` call.
- [ ] **Step 4: Window-level toolbar.** When Fluent:
  - `WbMainWindow` creates `QWidget#fluentToolBarArea` with a horizontal layout, takes `mSimulationView->toolBar()` out of the simulation view's layout, and adds it there.
  - It installs the strip as the top of the central area: `setMenuWidget` is reserved for Task 8, so wrap `mSimulationView` in a central `QWidget` with a `QVBoxLayout` (strip, then simulation view, 8 px spacing and margins).
  - Call `mSimulationView->setTitleBarVisible(false)`.
- [ ] **Step 5: Cards.** When Fluent:
  - The scene tree and the 3D container widget get object name `fluentCard`.
  - `mSplitter` keeps its handles; the QSS makes them 8 px transparent.
  - The text editor and console docks' content widgets get `fluentCard`.
- [ ] **Step 6: 3D view corners.** Try `view3DContainer->setMask(QRegion(rect, QRegion::Rectangle))` with an 8 px rounded `QPainterPath` region, updated in `resizeEvent`. Keep it only if the 3D view still renders, takes mouse input and resizes without artefacts (check in Step 8). Otherwise remove it and leave square corners.
- [ ] **Step 7: Build** with the after-C++-edits command from Global Constraints. Expected: exit 0.
- [ ] **Step 8: Run and check under Fluent Dark** (Review Focus 2 and 3):
  - The layout matches mockup C.
  - Maximizing the text editor dock hides the other panes while the toolbar strip stays; minimizing restores everything.
  - Hiding the 3D view and the scene tree from the View menu leaves a working toolbar.
  - Pause, Real-time and Fast from the Simulation menu each move the accent and the label as in the Step 2 table.
  - Then start under Night and check the layout is unchanged.
- [ ] **Step 9: Commit.** `Add the Fluent main-window layout`.

### Task 6: Scene-tree category icons

**Files:** Modify `src/webots/scene_tree/WbTreeItem.cpp:161` (`pixmap()`).

**Interfaces:** Consumes `WbFluentStyle::isEnabled()`, the Task 1 `node_*.png` names, and the `WbNodeUtilities` type-name helpers.

- [ ] **Step 1: Category icons.** When Fluent, for `NODE` items, pick by the node's base model name (`mNode->model()->name()` for base nodes; for PROTO instances, the base node's model name through `WbNodeUtilities`/the proto's base type). The categories, in this order (first match wins):

  | Base node type | Icon |
  |---|---|
  | robot (`isRobotTypeName`) | `node_robot` |
  | device (`isDeviceTypeName`) | `node_device` |
  | `DirectionalLight`, `PointLight`, `SpotLight` | `node_light` |
  | `WorldInfo`, `Viewpoint`, `Background`, `Fog` | `node_world` |
  | joints (`HingeJoint`, `Hinge2Joint`, `SliderJoint`, `BallJoint`, and their `*Parameters`) | `node_joint` |
  | geometry (`isGeometryTypeName`) | `node_geometry` |
  | `Appearance`, `PBRAppearance`, `Material`, `ImageTexture`, `TextureTransform` | `node_appearance` |
  | solid, transform or group (`isSolidTypeName`, `Transform`, `Group`, `Pose`) | `node_solid` |
  | anything else | `node` |

  Cache the pixmaps as static `QPixmap`s, as the existing code does. Fields and the classic branch are unchanged.
- [ ] **Step 2: Build and check.** Build, then open the e-puck world under Fluent Dark:
  - the E-puck row shows the robot icon
  - `DirectionalLight` / `TexturedBackgroundLight` show the light icon
  - `RectangleArena` shows the solid icon
  - under Night, the old icons are shown
- [ ] **Step 3: Commit.** `Show node category icons in the Fluent scene tree`.

### Task 7: Dialogs, message boxes, wizards, field editors

**Files:**
- Create: `src/webots/widgets/WbWizardStepIndicator.hpp/.cpp`
- Modify:
  - `src/webots/widgets/WbFluentStyle.cpp` (`decorateDialog`)
  - `src/webots/gui/WbGuiApplication.cpp` (event filter)
  - `src/webots/widgets/WbMessageBox.cpp`
  - `src/webots/gui/WbNewWorldWizard.cpp`, `WbNewControllerWizard.cpp`, `WbNewProtoWizard.cpp`, `WbNewPhysicsPluginWizard.cpp`, `WbNewProjectWizard.cpp`
  - `src/webots/scene_tree/WbFieldEditor.cpp:121-127`, `WbPositionViewer.cpp`, `WbVelocityViewer.cpp`, `WbPhysicsViewer.cpp`
  - `src/webots/Makefile`

**Interfaces:**
- Consumes: `WbFluentStyle::isEnabled()`, and the Task 2 object names `fluentDialogFooter`, `fluentDialogTitle`, `fluentMessageTitle`, `fluentMessageIcon`, `fluentCard`.
- Produces: `class WbWizardStepIndicator : public QWidget`, with:
  - `WbWizardStepIndicator(const QStringList &stepTitles, int currentStep, QWidget *parent);`
    - paints one numbered circle and title per step, joined by a 1 px line
    - steps before `currentStep` show ✓
    - the current step is filled with the accent (`palette().highlight()`, which the QSS sets)
  - `static void install(QWizard *wizard);`
    - for every page in `wizard->pageIds()`, it moves all items of the page's existing layout into a new inner layout of the same orientation, keeping spacing and margins, using `takeAt(0)`/`addItem`, then deleting the old layout
    - it then sets a new `QVBoxLayout` on the page: a `WbWizardStepIndicator` for that page (titles are the pages' `title()`, current step is the page's index), then the inner layout
    - this works for the `QVBoxLayout` and `QHBoxLayout` pages the five wizards use

Steps:

- [ ] **Step 1: `decorateDialog`.** Implement `WbFluentStyle::decorateDialog(QDialog *dialog)`:
  - find the dialog's `QDialogButtonBox`, or the last `QHBoxLayout` that holds `QPushButton`s
  - wrap it in a `QWidget#fluentDialogFooter`
  - set the dialog layout's contents margins to 24, except at the footer, which spans the full width
  - mark the dialog with the dynamic property `fluentDecorated=true` so it runs once
- [ ] **Step 2: Apply it to every dialog.** `WbGuiApplication` installs an application-wide event filter, only when Fluent, that calls `WbFluentStyle::decorateDialog` on the first `QEvent::Show` of any `QDialog` (this includes `QMessageBox`, `QWizard` and `QFileDialog`).
- [ ] **Step 3: Message boxes.** For `QMessageBox`, `decorateDialog` also:
  - sets the text label's object name to `fluentMessageTitle`
  - wraps the icon label in a 40 px round badge named `fluentMessageIcon`
  - keeps the default button accent from `QPushButton:default`

  `WbMessageBox`'s public API doesn't change.
- [ ] **Step 4: Wizards.** In each wizard's constructor, when Fluent:
  - `setWizardStyle(QWizard::ModernStyle)`
  - `setSideWidget(nullptr)`
  - `setOption(QWizard::NoBackButtonOnStartPage, false)`
  - call `WbWizardStepIndicator::install(this)` after all pages are added
  - Cancel stays on the left: `CancelButtonOnLeft` is already set.
- [ ] **Step 5: Field editors and viewers.** When Fluent:
  - `WbFieldEditor`'s `wrapper` gets object name `fluentCard` and 12 px contents margins.
  - The title label shows `<b>fieldName</b> · <type>` in secondary colour.
  - The three viewers get the same card treatment.
- [ ] **Step 5b: Fix hard-coded colours.** `WbPreferencesDialog.cpp:368-375` sets `color: white` on the browser field for every non-Classic theme; under Fluent Light that is white on white. Under Fluent, don't set the colour at all and let the QSS decide. If a default button lives inside `#NodePane` or `#LoginTabs`, add matching `:default` accent rules to both Fluent themes.
- [ ] **Step 6: Build.** Expected: exit 0.
- [ ] **Step 7: Check under Fluent Dark.** Open Preferences, Add node, Open sample world, Find/Replace, About, a save-warning message box (edit the world, then reload) and the New world wizard (all pages). Then check that Night is unchanged.
- [ ] **Step 8: Commit.** `Apply the Fluent dialog style to dialogs, wizards and field editors`.

**Deviations (final review):**
- `#fluentDialogTitle` styles the title label of the `QWizard` header, shared by all the pages of a wizard. `WbWizardStepIndicator::install()` finds it, once the first page is shown, as the label outside the pages whose text is the page title. The other dialogs have no title label of their own: their title stays in the window caption.
- `#fluentMessageTitle` applies only to a message box with informative text: its main text then reads as a title above the informative text. A message box without informative text keeps `qt_msgbox_label` and the body text style.
- The step indicator follows the wizard's path instead of the page index: the visited pages (`QWizard::visitedIds()`) are done, `currentId()` is current, and the pages after it are the ones the current choices lead to (`QWizardPage::nextId()`). A page the path skips, as the IDE page of the New controller wizard for Python, Java and MATLAB, is left out.

### Task 8: Windows custom title bar and Mica

**Files:**
- Create: `src/webots/gui/WbFluentTitleBar.hpp/.cpp`
- Modify: `src/webots/gui/WbMainWindow.hpp/.cpp` (`nativeEvent`, title-bar install), `src/webots/Makefile`

**Interfaces:**
- Consumes: `WbFluentStyle::isEnabled()`, `WbFluentStyle::isDark()`.
- Produces: `class WbFluentTitleBar : public QWidget`, with:
  - `WbFluentTitleBar(QMenuBar *menuBar, QWidget *parent);`
  - `QRect maximizeButtonGeometry() const;`
  - `bool isDragArea(const QPoint &localPos) const;`
  - signals `minimizeClicked()`, `maximizeClicked()`, `closeClicked()`

  The class contains no Win32 code, so it compiles on every platform.

Steps:

- [ ] **Step 1: The title bar widget.** Implement `WbFluentTitleBar`:
  - 40 px high, object name `fluentTitleBar`
  - left to right: the app icon (`coreIcons:webots.png`, 16 px), the moved `QMenuBar`, a stretch, and three 46×40 `QToolButton`s named `fluentCaptionButton` (minimize, maximize/restore) and `fluentCloseButton`, using Segoe Fluent Icons glyphs ``, ``/`` and ``, with a text fallback `–`, `□`, `✕` when the font is missing
  - `isDragArea` is true outside the menu bar's and the buttons' geometry
- [ ] **Step 2: Install it (Windows only).** Under `#ifdef _WIN32`, when Fluent, `WbMainWindow`:
  - calls `setMenuWidget(new WbFluentTitleBar(mMenuBar, this))` instead of `setMenuBar`
  - keeps the native frame styles
  - calls `DwmExtendFrameIntoClientArea` with margins `{0,0,1,0}`
  - implements `nativeEvent`:
    - `WM_NCCALCSIZE` (wParam TRUE): return 0 and, when maximized, inset the rect by `GetSystemMetrics(SM_CXFRAME)+SM_CXPADDEDBORDER`
    - `WM_NCHITTEST`: resize edges within 8 px, then `HTMAXBUTTON` inside `maximizeButtonGeometry()`, then `HTCAPTION` where `isDragArea`, then `HTCLIENT`
    - `WM_NCLBUTTONDOWN`/`UP` on `HTMAXBUTTON`: toggle maximize
  - connects the button signals to `showMinimized`, `showMaximized`/`showNormal` and `close`
- [ ] **Step 3: Mica (Windows only).**
  - If `RtlGetVersion` reports build ≥ 22621, call `DwmSetWindowAttribute(hwnd, 38 /*DWMWA_SYSTEMBACKDROP_TYPE*/, &(int){2 /*DWMSBT_MAINWINDOW*/}, sizeof(int))`, and set `WbMainWindow` and `#fluentToolBarArea` to a transparent background (`setAttribute(Qt::WA_TranslucentBackground)` on the main window only if the spike in Task 9 proves it works; otherwise keep the solid background).
  - Keep `WbGuiApplication::setWindowsDarkMode` for Fluent Dark.
- [ ] **Step 4: Build on Linux** with the after-C++-edits command from Global Constraints. Expected: exit 0; `WbFluentTitleBar` compiles but isn't used.
- [ ] **Step 5: Windows checklist.** Write the owner's test list in `docs/superpowers/plans/2026-11-27-fluent-gui-windows-checklist.md`:
  1. **Spike first:** Mica + transparent background + 3D view rendering while moving and resizing.
  2. Aero Snap; Snap Layouts on hovering maximize.
  3. Resize on all four edges and corners.
  4. Maximize and restore (no content cut off at the screen edge).
  5. Double-click the title area to maximize.
  6. Alt+Space system menu.
  7. Drag on the empty title area.
  8. Menus open from the title bar.
  9. Windows 10 fallback (no Mica, solid background).
  10. Fluent Light shows light caption colours.
- [ ] **Step 6: Commit.** `Add the Windows Fluent title bar and Mica backdrop`.

## Wave 3 — verification (controller)

### Task 9: Full build, screenshots, previews, checks

- [ ] **Step 1: Clean release build.** `make -j10 release CC="ccache gcc" CXX="ccache g++"` from the worktree root. Expected: exit 0.
- [ ] **Step 2: Old themes unchanged** (Review Focus 1).
  - Capture `after-<theme>.png` for Classic, Dusk and Night exactly as in Task 0 Step 4.
  - Run `compare -metric AE before-X.png after-X.png diff.png`. Expected: 0 differing pixels, apart from the clock area of the time indicator; mask that box out.
- [ ] **Step 3: Fluent screenshots.**
  - Capture the main window, every dialog and wizard page, a message box, the field editor for an SFVec3f/SFRotation/SFColor/SFBool field, the three viewers and the file dialog, under Fluent Dark and Fluent Light.
  - Compare them side by side with the two mockups.
  - Fix any mismatch in the owning task's files, then re-run that task's commit step.
- [ ] **Step 4: First-run previews.** Crop the Fluent Dark and Fluent Light main-window captures to the size of `resources/images/themes/night.png` and save them as `fluent_dark.png` and `fluent_light.png`. Commit with message `Add Fluent theme previews to the first-run dialog`.
- [ ] **Step 5: Robot windows.** Run the e-puck world under Fluent Dark and open its robot window. The browser URL contains `&theme=fluent_dark` and the page is Fluent. Under Night the URL has no `theme` and the page looks as before.
- [ ] **Step 6: Source checks.**
  - Run: `cp dependencies/.clang-format-9 .clang-format && python3 -m unittest tests.sources.test_fluent_theme tests.sources.test_clang_format tests.sources.test_cppcheck tests.sources.test_license tests.sources.test_line_ending -v`.
  - Expected: all OK.
  - Delete the copied `.clang-format` afterwards.
- [ ] **Step 7: Final review.** Run a whole-branch review on Fable, apply the fixes, then merge `fluent-gui` into `main-dev` with `git merge --no-ff`. Re-run Step 6 on the merged tree unless `git diff --quiet fluent-gui HEAD`, then remove the worktree and the branch.

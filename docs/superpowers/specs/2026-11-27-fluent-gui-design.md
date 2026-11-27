# Fluent GUI restyle — design

Date: 2026-11-27 · Branch base: `main-dev` (personal fork, not for upstream)

## Intent

The Webots desktop GUI looks dated: square corners, 2 px solid separators, gradient buttons, heavy coloured PNG icons, and cramped spacing. The owner wants it to look modern, in the style of Microsoft Fluent Design (Windows 11). They chose the most complete option, "C", from the HTML mockup comparison. Option C means:

- Fluent themes and Fluent icons
- on Windows 11: a Mica backdrop and a custom title bar with the menu merged into it
- panes shown as rounded cards with gaps
- a regrouped toolbar
- per-node-type icons in the scene tree

The work stays in the owner's fork, so it doesn't have to meet upstream review rules. Even so, nothing outside the Fluent themes should change.

## Goals

1. Add two themes, **Fluent Dark** and **Fluent Light**. Fluent Dark becomes the default for new users on every platform.
2. Replace every GUI icon in the Fluent themes with Fluent-style line icons.
3. When a Fluent theme is active, switch to the Fluent layout:
   - panes as rounded cards with 8 px gaps
   - a regrouped toolbar
   - text labels on the primary buttons
   - per-node-type scene tree icons
4. **Windows only:** a frameless main window with a custom title bar containing the app icon, the menu bar and the caption buttons, plus a Mica backdrop on Windows 11.
5. **Every sub-page** gets the Fluent look when a Fluent theme is active (section 7):
   - all dialogs, wizards and message boxes
   - the field editors and viewers under the scene tree
   - the file dialogs
   - the HTML robot windows

## Non-goals

- No change to the 3D view's rendering. WREN, backgrounds and manipulator colours stay as they are.
- No change to the web interface (`resources/web`: streaming viewer and animation player).
- No per-dialog re-layout: sub-pages get a shared Fluent dialog style, and each dialog's contents keep their current arrangement.
- No custom title bar on Linux or macOS. Those keep the native title bar and a normal menu bar, with the cards, icons and colours.
- No new features and no change to what any action does.

## Anti-goals (a failure even if it looks right)

- The Classic, Dusk or Night themes look or behave any differently.
- On Windows the main window loses Aero Snap, Snap Layouts on the maximize button, edge resizing, drag-to-move, double-click-to-maximize, or the system menu (Alt+Space).
- The 3D view flickers, renders black, or gets slower because of the backdrop or the frameless window.
- Docks can no longer be floated, closed, restored, or resized by dragging separators.

## Constraints and facts from the code

- **Theme files:**
  - Themes are `resources/*.qss` files that start with `/* theme-name: … */`. `WbPreferencesDialog` lists them automatically.
  - `WbGuiApplication::updateStyleSheet()` appends `stylesheet.<platform>.qss` to the chosen theme.
  - Changing the theme already requires a restart (`WbPreferencesDialog.cpp:144`). Layout decisions can therefore be made once, at startup.
- **QSS-driven properties:**
  - Themes already drive C++ through `qproperty-*`, for example `WbMainWindow { qproperty-enabledIconPath; qproperty-toolBarAlign }`.
  - Icons load through the `enabledIcons:`, `disabledIcons:` and `coreIcons:` search paths, set in `WbMainWindow.cpp:132`.
  - The code uses 52 distinct icon file names. `resources/icons/light` holds white glyphs for the dark themes; `resources/icons/dark` holds dark glyphs for the light themes.
- **Default theme:** `core/WbPreferences.cpp:98-104` sets the default per platform: `webots_classic.qss` on Windows and macOS, `webots_night.qss` on Linux.
- **First-run theme picker:**
  - `gui/WbNewVersionDialog.cpp` hard-codes 3 themes (`NUMBER_OF_THEMES`, `gThemeNamesAndDescription`).
  - It shows `resources/images/themes/<name>.png` previews and maps a radio button to `webots_<objectName>.qss`.
- **Toolbar:**
  - The toolbar is a `QToolBar` built in `WbSimulationView::createToolBar()` (`gui/WbSimulationView.cpp:169`). It sits under that view's `WbDockTitleBar`.
  - Its contents, in order: scene-tree toggle, Add, Restore viewpoint, View menu | Open, Save, Reload | `WbSimulationStateIndicator` (time and speed), Reset, Step, the play pair at `mPlayAnchor`, Rendering | Take screenshot, Movie, Animation | sound anchor and volume slider. `mToggleView3DAction` exists but is only in the View menu, not on the toolbar.
- **3D view:**
  - The 3D view is a native `QWindow` (`WbView3D`) embedded with `QWidget::createWindowContainer` (`gui/WbSimulationView.cpp:74`).
  - Child widgets and QSS cannot paint over it or round its corners.
- **Existing Windows DWM code:** `WbGuiApplication.cpp:499-600` already calls `SetWindowCompositionAttribute(WCA_USEDARKMODECOLORS)` for dark themes on Windows.
- **Qt version:** 6.5.3, bundled by `dependencies/Makefile.linux` and the Windows/macOS installers.
- **Scene tree icons:** `WbTreeItem::pixmap()` (`scene_tree/WbTreeItem.cpp:161`) returns one of three static pixmaps: `node.png`, `proto.png` or `field.png`.
- **Sub-pages (Qt):**
  - 14 `QDialog` subclasses: About, Add inertia matrix, Add node, Find/Replace, Guided tour, Insert EXTERNPROTO, New version, Open sample world, Preferences, Project relocation, Share, Updated, Video recorder, Webots update.
  - 5 `QWizard` subclasses: New world, New controller, New PROTO, New physics plugin, New project.
  - `WbSaveWarningDialog` (a `QMessageBox`), plus about 130 `WbMessageBox`/`QMessageBox` calls.
  - The field editors in `scene_tree/` (`Wb*Editor`, `WbFieldEditor`, `WbValueEditor`) and `WbPositionViewer`, `WbVelocityViewer`, `WbPhysicsViewer`.
  - All of these inherit the application stylesheet already.
  - 12 call sites use `QFileDialog` static functions, which are native dialogs today.
- **Robot windows (HTML):**
  - `WbRobotWindow` opens `http://localhost:<port>/robot_windows/<name>/<name>.html?name=<robot>` in the user's browser (`gui/WbRobotWindow.cpp:45`).
  - The shared generic window is `resources/projects/plugins/robot_windows/generic/` (`generic.html`, `generic.css`, `device_widget.js`, plot and radar widgets).
  - 19 project-specific robot windows (`projects/**/plugins/robot_windows/*/*.html`) carry their own CSS.
- **Verification limits:**
  - This WSL machine (Ubuntu 26.04, a supported build OS) can build Webots for Linux and screenshot it under WSLg.
  - Windows-only parts (frameless window, Mica) can only be built and checked by the owner on Windows.

## Approaches considered

| | Approach | Trade-off |
|---|---|---|
| A | Two new QSS themes only | Zero C++, but the old PNG icons clash with the new look |
| B | A + a Fluent icon set, swapped through QSS | Still zero C++, about 80% of the look; layout and title bar unchanged |
| **C (chosen)** | B + Fluent layout in C++ (cards, toolbar, tree icons) + a Windows custom title bar with Mica | Closest to Fluent. Needs C++ changes and carries Windows-only risk that can't be tested here |

The owner picked C after seeing the mockup. The mockup is `2026-11-27-fluent-gui-mockup.html`, next to this document.

For sub-pages the owner picked a **shared Fluent dialog style** over re-laying-out each dialog. The sub-page mockup is `2026-11-27-fluent-gui-subpages-mockup.html`.

## Decisions made by the owner

- **Title bar:** custom title bar and Mica on Windows only. Linux and macOS keep the native title bar but get everything else.
- **Themes:** Fluent Dark and Fluent Light are added next to Classic, Dusk and Night. **Fluent Dark becomes the default on all platforms.** The Fluent layout is active only while a Fluent theme is selected. The old themes keep today's layout.
- **Scope:** personal fork. Larger C++ changes are acceptable.
- **Structure:** follow mockup C. In the Fluent layout the toolbar moves to window level, the simulation view's title bar is hidden, and the scene tree and the 3D view become separate cards (section 4).
- **Sub-page scope:** everything Qt draws, plus the HTML robot windows, plus the file dialogs. The web interface stays out.
- **File dialogs:** in the Fluent themes, use Qt's own file dialog with the theme applied, accepting the loss of native features (recent files, cloud folders). The old themes keep native dialogs.
- **Toolbar labels:** these buttons show icon and text: Open, Save, Reload, Add node, Run/Pause. All other buttons are icon-only and must have a tooltip. Buttons with text need no tooltip.

## Design

### 1. Theme switch for the layout

- Add a QSS-driven property, following the existing `qproperty-toolBarAlign` pattern: `WbMainWindow { qproperty-layoutStyle: "fluent"; }`. Only the Fluent `.qss` files set it, and it defaults to `"classic"`.
- C++ reads it once at startup and branches only in the places listed below.
- Add one helper, for example `WbMainWindow::isFluentLayout()` or a small static on `WbGuiApplication`, for the other classes to query.

### 2. Themes (`resources/webots_fluent_dark.qss`, `resources/webots_fluent_light.qss`)

- Start from `webots_night.qss` and `webots_classic.qss` so every existing selector stays covered. Change only values and add rules for the new object names.
- **Palette (dark):**

  | Role | Value |
  |---|---|
  | window | `#202020` |
  | pane/layer | `#272727` |
  | control | `#2C2C2C` |
  | stroke | `rgba(255,255,255,.07)` |
  | text | `#FFFFFF` |
  | secondary text | `rgba(255,255,255,.72)` |
  | accent | `#60CDFF` |
  | text on accent | `#003A57` |

- **Palette (light):**

  | Role | Value |
  |---|---|
  | window | `#F3F3F3` |
  | pane | `#F9F9F9` |
  | control | `#FFFFFF` |
  | stroke | `rgba(0,0,0,.06)` |
  | text | `#1B1B1B` |
  | accent | `#005FB8` |
  | text on accent | `#FFFFFF` |

- **Shapes:** 4 px radius on controls, 8 px on cards. Text inputs get a 1 px bottom border in secondary text colour, which turns into a 2 px accent border on focus.
- **Selection in lists and trees:** a subtle fill plus a 3 px accent bar on the left. QSS can't draw the bar as a pseudo-element; use a `border-left` on `::item:selected` or let the builder find an equivalent.
- **Font:**
  - UI: `"Segoe UI Variable Text", "Segoe UI"` on Windows; the system default elsewhere, through the platform stylesheet.
  - Code: Cascadia Code or Consolas on Windows, through the editor font default.
- **Other:** thin scrollbars without arrows, and quiet hover fills (`rgba(…,.06)`).
- **Q_PROPERTY colours:** set every existing `Q_PROPERTY(QColor)` (editor syntax colours, tree view colours, splash screen) in both themes.
- **Icon folders:** point `enabledIconPath`, `disabledIconPath` and `coreIconPath` at the new icon folders (section 3).

### 3. Icons

- **Source:** Microsoft Fluent UI System Icons (MIT). Use the "Regular" style; use "Filled" only for the Run button's active state if it helps.
- **Coverage:** map every one of the 52 icon file names the code loads to the closest Fluent glyph. Write the mapping as a table in the implementation plan.
- **Folders:**

  | Folder | Glyphs | Used by |
  |---|---|---|
  | `resources/icons/fluent_on_dark/` | white | Fluent Dark |
  | `resources/icons/fluent_on_light/` | near-black | Fluent Light |
  | one disabled-state folder per theme | 40% opacity | both |

  Each folder keeps the **same file names** as today, so the icon-loading code doesn't change.
- **Format:** PNG, rendered from the SVGs by a script committed under `scripts/icon_studio/` or a new `scripts/fluent_icons/`.
- **Licence:** add the Fluent icons' MIT licence file next to the icons.
- **`coreIcons`:** the app logo and the core icons stay as they are.

### 4. Fluent layout (all platforms)

#### Structure (owner's decision: follow mockup C)

Today the scene tree is not a dock of its own. It sits inside `WbSimulationView`, in `mSplitter` next to the 3D view container (`gui/WbSimulationView.cpp:66-98`). The toolbar sits inside the same widget, under the simulation view's `WbDockTitleBar` (`:109-123`). In the Fluent layout this changes as follows:

- **Toolbar position:** the toolbar is placed at **window level**, directly under the title bar (Windows) or the menu bar (Linux/macOS), spanning the whole window width. On Windows it sits on the Mica background, not in a card.
  - It is still the `QToolBar` built by `WbSimulationView::createToolBar()`. In the Fluent layout `WbMainWindow` re-parents it into the window-level area; in the classic layout it stays where it is today.
  - It stays visible when the simulation view is hidden or another dock is maximized.
- **Simulation view title bar:** hidden in the Fluent layout.
  - Its **maximize/restore** button becomes an icon-only toolbar button at the far right. It calls the same `needsMaximize`/`needsMinimize` path.
  - **Close** is already available as the View menu's toggle 3D view and toggle scene tree actions.
- **Scene tree and 3D view:** they become two separate cards. Keep the existing `mSplitter`, and make its handle an 8 px transparent gap.
- **Other docks:** the text editor and the consoles are main-window docks. They are drawn as rounded cards on the window background, with 8 px gaps (`QMainWindow::separator` 8 px, transparent, and card styling on the dock contents).
- **3D view corners:** the native child window can't be rounded by QSS. Either apply a rounded `setMask` on the `createWindowContainer` widget, or leave the 3D view square inside its card with no visible gap. That choice is the builder's, after checking that the mask doesn't hurt rendering or input.

#### Toolbar contents (`WbSimulationView::createToolBar`)

The toolbar keeps exactly today's items: nothing added, nothing removed. The only addition is the maximize button that moves over from the hidden title bar. Items are regrouped left to right:

| Position | Contents |
|---|---|
| left | scene-tree toggle · **Open** · **Save** · **Reload** · separator · **Add node** |
| centre | segmented group (rounded container): Reset · Step · the play pair (see below), then the `WbSimulationStateIndicator` (time and speed) |
| right | Rendering · Take screenshot · Movie · Animation · sound anchor and volume slider · Restore viewpoint · View menu · maximize/restore simulation view |

- Bold items show text beside the icon (`Qt::ToolButtonTextBesideIcon`, set per button). Every other button is icon-only and must have a tooltip; add one where an action has none. Buttons with text need no tooltip.
- The labels are short and toolbar-only: "Open", "Save", "Reload", "Add node", "Run", "Pause". Don't change the action texts the menus share. Set the label on the tool button, or use `QAction::iconText`.
- **The play pair keeps today's behaviour.** `updatePlayButtons()` (`WbSimulationView.cpp:948-993`) still shows two of the three actions next to `mPlayAnchor`:

  | Simulation state | Buttons shown |
  |---|---|
  | paused | Real-time + Fast |
  | real-time | Pause + Fast |
  | fast | Real-time + Pause |

  In the Fluent layout, the button that starts or stops running gets the accent fill and a text label:

  | Simulation state | Accented button and label |
  |---|---|
  | paused | Real-time, labelled "Run" |
  | real-time | Pause, labelled "Pause" |
  | fast | Pause, labelled "Pause" |

  The other button of the pair is icon-only. The pair must sit inside the segmented container, so the anchor-replacement logic has to work inside it, or the container is drawn around a run of toolbar actions. That choice is the builder's.

#### Dock title bars (`widgets/WbDockTitleBar`)

- Restyle through QSS: 600-weight title, quiet buttons.
- Keep every button and behaviour (float, close, maximize, minimize).

#### Scene tree icons

In the Fluent layout, `WbTreeItem::pixmap()` returns an icon by node category, decided from the base node type with `WbNodeUtilities`:

| Category | Icon file |
|---|---|
| robot | `node_robot.png` |
| device (sensor or actuator) | `node_device.png` |
| light | `node_light.png` |
| solid / transform / group | `node_solid.png` |
| geometry | `node_geometry.png` |
| appearance / material / texture | `node_appearance.png` |
| joint | `node_joint.png` |
| world-level (WorldInfo, Viewpoint, Background, Fog) | `node_world.png` |
| other | `node.png` |

- Fields keep `field.png`.
- **PROTO instances** use their base type's category icon. PROTO status is no longer shown by the icon in the Fluent layout; that is the builder's call, and the owner can revisit it.
- The new icon files exist only in the Fluent icon folders. The classic layout keeps today's three-icon behaviour.

### 5. Windows custom title bar and Mica (Windows only, Fluent layout only)

#### Frameless window that keeps native behaviour

- Keep `WS_CAPTION | WS_THICKFRAME` styles.
- Handle `WM_NCCALCSIZE` in `WbMainWindow::nativeEvent` to remove the non-client area.
- Handle `WM_NCHITTEST`:
  - `HTCAPTION` on the empty title bar
  - `HTMAXBUTTON` over the maximize button, so Windows 11 Snap Layouts appear
  - resize edges
  - `HTCLIENT` over menus and buttons
- Don't use `Qt::FramelessWindowHint` alone: it loses snap and Snap Layouts.

#### Title bar widget

Installed with `QMainWindow::setMenuWidget`. Left to right:

- app icon
- the existing `QMenuBar` (moved, not rebuilt)
- a draggable empty area
- minimize, maximize/restore and close buttons drawn in Fluent style; close turns red on hover
- height about 40 px
- maximized windows must account for the frame inset, so content isn't cut off at the screen edge

#### Mica

- On Windows 11 22H2 or later, call `DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE, DWMSBT_MAINWINDOW)` with `DwmExtendFrameIntoClientArea`. The window background must stay transparent where Mica should show (the title bar and the gaps between cards). Cards stay opaque.
- Detect the OS version at runtime. On Windows 10, or if the call fails, fall back to the solid theme background, with the same layout and no Mica.
- Keep the existing immersive dark mode call for the Fluent Dark theme.
- Today `WbGuiApplication::updateStyleSheet()` turns on Windows dark mode for every theme except Classic (`windowsDarkMode = mThemeLoaded != "webots_classic.qss"`). Fluent Light must get the light caption colours too, so exclude it as well.

**Main technical risk:** Mica with a transparent Qt widget background and a native OpenGL child window (the 3D view) may cause flicker or black rendering. **The first implementation step on Windows is a spike that proves this combination works.**

- If the spike fails, ship the custom title bar without Mica, on the solid background. That's an acceptable outcome.
- The spike runs on the owner's Windows machine.

### 6. Defaults and the first-run dialog

- `core/WbPreferences.cpp`: the default `General/theme` becomes `webots_fluent_dark.qss` on all three platforms. Existing users keep their saved theme.
- `gui/WbNewVersionDialog.cpp`:
  - Add Fluent Dark and Fluent Light to the theme list, first and selected by default.
  - Add preview images `resources/images/themes/fluent_dark.png` and `fluent_light.png`.
  - The radio button object names must map to the file names (`webots_fluent_dark.qss`).
  - Take the preview images from the finished Linux build.

### 7. Sub-pages

Mockup: `2026-11-27-fluent-gui-subpages-mockup.html`. Everything here is active only with a Fluent theme.

#### Shared dialog style (QSS plus a little C++)

- **Content area:** 24 px padding on the window's layer colour.
- **Page title:** 20 px, weight 600, where a dialog or page has a title. Subtitle in secondary text.
- **Button row (footer):**
  - sits on a darker band (`#1C1C1C` dark, `#F3F3F3` light), separated by a 1 px stroke, with 20 px × 24 px padding
  - buttons 32 px high, at least 96 px wide, 4 px radius
  - the **default** button (`QPushButton:default`, or the `QDialogButtonBox` accept role) uses the accent fill
  - Cancel stays on the right next to the others, except in wizards, where it is on the left as today
- **How to build it:**
  - QSS alone can't give the button row its own band. Add a small shared helper, for example `WbFluentDialog::decorate(QDialog *)`, that tags the button row with an object name and sets the content margins.
  - Call it from each dialog's constructor in the Fluent layout, or install it once through an application-wide event filter on `QEvent::Show` for `QDialog` widgets. That choice is the builder's.
- **Tabs (Preferences):** an underline indicator: 3 px accent bar under the selected tab, no tab boxes.
- **Inputs:** combo boxes, line edits, spin boxes and check boxes follow section 2. Checked boxes are accent-filled with a check mark.
- **Native title bars:** dialogs keep them (Windows 11 rounds them already). On Windows, apply the same immersive dark-mode attribute as the main window for Fluent Dark.

#### Message boxes

`WbMessageBox`, `WbSaveWarningDialog` and plain `QMessageBox` follow the Fluent ContentDialog look:

- an 18 px title (the box's text) beside a round tinted icon badge
- the informative text in secondary colour below
- the shared footer, with the default button accented
- **Implementation:** QSS on `QMessageBox` plus the shared helper. `WbMessageBox`'s public API doesn't change.

#### Wizards (all five)

- Use `QWizard::ModernStyle` on every platform in the Fluent layout. Today the default on Windows is AeroStyle.
- Add a **step indicator** above the page: one numbered circle per page, plus the page title.
  - Done pages show a check mark; the current page is accent-filled.
  - Use the pages' existing titles.
  - Implement it as one shared widget in the wizard's header area, for all five wizards.
- Then the page title (20 px) and subtitle, the page's existing fields, and the footer with Cancel on the left and Back / Next (accented) / Finish on the right.

#### Field editors and viewers (under the scene tree)

- Show them as a card: layer colour, 8 px radius, 12 px padding.
- Header: field name in 600 weight, plus the field type in secondary text.
- Inputs as in section 2. The X/Y/Z (and angle) labels use tertiary text.
- No change to which editor appears for which field type.

#### File dialogs

- In the Fluent layout, set `QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs)` at startup. Every `QFileDialog` (12 call sites) and `QColorDialog`/`QFontDialog` then uses Qt's widgets, themed by the QSS.
- Style the sidebar, the list view and the path field per section 2.
- The old themes keep native dialogs.

#### Robot windows (HTML)

- **Telling the page the theme:** in the Fluent layout, `WbRobotWindow` appends `&theme=fluent_dark` or `&theme=fluent_light` to the URL. Pages read it and set `<html data-theme="…">`. Without the parameter (old themes), pages look exactly as today.
- **Shared stylesheet:** add `resources/projects/plugins/robot_windows/generic/fluent.css`. It must live under `generic/`: `WbTcpServer` (`gui/WbTcpServer.cpp:376-379`) serves only `robot_windows/generic/…` from Webots' resources, and maps every other `robot_windows/…` URL to the current project's plugins folder. Project windows link it as `../generic/fluent.css`. The stylesheet holds:
  - the palette as CSS custom properties, for dark and light
  - fonts
  - buttons, selects and inputs
  - toggles (replacing the enable checkboxes)
  - range sliders
  - cards
  - a navigation menu style
  
  Every rule is scoped under `html[data-theme^="fluent"]`.
- **Generic robot window** (`generic.html/.css/.js`, `device_widget.js`, plot widgets):
  - link `fluent.css` and add the theme-reading snippet
  - left device-type menu with an accent selection bar
  - one card per device, enable checkbox → toggle, motor slider → Fluent slider
  - plot lines in the accent colour, plot backgrounds on the layer colour
  - the existing DOM structure and behaviour are kept; only classes, styles and plot colours change
- **The 19 project-specific robot windows:** each links `fluent.css` and the theme snippet, so their controls, fonts and colours turn Fluent. Their own layouts aren't reworked. Where a window's own CSS hard-codes colours that clash in dark mode, override them inside the Fluent scope in that window's CSS.

## Verification

- **Linux (this machine):**
  1. Build with `make -j$(nproc)`.
  2. Run under WSLg with each of the five themes.
  3. Take screenshots of the main window with a sample world (for example `projects/robots/gctronic/e-puck/worlds/e-puck.wbt`).
  4. Check that Classic, Dusk and Night look **identical to before**: compare screenshots before and after on the same world.
  5. Check that the Fluent layout matches the mockup.
- **Sub-pages (Linux):**
  - Open and screenshot, in both Fluent themes and in one old theme:
    - every dialog
    - every wizard (each page)
    - a message box
    - the field editor for each field type
    - the Position, Velocity and Physics viewers
    - the file dialog
  - Open the generic robot window (e-puck world) and three project robot windows (e-puck, thymio2, automobile) in a browser, in both Fluent themes and with no theme parameter. Check that the old look is unchanged without the parameter.
- **Source checks:**
  - `python -m unittest tests/sources/test_clang_format.py`, with `dependencies/.clang-format-9` copied in as CI does
  - `test_cppcheck`, `test_license`, `test_line_ending`
- **Windows (owner):** a checklist delivered with the work:
  - snap and Snap Layouts
  - resize on all edges
  - maximize and restore
  - Alt+Space
  - dragging on the title bar
  - Mica on Windows 11, and the fallback on Windows 10
  - the 3D view renders while moving and resizing the window
  - dark-mode title bar colours
- **macOS:** not testable by either side right now. The code must compile there: guard everything Windows-specific with `#ifdef _WIN32`. Nothing macOS-specific is added.

## Calls made by Claude (owner to check)

- Toolbar labels "Run" and "Pause" go on whichever play-pair button starts or stops the simulation. The pair itself keeps today's behaviour.
- The simulation view's maximize button moves to the right end of the toolbar, because its title bar is hidden.
- PROTO instances in the scene tree show their base type's category icon. There is no separate PROTO icon in the Fluent layout.
- The Fluent Light theme gets light Windows caption colours.
- **Sub-pages:**
  - The dialog footer band and the accent on the default button come from one shared helper; no dialog is re-laid out.
  - Wizards switch to ModernStyle with a shared step indicator.
  - The robot windows learn the theme through a URL parameter and share one `fluent.css`.
  - The 19 project robot windows get the shared Fluent styles but keep their layouts.

## Left to the builder

- The exact Fluent glyph for each of the 52 icon names, and the pixel size of the rendered PNGs. Pick what looks sharp on HiDPI; today's icons are 512 px.
- Whether the 3D view gets a rounded mask (section 4).
- The QSS structure, as long as existing selectors stay covered and the old themes are untouched.
- Where the shared `isFluentLayout()` check lives.
- How the node categories are worked out with the existing `WbNodeUtilities` helpers.

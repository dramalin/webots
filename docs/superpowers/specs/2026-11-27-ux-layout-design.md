# Main-window layout (Fluent themes) — design

Date: 2026-11-27 · Branch: `ux-layout` from `main-dev` (personal fork, not for upstream)

## Intent

The Fluent restyle (`2026-11-27-fluent-gui-design.md`) changed how the main window looks but kept its layout. A review of the main window at 1400×900, in English and Traditional Chinese, found that the layout itself gets in the way. The owner chose layout **B, "scene tree, 3D view, inspector"**, from `2026-11-27-ux-layout-mockup.html` next to this document. The screenshots the review used are in `ux-layout/`.

## Review findings this design fixes

1. The 3D view gets 15% of the window (540×350 px). The console below it is empty and takes 45% of the height.
2. Selecting a node shrinks the scene tree to one visible row. The node editor tabs are cut off, and both parts get horizontal scrollbars.
3. Fields are edited one at a time: expand the node, find the field, edit it in the box under the tree.
4. The text editor is always docked at the top right, and its title is a truncated absolute path.
5. The nine buttons on the right of the toolbar have no text and no grouping.
6. The clock reads `0:00:00:000 - 0.00x`.
7. There are eight top-level menus: Overlays is top-level for a niche feature, Build only matters while coding, and Tools holds three items.
8. zh_TW: the CJK text in menus, toolbar labels and the status bar is drawn in a heavy face next to regular Latin text.
9. zh_TW: the node pane tabs (`Node`, `Mass`, `Position`, `Velocity`, from a static `QStringList` in `WbNodePane.cpp:28`) and "DEF:" are not translated.

## Decisions made by the owner

- Layout **B**.
- **Six menus**: File, Edit, View, Simulation, Tools, Help. Overlays moves into View, and Build into Tools. Nothing is removed.
- **Only the Fluent themes remain** (owner, later the same day). Classic, Dusk and Night are removed (§9). The new layout is the only layout.

## Anti-goals (a failure even if it looks right)

- A user whose saved theme was Classic, Dusk or Night gets a broken or unstyled window instead of a Fluent theme.
- A field can no longer be edited, or an edit stops being undoable, or stops reaching the simulation the way it does today.
- A saved perspective from `main-dev` (Fluent or classic) breaks the window: missing docks, a dock off-screen, or a crash.
- Text is truncated or wraps one character per line in zh_TW at 1400×900.

## Design

### 1. Window structure

```
┌ menu bar (6 menus) ─────────────────────────────────────────────┐
├ toolbar: files · add node │ transport · clock │ View▾ Capture▾ 🔊 ⤢┤
├──────────┬───────────────────────────────────┬──────────────────┤
│ scene    │ 3D view                            │ inspector        │
│ tree     │                                    │ (dock, right,    │
│ (filter) ├───────────────────────────────────┤  full height)    │
│          │ bottom panel: Console │ e-puck.c … │                  │
└──────────┴───────────────────────────────────┴──────────────────┘
```

- The scene tree stays inside `WbSimulationView`'s `mSplitter`, as today. The field editor pane under it is removed in the Fluent layout, so the tree gets the full height.
- **Inspector:** a new dock, `WbNodeInspector`, added to `Qt::RightDockWidgetArea`. `setCorner(Qt::TopRightCorner/BottomRightCorner, Qt::RightDockWidgetArea)` makes it full height. Default width 400 px.
- **Bottom panel:** the text editor dock moves to `Qt::BottomDockWidgetArea` and is tabified with the consoles. The console tab is in front by default. Opening a file in the text editor (from the inspector, the tree context menu or File > Open) raises the editor tab. Default height about 220 px.
- **The mockup shows a "Build output" tab.** Build output already goes to the console, so there is no third tab.
- Docks keep their float, close, restore and resize behaviour.
- The default sizes give the 3D view about half the window width and about a third of its area at 1400×900 (today: 15% of the area). Half the area is out of reach with the tree, a 400 px inspector and a 220 px bottom panel all showing.

### 2. Saved layouts

`QMainWindow::saveState()`/`restoreState()` and `WbPerspective` store the dock arrangement per world.

- The Fluent layout saves and restores with its own state version (`saveState(cFluentLayoutVersion)` and `restoreState(state, cFluentLayoutVersion)`).
- An older perspective, from the classic layout or from the current Fluent layout, fails that version check. The window then keeps the factory Fluent layout described above.
- Device and robot-window perspectives (`device->restorePerspective`) and the simulation view's own state are unaffected.
- Tools > Restore Layout restores the factory Fluent layout.

### 3. Inspector (`scene_tree/WbNodeInspector`)

The inspector shows the node selected in the scene tree or the 3D view.

**Header:**
- the node's name or model name as the title (`WbNode::fullName()` or the same text the tree uses)
- its base type, and "PROTO" plus the PROTO's project path when it is a PROTO instance, in secondary text
- the DEF line edit and the "Print EXTERNPROTO" button from `WbNodeEditor`

**Sections:** each one has a header button that collapses or expands it. The collapsed state is remembered per section in `WbPreferences`.

1. **Position** – only for nodes that have them: `translation`, `rotation` and `scale` with the existing vector/rotation editors.
2. **Fields** – every other field of the node, in declaration order, one row each: field name as the label, the existing per-type value editor as the control.
   - Single-value fields (`SFBool`, `SFInt32`, `SFFloat`, `SFVec2f`, `SFVec3f`, `SFRotation`, `SFColor`, `SFString`) are edited in place.
   - `SFNode` and `MF*` fields show a summary ("Solid", "3 items", "empty") and a button that selects that field in the scene tree. They keep being edited there.
   - Fields that are hidden or not editable today stay so.
   - `controller` and `window` keep their "Edit"/"Select" behaviour from the current string editor.
3. **Live values** – the existing `WbPositionViewer`, `WbVelocityViewer` and `WbPhysicsViewer`, shown only when the node has them, as the `WbNodePane` tabs decide today.

**Footer buttons:** "Robot window" and "Open controller" for robots, wired to the existing `SHOW_ROBOT_WINDOW` and `EDIT_CONTROLLER` actions.

**Behaviour:**
- The per-type value editors are the existing `WbValueEditor` subclasses, one instance per row. They are bound with `edit(node, field, index)`. Applying a value goes through the same path `WbFieldEditor` uses today, so undo, `valueChanged` and the dictionary update behave the same.
- When a field changes from the simulation, a supervisor or undo, its row refreshes, using the same `WbGuiRefreshOracle` throttling as the tree.
- Selecting a field item in the tree selects the node that owns it and scrolls to and highlights its row.
- When nothing is selected, the inspector shows "Select a node in the scene tree or the 3D view to see its fields." in secondary text.
- Many rows can be expensive for large PROTOs, so the rows are built when the selection changes, never on every refresh.

### 4. Scene tree (Fluent only)

- **Filter box** above the tree, with the placeholder "Filter nodes". It keeps nodes whose model name, DEF name or `name` field contains the text, case-insensitive, plus their ancestors. Matching rows are expanded. Clearing the box restores the previous expansion.
- **Single-value fields are hidden from the tree by default.**
  - `SFNode` and `MFNode` fields stay, because they carry the tree's structure (`children`, `boundingObject`, `physics`).
  - A "Show all fields" check action in the tree's context menu brings the single-value fields back. It is remembered in `WbPreferences`.
- The field editor pane under the tree (`editorPane`) is not created in the Fluent layout; the inspector replaces it.
- The tree's existing `EDIT_FIELD` action and double-click on a field focus that field's row in the inspector.

### 5. Toolbar (Fluent only, `createFluentToolBar`)

| Group | Contents |
|---|---|
| left | scene-tree toggle · **Open** · **Save** · **Reload** · separator · **Add node** (unchanged) |
| centre | transport segment (unchanged), then the clock |
| right | **View ▾** · **Capture ▾** · mute button and volume slider · maximize 3D view |

- **View ▾** (eye icon, text "View") holds:
  - Rendering
  - Restore viewpoint
  - the Change View items (East … Bottom)
  - Perspective / Orthographic
  - Plain / Wireframe
  - the Optional Rendering submenu
- **Capture ▾** (camera icon, text "Capture") holds Take screenshot, Make movie / Stop movie, and Share (`ANIMATION`).
- While a movie is recording, the Capture button shows a red recording dot and its tooltip says "Recording a movie". Recording state must stay visible without opening the menu.
- The volume slider shrinks to 72 px.
- The existing compact mode (`setFluentToolBarCompact`) still drops labels when the window is narrow, now including View and Capture.

### 6. Clock (Fluent only, `WbSimulationStateIndicator`)

- Time: `HH:MM:SS.mmm`, for example `00:00:12.480`. Speed: `×1.02`.
- The two are separate labels: time in 600 weight with tabular figures, speed in secondary text. There is no dash.

### 7. Menus (Fluent only)

- The menu bar shows File, Edit, View, Simulation, Tools, Help.
- **Overlays** becomes a submenu of View, placed after Optional Rendering, with the same dynamic per-robot contents (`mOverlayMenu`).
- **Build** becomes a submenu of Tools, first in the menu, with the same five actions. The text editor's own toolbar keeps its build buttons.
- Every shortcut keeps working; mnemonics are rechecked so that no two items in a menu share one.

### 8. zh_TW

- **CJK weight:** find why CJK text in menus, toolbar labels and the status bar is drawn heavy while Latin text is regular. Then fix it in the Fluent stylesheets or the platform stylesheet by naming a regular-weight CJK family per platform: Noto Sans CJK TC on Linux, Microsoft JhengHei UI on Windows, PingFang TC on macOS.
  - The check is a zh_TW screenshot in which the CJK stroke weight matches the Latin text next to it.
- **Translate:**
  - the node pane tab names (wrap them in `QT_TR_NOOP` or `tr()` at use)
  - "DEF:"
  - every string this design adds
  - Use the glossary in `docs/superpowers/handoff-2026-11-27.md`. New terms:

  | English | zh_TW |
  |---|---|
  | Inspector | 屬性面板 |
  | Filter nodes | 篩選節點 |
  | Show all fields | 顯示所有欄位 |
  | Live values | 即時數值 |
  | Capture | 擷取 |
  | Recording a movie | 正在錄製影片 |

- **Width check:** every new button, tab and menu label fits without wrapping in zh_TW at 1400×900. CJK labels in buttons get `white-space`-equivalent behaviour: no word wrap, with an elided tooltip fallback.

### 9. Remove the Classic, Dusk and Night themes

- Delete `resources/webots_classic.qss`, `webots_dusk.qss` and `webots_night.qss`, and their preview images `resources/images/themes/{classic,dusk,night}.png`.
- **Saved preferences:** at startup, a saved `General/theme` that is not a Fluent theme is replaced. `webots_classic.qss` becomes `webots_fluent_light.qss`; anything else becomes `webots_fluent_dark.qss`. The new value is written back.
- **First-run dialog** (`WbNewVersionDialog`): offers only Fluent Dark and Fluent Light.
- **Preferences dialog:** lists only the two Fluent themes (it lists `resources/*.qss` with a `theme-name` header, so deleting the files does this). Remove the old-theme-only branches, such as `WbPreferencesDialog.cpp:370`.
- **Dead code:** the classic layout becomes unreachable.
  - Remove the classic branches, for example `createToolBar()` and the classic menu bar.
  - Remove the `qproperty-layoutStyle` switch.
  - Make `WbFluentStyle::isEnabled()` always true, or remove it if every caller then reduces to the Fluent path.
  - Keep `WbFluentStyle::isDark()`.
- **Icons:**
  - Delete `resources/icons/light` and `resources/icons/dark` unless something other than the removed themes loads them.
  - `resources/projects/libraries/qt_utils/core/MainApplication.cpp` uses `icons/dark` for the Qt robot windows. Point it at the Fluent icon folder that has the same file names, or keep only the files it needs.
- **Elsewhere:**
  - Update `scripts/packaging/files_core.txt`.
  - Update `tests/sources/test_fluent_*.py`, which use `webots_night.qss` as the selector baseline.
  - Update the theme mentions in `docs/guide/installation-procedure.md` and `docs/guide/tutorial-1-your-first-simulation-in-webots.md`. Changelogs stay as they are.

## Verification

- **Build:** `make -j$(nproc)` with no new warnings.
- **Screenshots:** 1400×900 under Xvfb, using the recipe in the handoff note, on the e-puck world with E-puck selected:
  - **Fluent Dark and Fluent Light, in en and zh_TW:** check them against the mockup. The 3D view must take about half the window width and at least 30% of its area, and the tree must keep its height when a node is selected.
  - **A profile whose saved theme is `webots_night.qss`, and one with `webots_classic.qss`:** Webots starts in Fluent Dark and Fluent Light respectively.
- **Behaviour:**
  - Edit a float, a vector, a rotation, a bool, a string and a colour from the inspector. Each change must reach the 3D view, undo with Ctrl+Z, and survive a save and reload.
  - Move the robot in the 3D view and watch its translation row update.
  - Select a field in the tree and check that the inspector scrolls to it.
  - Use the filter box.
  - Open the controller and check that the editor tab comes forward.
  - Record a movie and check the recording dot.
  - Load a world whose `.wbproj` was saved by `main-dev` and check that the Fluent factory layout appears.
- **Source checks:** `test_clang_format` (clang-format 14 with `dependencies/.clang-format-9`), `test_cppcheck`, `test_license`, `test_line_ending`.
- **Simulation tests:** `tests/test_suite.py -g api` and `-g rendering` with Fluent Dark. The failures must match `main-dev`.

## Calls made by Claude (owner to check)

- The bottom panel spans the scene tree and the 3D view, not the inspector, which stays full height. The mockup showed it under the 3D view only, but the tree lives inside the simulation view and can't stand beside a bottom dock.
- No "Build output" tab: build output already goes to the console.
- Only single-value fields leave the tree. `SFNode` and `MFNode` fields stay, because hiding them would hide the children too.
- `SFNode` and `MF*` fields are not edited in the inspector; it shows a summary and selects them in the tree.
- Rendering moves into View ▾, so turning rendering off takes one more click.
- An old saved layout is ignored in the Fluent layout rather than converted.
- Old saved themes are migrated: Classic to Fluent Light, Dusk and Night to Fluent Dark.
- Removing the old themes happens last, after the layout work, so that the classic code paths can be deleted in one pass.

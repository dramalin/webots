# Fluent GUI — Windows test checklist

The Windows custom title bar and Mica (Task 8) can't be built or run on the Linux development machine.
The Win32 code was only syntax-checked there with MinGW. Run these checks on Windows 11 and on Windows 10,
with the Fluent Dark theme unless a step says otherwise.

Code to look at when a check fails:

- `WbMainWindow::nativeEvent`, `installFluentWindowFrame` and `changeEvent` in `src/webots/gui/WbMainWindow.cpp`
- `src/webots/gui/WbFluentTitleBar.cpp`

How the frame works:

- `WM_NCCALCSIZE` keeps the default left, right and bottom frame and only removes the caption.
  This follows the Windows Terminal approach. Qt 6.5 works out its frame margins from the window rectangle minus the client rectangle, and it assumes a native side and bottom frame. Removing the whole frame would make Qt's client geometry wrong.
- `WM_NCHITTEST` gives these results:
  - left, right and bottom edges: the default result
  - the top resize band: `HTTOP`
  - the maximize button: `HTMAXBUTTON`
  - the empty title area: `HTCAPTION`
  - everything else: `HTCLIENT`

## 1. Spike first: Mica behind a transparent window

The build only asks DWM for Mica (`DWMWA_SYSTEMBACKDROP_TYPE` = `DWMSBT_MAINWINDOW`, from build 22621). It still paints the solid theme background, so Mica isn't visible yet.

To try the full effect:

1. Add `setAttribute(Qt::WA_TranslucentBackground);` at the start of `WbMainWindow::installFluentWindowFrame()`.
2. In `resources/webots_fluent_dark.qss`, set these two backgrounds to `transparent`:
   - the `WbMainWindow, WbSimulationView, QMenuBar, QStatusBar` rule
   - the `QWidget#fluentToolBarArea` rule

   The cards stay opaque.
3. Check that the title bar, the toolbar strip and the gaps between cards show Mica.
4. Check that the 3D view renders without flicker or black frames:
   - while the simulation runs
   - while you move the window
   - while you resize it from every edge
   - while you maximize and restore it

If the 3D view breaks, keep the solid background and drop step 1. That outcome is acceptable.

Before concluding the spike failed, try two variants (neither could be checked on Linux):

- call `setAttribute(Qt::WA_TranslucentBackground)` in the `WbMainWindow` constructor, before the first `winId()` call (which `WbGuiApplication::setWindowsDarkMode` makes), instead of in `installFluentWindowFrame()`
- extend the DWM frame over the whole client area: margins `{-1, -1, -1, -1}` instead of `{0, 0, 1, 0}`

## 2. Snap

- Drag the title bar to the screen edges and corners: Aero Snap works.
- Hover the maximize button (Windows 11): the Snap Layouts flyout appears.
- Win+arrow keys snap and maximize the window.

## 3. Resize

- Resize from all four edges and all four corners.
- The top edge resizes from the thin band above the title bar.
- The cursor shape matches the edge.

## 4. Maximize and restore

- Maximize and restore with the caption button, with Win+Up and Win+Down, and by double-clicking the title area.
- When maximized:
  - no content is cut off at any screen edge
  - the caption buttons reach the top-right corner
  - the toolbar is fully visible
- The maximize button glyph switches between maximize and restore.
- Restart Webots maximized and not maximized. The window geometry is the same as at the last close, with no drift of a few pixels per restart.
- Known gap: the maximize button doesn't show a hover highlight, because Windows sends it non-client mouse messages while it reports `HTMAXBUTTON`.

## 5. Double-click the empty title area

The window maximizes, and restores on a second double-click.

## 6. System menu

- Alt+Space opens the system menu at the top-left of the window.
- Right-clicking the empty title area opens it too.
- Its Move, Size, Minimize, Maximize and Close items work.

## 7. Drag

Drag the window from:

- the empty title area
- the app icon
- the space between the menus and the caption buttons

Dragging from a menu title or a caption button must not move the window.

## 8. Menus and caption buttons

- Every menu opens from the title bar, by mouse and with Alt+letter.
- The menus open right under their titles: popups are not offset.
- Minimize and close work. Close turns red on hover.
- Close asks to save a modified world, like the native close button.

## 9. Windows 10 fallback

- No Mica: the window keeps the solid theme background, with the same layout.
- The caption buttons show the text glyphs `–`, `□` and `✕` if the Segoe Fluent Icons font is missing.
- Check that the top edge has no white or coloured line.

## 10. Fluent Light

- The caption colours and the title bar are light.
- Windows dark mode is not applied.
- Repeat checks 2, 4 and 8 once.

## 11. Other Fluent checks on Windows

- Full screen (Ctrl+Shift+F, then Esc) hides and restores the title bar and the toolbar strip.
- Moving the window between monitors with different scaling keeps these working:
  - hit-testing: the maximize button, the drag area and the top resize band
  - the frame
- On Windows the cards touch the left and right window edges.
  The 8 px side gaps of the Linux and macOS layout are left out, because `QMainWindow` contents margins would also inset the title bar.
- Under Fluent Dark, dialogs, wizards and message boxes (Preferences, New world wizard, Save changes prompt) have the dark caption; under Fluent Light their caption stays light.
- Switching to Night, Dusk or Classic (restart) brings back the native title bar with no Fluent frame.
- 3D view rounded corners: `WbSimulationView::updateView3DMask()` sets a rounded `QWindow::setMask` on the native 3D window. It was only checked on Linux (X11, software OpenGL): it renders, takes mouse clicks and is cleared in full screen.
  - On Windows, check that rendering, mouse input (rotate, select, drag) and resizing still work.
  - If they don't, remove `updateView3DMask()` and its two callers: the corners stay square.
  - Not tested on macOS.

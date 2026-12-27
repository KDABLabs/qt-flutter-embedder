# Plan

Features are tracked in [TRACEABILITY.md](TRACEABILITY.md).

## Bugs

- [x] Closing any window shuts down the whole engine, including in multi-window mode (`FlutterWindow::closeEvent`)
- [x] Closed windows are never removed: no `FlutterEngineRemoveView`, they stay in `Embedder::m_windows`
- [x] `Embedder` destructor doesn't shut down the engine
- [x] Pointer timestamps don't use the engine clock (`FlutterEngineGetCurrentTime`)
- [x] Key events send Qt key codes and native scan codes instead of Flutter logical and physical keys, and milliseconds instead of microseconds. The framework never dispatched them either, as it waits for the legacy `flutter/keyevent` message
- [x] Every mouse button is sent as a plain press, so a right click acts as a left click, and pressing two at once aborts the debug engine
- [x] `download_engine.sh` only finds the 30 newest releases
- [x] Only the first `Embedder` in a process renders, as the window ids are global
- [x] Images have the wrong colors with the resource context, the GL contexts don't share textures
- [x] `QApplication::quit()` doesn't work with several windows open: closing one that isn't the last is refused, which cancels the quit
- [x] `quit()` in a `QGuiApplication` with `quitOnLastWindowClosed` off closes the window but leaves the process running, as the close waits for the app's reply
- [x] `QApplication::quit()` doesn't ask the app, so it can't veto it
- [x] An embedded view takes the focus from the widgets around it when it starts, or whenever Flutter requests focus
- [x] `mainWindow()` reads `m_windows` in the raster thread without the mutex
- [ ] The debug engine aborts if the mouse enters and leaves the window before `runFlutter()`
- [ ] A key can stay pressed in Flutter if its secondary window closes meanwhile (not reproduced)
- [x] The pointer tests depend on the evaluation order of arguments, GCC swaps x and y (`ButtonApp::run`)
- [x] Mouse events overtake keys that wait for the reply to the previous one, so a quick Ctrl+Shift click can arrive as a Shift click, and what was typed right before clicking another text field goes there
- [x] Closing a window while Flutter is busy can crash, then or in a later frame that only updates a texture: the engine still draws the view after removing it
- [x] Engine tasks can run up to 1 ms too early, or 5% if they're due in 2 seconds or more. The engine aborts if it's a frame's
- [x] Closing the last window while a platform channel handler runs an event loop, for example for a dialog, shuts down the engine from one of its own tasks
- [x] Replying to a platform message after the `Embedder` is destroyed uses freed memory. Replying from another thread during the shutdown can too
- [ ] Destroying the `Embedder` in a platform channel handler or reply uses freed memory (`Embedder::runTask`)

# issues

- The offscreen QPA can't run Flutter: it creates GLX contexts. The engine segfaults in
  `GrGLExtensions::init`, and `Embedder::dumpGLInfo` asserts on the missing EGL display.
  The tests use Xvfb with `xcb_egl`.
- Impeller renders nothing in multi-window mode: the engine doesn't implement
  `kFlutterOpenGLTargetTypeSurface` backing stores for it
  ([flutter#151670](https://github.com/flutter/flutter/issues/151670)). It does support
  `kFlutterOpenGLTargetTypeFramebuffer`, so we could render to an FBO and blit it to the window.
- The engine can draw a view after calling `remove_view_callback`, which should be the last use: if two
  frames are queued, `Rasterizer::Draw` posts the task for the second one after the task that removes the
  view. The view is then drawn again whenever only a texture changes (`Rasterizer::DrawLastLayerTrees`).
- With merged threads the engine doesn't run Dart's microtasks after `FlutterEngineSendViewFocusEvent`, only after
  its next task: `Shell::OnPlatformViewSendViewFocusEvent` uses `RunNowOrPostTask` instead of `RunNowAndFlushMessages`.
  Keys typed meanwhile would go to the previous view, so `Embedder::runMicrotasks()` posts a task.
- If C++ called by a click moves the focus to another widget before X11 has given it to Flutter's window, Flutter's
  window takes it back. Any `QWindow` in a `QWidget::createWindowContainer()` does the same.
- `encodable_value.h` doesn't compile as C++20 with GCC 15: `EncodableValue` only has `operator<=>`, so its other
  comparisons use `std::variant`'s, whose constraints recurse. `EncodableValueWorkaround.h` declares them before it.

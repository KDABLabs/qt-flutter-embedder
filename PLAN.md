# Plan

Features are tracked in [TRACEABILITY.md](TRACEABILITY.md).

## Bugs

- [x] Closing any window shuts down the whole engine, including in multi-window mode (`FlutterWindow::closeEvent`)
- [x] Closed windows are never removed: no `FlutterEngineRemoveView`, they stay in `Embedder::m_windows`
- [ ] `Embedder` destructor doesn't shut down the engine
- [x] Pointer timestamps don't use the engine clock (`FlutterEngineGetCurrentTime`)
- [ ] Key events send Qt key codes and native scan codes instead of Flutter logical and physical keys, and milliseconds instead of microseconds
- [ ] Double clicks send Flutter a release without its press (`FlutterWindow::mouseDoubleClickEvent` is empty)
- [ ] Every mouse button is sent as a plain press, so a right click acts as a left click
- [ ] `download_engine.sh` only finds the 30 newest releases

# issues

- The offscreen QPA can't run Flutter: it creates GLX contexts. The engine segfaults in
  `GrGLExtensions::init`, and `Embedder::dumpGLInfo` asserts on the missing EGL display.
  The tests use Xvfb with `xcb_egl`.

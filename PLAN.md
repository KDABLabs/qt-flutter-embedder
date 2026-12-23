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

# issues

- The offscreen QPA can't run Flutter: it creates GLX contexts. The engine segfaults in
  `GrGLExtensions::init`, and `Embedder::dumpGLInfo` asserts on the missing EGL display.
  The tests use Xvfb with `xcb_egl`.
- Impeller renders nothing in multi-window mode: the engine doesn't implement
  `kFlutterOpenGLTargetTypeSurface` backing stores for it
  ([flutter#151670](https://github.com/flutter/flutter/issues/151670)). It does support
  `kFlutterOpenGLTargetTypeFramebuffer`, so we could render to an FBO and blit it to the window.

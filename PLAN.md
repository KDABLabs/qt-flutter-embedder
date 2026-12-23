# Plan

## Bugs

- [x] Closing any window shuts down the whole engine, including in multi-window mode (`FlutterWindow::closeEvent`)
- [x] Closed windows are never removed: no `FlutterEngineRemoveView`, they stay in `Embedder::m_windows`
- [ ] `Embedder` destructor doesn't shut down the engine
- [ ] Pointer timestamps don't use the engine clock (`FlutterEngineGetCurrentTime`)
- [ ] Key events send Qt key codes and native scan codes instead of Flutter logical and physical keys, and milliseconds instead of microseconds

## Input

- [ ] Mouse hover and drag
- [ ] Right, middle, back and forward buttons
- [ ] Scroll wheel and trackpad
- [ ] Pointer enter and leave
- [ ] Touch and stylus
- [ ] Keyboard
- [ ] Text input and IME (`flutter/textinput`)
- [ ] Window focus (`FlutterEngineSendViewFocusEvent`)

## Desktop integration

- [ ] Clipboard, app title and app exit (`flutter/platform`)
- [ ] Mouse cursor shapes (`flutter/mousecursor`)
- [ ] App lifecycle (`flutter/lifecycle`)
- [ ] Dark mode and text scale (`flutter/settings`)
- [ ] Locales (`FlutterEngineUpdateLocales`)
- [ ] Accessibility: semantics tree to `QAccessible`

## Rendering

- [ ] Vsync (`vsync_callback`)
- [ ] Display info and refresh rate (`FlutterEngineNotifyDisplayUpdate`)
- [ ] Update metrics when only the device pixel ratio changes
- [ ] Resource context by default, not only with `--textureGLContext`
- [ ] External textures (registrar functions are stubs)
- [ ] Impeller without crashes
- [ ] Vulkan
- [ ] Metal
- [ ] Direct3D

## Embedding in Qt apps

- [ ] QWidget integration
- [ ] QtQuick integration
- [ ] Plugin registration
- [ ] Platform views
- [ ] C++ to Dart platform channels: verify and document
- [ ] Install rules and a public CMake target

## Platforms

- [ ] Windows
- [ ] macOS
- [ ] Flutter CLI tool extension, for `flutter run` and `flutter build` ([flutter#25377](https://github.com/flutter/flutter/issues/25377))

## Tests and CI

- [ ] Run ctest in CI
- [x] Multi-window
- [ ] GLES
- [ ] Keyboard
- [ ] Rendered pixels
- [ ] AOT (`rel` preset)
- [ ] `download_engine.sh` only finds the 30 newest releases

# issues

- The offscreen QPA can't run Flutter: it creates GLX contexts. The engine segfaults in
  `GrGLExtensions::init`, and `Embedder::dumpGLInfo` asserts on the missing EGL display.
  The tests use Xvfb with `xcb_egl`.

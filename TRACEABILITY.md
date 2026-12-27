# Traceability

Every test function carries a `// <ID>` comment per feature it's meant to verify. INFRA-008 checks that the tags and the Tests column agree.

Status is `done`, `partial` or `todo`. A `done` feature with `-` under Tests is implemented but has no automated test.

## Windows and views

| ID | Feature | Status | Notes | Tests |
|---|---|---|---|---|
| WIN-001 | The app runs in the main window | done | - | `tests/tst_buttonclick.cpp` |
| WIN-002 | Window resizes reach Flutter | done | - | `tests/tst_buttonclick.cpp`, `tests/tst_threading.cpp` |
| WIN-003 | Open secondary windows (multi-window) | done | - | `tests/tst_closewindow.cpp` |
| WIN-004 | Closing a window leaves the others running | done | - | `tests/tst_closewindow.cpp` |
| WIN-005 | Closing the last window shuts down the engine | done | The app can veto it, see DESK-001 | `tests/tst_closewindow.cpp`, `tests/tst_platform.cpp` |
| WIN-006 | HiDPI | done | - | `tests/tst_buttonclick.cpp` |
| WIN-007 | Metrics update when only the device pixel ratio changes | done | - | `tests/tst_buttonclick.cpp` |
| WIN-008 | Window focus | done | - | `tests/tst_viewfocus.cpp`, `tests/tst_widget.cpp`, `tests/tst_quick.cpp` |

## Input

| ID | Feature | Status | Notes | Tests |
|---|---|---|---|---|
| INPUT-001 | Left mouse click | done | - | `tests/tst_buttonclick.cpp`, `tests/tst_pointer.cpp`, `tests/tst_textinput.cpp` |
| INPUT-002 | Mouse hover and drag | done | - | `tests/tst_pointer.cpp` |
| INPUT-003 | Right, middle, back and forward buttons | done | - | `tests/tst_buttonclick.cpp` |
| INPUT-004 | Scroll wheel and trackpad, with pinch and rotation | done | On X11 trackpads scroll like a wheel, as Qt has no phases there. Not tested with a real trackpad | `tests/tst_pointer.cpp` |
| INPUT-005 | Pointer enter and leave | done | - | `tests/tst_pointer.cpp` |
| INPUT-006 | Touch and stylus | todo | - | - |
| INPUT-007 | Keyboard | done | Only has key tables for Linux | `tests/tst_keyboard.cpp`, `tests/tst_pointer.cpp`, `tests/tst_viewfocus.cpp`, `tests/check_key_mapping.py` |
| INPUT-008 | Text input and IME (`flutter/textinput`) | done | Real input methods are INPUT-012 to INPUT-014 | `tests/tst_textinput.cpp` |
| INPUT-009 | Double click | done | - | `tests/tst_buttonclick.cpp` |
| INPUT-010 | Pointer timestamps use the engine clock | done | `FlutterEngineGetCurrentTime` | `tests/tst_buttonclick.cpp` |
| INPUT-011 | Keys the app did not handle go back to Qt | done | They go to the parent window. Qt shortcuts come before Flutter, except for the editing ones in text fields | `tests/tst_widget.cpp`, `tests/tst_quick.cpp` |
| INPUT-012 | Chinese, Japanese and Korean input with IBus | todo | Only tested with simulated input method events. Check the candidate window position too | - |
| INPUT-013 | Chinese, Japanese and Korean input with Fcitx 5 | todo | Needs its Qt plugin | - |
| INPUT-014 | Keyboard and input methods on Wayland | todo | Only tested on X11 | - |
| INPUT-015 | Autofill | todo | `TextInput.requestAutofill` | - |

## Rendering

| ID | Feature | Status | Notes | Tests |
|---|---|---|---|---|
| RENDER-001 | Surface format: requested API, alpha and stencil sizes | done | - | `tests/tst_surfaceformat.cpp` |
| RENDER-002 | OpenGL ES | done | - | `tests/tst_image.cpp` |
| RENDER-003 | OpenGL | done | The README asks for a patched engine, but the prebuilt one runs on Mesa llvmpipe, GL 4.6 | `tests/tst_image.cpp` |
| RENDER-004 | Resource context for texture uploads | done | - | `tests/tst_image.cpp` |
| RENDER-005 | Vsync | todo | `vsync_callback` | - |
| RENDER-006 | Display info and refresh rate | todo | `FlutterEngineNotifyDisplayUpdate` | - |
| RENDER-007 | External textures | done | `ExternalTexture`, for images and GL textures. `flutter::TextureRegistrar` only does pixel buffers, its GPU surfaces are Windows only | `tests/tst_texture.cpp` |
| RENDER-008 | Impeller | partial | Nothing renders in multi-window mode, except with `FlutterItem` ([flutter#151670](https://github.com/flutter/flutter/issues/151670)) | `tests/tst_image.cpp` |
| RENDER-009 | Vulkan | todo | - | - |
| RENDER-010 | Metal | todo | - | - |
| RENDER-011 | Direct3D | todo | - | - |

## Desktop integration

| ID | Feature | Status | Notes | Tests |
|---|---|---|---|---|
| DESK-001 | Clipboard, app title and app exit (`flutter/platform`) | done | The title goes to the main window, as Flutter doesn't say which view it's for. `QCoreApplication::quit()` waits for the app, which can veto it, unless no window is visible. `exit()` and closing the window around a `FlutterWidget` don't ask | `tests/tst_platform.cpp`, `tests/tst_quit.cpp`, `tests/tst_widget.cpp` |
| DESK-002 | Mouse cursor shapes (`flutter/mousecursor`) | done | Qt has no zoom, context menu or disappearing cursors, they show the arrow | `tests/tst_pointer.cpp` |
| DESK-003 | App lifecycle (`flutter/lifecycle`) | done | Resumed, inactive and hidden. Wayland doesn't tell when a window is minimized | `tests/tst_lifecycle.cpp` |
| DESK-004 | Dark mode and text scale (`flutter/settings`) | todo | - | - |
| DESK-005 | Locales | todo | `FlutterEngineUpdateLocales` | - |
| DESK-006 | Accessibility: semantics tree to `QAccessible` | todo | - | - |
| DESK-007 | System sounds (`SystemSound.play` in `flutter/platform`) | done | Only the alert, like Flutter's other desktop embedders | `tests/tst_platform.cpp` |

## Embedding API

| ID | Feature | Status | Notes | Tests |
|---|---|---|---|---|
| API-001 | Platform channels, Dart calling C++ | done | - | `tests/tst_buttonclick.cpp`, `tests/tst_threading.cpp`, `tests/tst_channels.cpp` |
| API-002 | Platform channels, C++ calling Dart | done | Method and event channels | `tests/tst_channels.cpp` |
| API-003 | Plugin registration | todo | - | - |
| API-004 | Platform views | todo | - | - |
| API-005 | QWidget integration | done | `FlutterWidget`. Tab only leaves Flutter in routes using `TraversalEdgeBehavior.leaveFlutterView`. Flutter can't take the focus from other widgets, call `setFocus()` on the `FlutterWidget` for that. Only tested on X11 | `tests/tst_widget.cpp` |
| API-006 | QtQuick integration | partial | `FlutterItem`, needs OpenGL. Costs one texture copy per frame. Missing: pinch and rotate gestures, touch other than as a mouse, drag and drop. Only tested on X11 | `tests/tst_quick.cpp` |
| API-007 | Install rules and a public CMake target | done | `find_package(QtFlutterEmbedder)`. Not usable through `add_subdirectory()` | `tests/test_install.sh` |
| API-008 | Destroying `Embedder` shuts down the engine | done | - | `tests/tst_shutdown.cpp` |
| API-009 | Several `Embedder`s in one process | done | - | `tests/tst_shutdown.cpp` |
| API-010 | Dart finds the native window of a view | done | `QtEmbedderMapToNativeWindow()`, called through `dart:ffi` | `tests/tst_nativewindow.cpp` |
| API-011 | Dart runs in Qt's main thread, or in its own | done | `Feature::SeparateUiThread` for its own. Some suites run with both | `tests/tst_threading.cpp`, `tests/tst_shutdown.cpp` |

## Build, platforms and CI

| ID | Feature | Status | Notes | Tests |
|---|---|---|---|---|
| INFRA-001 | Linux, JIT | done | - | `tests/tst_buttonclick.cpp` |
| INFRA-002 | Linux, AOT (`rel` preset) | done | CI builds it but never runs it | - |
| INFRA-003 | Windows | todo | - | - |
| INFRA-004 | macOS | todo | - | - |
| INFRA-005 | `flutter run` and `flutter build` through a CLI tool extension ([flutter#25377](https://github.com/flutter/flutter/issues/25377)) | todo | - | - |
| INFRA-006 | CI builds the `dev`, `dev-asan-gcc`, `dev-tsan` and `rel` presets | done | - | - |
| INFRA-007 | CI runs ctest, also with ASan, UBSan and TSan | done | Not with the `rel` preset | - |
| INFRA-008 | Test tags and this file agree | done | - | `tests/check_traceability.py` |
| INFRA-009 | Tests check rendered pixels | done | - | `tests/tst_image.cpp` |
| INFRA-010 | `download_engine.sh` finds any release, not just the newest ones | done | - | `tests/test_download_engine.sh` |
| INFRA-011 | Native assets (packages with a Dart build hook) | partial | `flutter build bundle --target-platform=linux-x64` builds them, but they're only found with `build/flutter_assets/native_assets/linux` in `LD_LIBRARY_PATH` | - |

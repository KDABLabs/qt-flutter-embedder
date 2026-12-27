# qt-flutter-embedder

Qt Flutter embedder for educational purposes and for playing with multi-window support.

Can be used to launch a 100% flutter app or to integrate flutter into an existing Qt app, in mixed mode.

## Already working

- Mouse
- Keyboard, text input and input methods (Linux)
- HDPI
- Multi-Window
- OpenGLES
- OpenGL (with a patched flutter engine)
- QWindow
- QWidget
- QtQuick
- External textures
- Platform channels

## To-do

- Plugin registration
- Vulkan / Metal / D3D

## Instructions

```bash
git submodule update --init
flutter prefetch --linux
cmake --preset=dev
cmake --build build-dev
./build_example.sh
./build-dev/qtembedder -m -e examples/default_counter_app
```

## Using it in your project

```bash
cmake --install build-dev --prefix /path/to/embedder
```

```cmake
find_package(QtFlutterEmbedder REQUIRED) # Add "COMPONENTS Quick" for QtQuick
target_link_libraries(myapp KDAB::QtFlutterEmbedder) # or KDAB::QtFlutterEmbedderQuick

# What your app needs to ship. The path of icudtl.dat is passed to Embedder::runFlutter()
install(IMPORTED_RUNTIME_ARTIFACTS KDAB::FlutterEngine)
install(FILES "${QtFlutterEmbedder_ICUDTL}" DESTINATION share/myapp)
```

```cpp
#include <QtFlutterEmbedder/Embedder.h>
#include <flutter/method_channel.h> // Flutter's C++ API, for platform channels
```

The `dev` preset installs the debug engine, and `rel` the one for `flutter build linux --release`. Use a different prefix for each.

Your app has to use the same Qt version as the embedder, which uses Qt's private API.

## Embedding in a QWidget UI

```cpp
Embedder embedder(Embedder::Feature::Embedded);
embedder.runFlutter(argc, argv, projectPath, icuPath);
mainWindow.setCentralWidget(new FlutterWidget(embedder.mainWindow()));
```

See the setup `main.cpp` does before creating the `Embedder`, and add `-w` to the command above to see it running.

By default Tab wraps around inside Flutter. To let it continue to the next QWidget, use `traversalEdgeBehavior: TraversalEdgeBehavior.leaveFlutterView` in your `MaterialPageRoute`.

## Embedding in a QtQuick UI

```cpp
QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
Embedder embedder(Embedder::Feature::Offscreen);
embedder.runFlutter(argc, argv, projectPath, icuPath);

FlutterItem::registerQmlType();
engine.setInitialProperties({ { "flutterView", QVariant::fromValue(&embedder.mainWindow()) } });
```

```qml
import KDAB.Flutter

FlutterItem {
    anchors.fill: parent
    flutterWindow: root.flutterView
}
```

Link to `KDAB::QtFlutterEmbedderQuick`. It needs the same setup as QWidget, and Tab works the same way. Add `-q` instead of `-w` to see it running.

Flutter is rendered to a texture, so the item can be overlapped, clipped, transformed or translucent.

## Platform channels

They work like in Flutter's C++ API for Windows, through `Embedder::binaryMessenger()`:

```cpp
#include <flutter/method_channel.h>
#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>

flutter::MethodChannel<> channel(embedder.binaryMessenger(), "myapp/files",
                                 &flutter::StandardMethodCodec::GetInstance());

// Dart calls C++
channel.SetMethodCallHandler([](const flutter::MethodCall<> &call, std::unique_ptr<flutter::MethodResult<>> result) {
    if (call.method_name() == "homePath")
        result->Success(flutter::EncodableValue(QDir::homePath().toStdString()));
    else
        result->NotImplemented();
});

// C++ calls Dart. The reply is optional.
channel.InvokeMethod("open", std::make_unique<flutter::EncodableValue>("notes.txt"),
                     std::make_unique<flutter::MethodResultFunctions<>>(
                         [](const flutter::EncodableValue *result) { qDebug() << "Opened"; },
                         [](const std::string &code, const std::string &message, const flutter::EncodableValue *details) {
                             qWarning() << message.c_str();
                         },
                         [] { qWarning() << "Dart has no such method"; }));
```

```dart
const channel = MethodChannel('myapp/files');
channel.setMethodCallHandler((call) async => switch (call.method) {
      'open' => openFile(call.arguments as String),
      _ => throw MissingPluginException(),
    });
final home = await channel.invokeMethod<String>('homePath');
```

- Only call Dart from Qt's main thread, event sinks included, and after `runFlutter()`
- Until Dart sets its handler only the last call waits for it, the previous ones get "not implemented". Use `channel.Resize()` to keep more.
- If the engine shuts down before Dart replies, none of the functions is called or destroyed
- Handlers stay after the channel is destroyed. If yours uses `this`, remove it in the destructor with `channel.SetMethodCallHandler(nullptr)`.
- Don't use channels or event sinks after the `Embedder` is destroyed. To destroy it from a handler or a reply, queue that with `Qt::QueuedConnection`.
- Use `flutter::EventChannel` to send Dart a stream of events

## Threads

Dart runs in Qt's main thread, like in Flutter's own embedders, so C++ called through `dart:ffi` can use Qt's UI classes directly. This also means that slow Dart code freezes Qt's UI, and slow Qt code freezes Flutter's.

Use `Embedder::Feature::SeparateUiThread` to give Dart its own thread.

## Showing Qt content inside Flutter

`ExternalTexture` shows images or GL textures made in C++ in Flutter's `Texture` widget:

```cpp
ExternalTexture texture(embedder);
texture.setImage(image); // From any thread, for each new frame
```

```dart
Texture(textureId: id) // texture.id(), sent through a platform channel
```

It only shows pixels: there's no input, and Flutter stretches the texture to the size of the widget.

## Finding the native window from Dart

`QtEmbedderMapToNativeWindow()` tells Dart code where a view is, also inside a QWidget or QtQuick UI. Use it for example to test an app with mouse events that go through the X server. See `src/NativeWindow.h`.

## Packages with native code

The libraries of packages with a Dart build hook aren't found by themselves yet, add them to the loader's path:

```bash
flutter build bundle --debug --target-platform=linux-x64
LD_LIBRARY_PATH=build/flutter_assets/native_assets/linux qtembedder -e .
```

## Troubleshooting

- On Archlinux, use the gcc14 presets, gcc15 is not supported yet.

## Licensing

Licensed as GPL-3, feel free to contact us for other licensing options.

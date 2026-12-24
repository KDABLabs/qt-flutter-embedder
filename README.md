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
- Platform views (QML inside Flutter; clicks and touch, but no hover, wheel or keyboard yet)
- Platform Channels (Dart calling C++)

## To-do

- Platform Channels (C++ calling Dart)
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

Link to `qtembedder_quick`. It needs the same setup as QWidget, and Tab works the same way. Add `-q` instead of `-w` to see it running.

Flutter is rendered to a texture, so the item can be overlapped, clipped, transformed or translucent.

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

## Showing QML inside Flutter

```cpp
QmlPlatformView::registerType(embedder, "my-chart", QUrl("qrc:/Chart.qml"));
```

```dart
AndroidView(
  viewType: 'my-chart',
  creationParams: {'title': 'Sales'}, // Sets the properties of Chart.qml's root
  creationParamsCodec: const StandardMessageCodec(),
)
```

Despite its name, `AndroidView` works on any platform with this embedder, as its messages are the ones we implement. Link to `qtembedder_quick`, and call `QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL)` if that isn't the default.

It's part of Flutter's scene, so it can be scrolled, clipped or covered by other widgets. In a scrollable, add `gestureRecognizers` to choose which gestures go to the QML instead.

Clicks, touch and the keyboard work out of the box. `AndroidView` doesn't forward hover and the wheel, so add our package to the app's `pubspec.yaml` for those. There's nothing to call:

```yaml
dependencies:
  qtembedder:
    path: <qt-flutter-embedder>/packages/qtembedder
```

The QML gets the wheel and the keys first, and Flutter gets what it doesn't use.

For content that isn't QML, implement `PlatformView` and use `Embedder::registerViewType()`.

## Troubleshooting

- On Archlinux, use the gcc14 presets, gcc15 is not supported yet.

## Licensing

Licensed as GPL-3, feel free to contact us for other licensing options.

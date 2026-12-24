import 'dart:convert';
import 'dart:ui' as ui;

import 'package:flutter/gestures.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:qtembedder/qtembedder.dart';

const _channel = MethodChannel('qtembedder.kdab.com/buttonTest');

// Shown on the right if set
final _textureId = ValueNotifier<int?>(null);

// Shown in a list at the top left if set: type, width, height and params
final _platformView = ValueNotifier<Map<String, Object?>?>(null);

void main() => runWidget(const ButtonApp());

class ButtonApp extends StatefulWidget {
  const ButtonApp({super.key});

  @override
  State<ButtonApp> createState() => _ButtonAppState();
}

class _ButtonAppState extends State<ButtonApp> with WidgetsBindingObserver {
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    HardwareKeyboard.instance.addHandler(_reportKey);
    _channel.setMethodCallHandler(_forward);
    _reportLifecycle(WidgetsBinding.instance.lifecycleState);
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) =>
      _reportLifecycle(state);

  void _reportLifecycle(AppLifecycleState? state) =>
      _channel.invokeMethod<void>('lifecycle', '${state?.name}');

  // Calls the platform channels on behalf of the test
  Future<Object?> _forward(MethodCall call) async {
    if (call.method == 'focusTextField') {
      FocusManager.instance.rootScope.descendants
          .firstWhere((node) =>
              node.context?.findAncestorWidgetOfExactType<EditableText>() !=
              null)
          .requestFocus();
      return 'null';
    }

    // What a hot restart does
    if (call.method == 'registerPlugins') {
      QtEmbedder.registerWith();
      return 'null';
    }

    if (call.method == 'showTexture') {
      final [_, id as String] = call.arguments as List<Object?>;
      _textureId.value = jsonDecode(id) as int?;
      return 'null';
    }

    if (call.method == 'showPlatformView') {
      final [_, view as String] = call.arguments as List<Object?>;
      _platformView.value = jsonDecode(view) as Map<String, Object?>?;
      return 'null';
    }

    final channel = switch (call.method) {
      'flutter/platform' => SystemChannels.platform,
      'flutter/platform_views' => SystemChannels.platform_views,
      _ => SystemChannels.mouseCursor,
    };
    final [method as String, args as String] = call.arguments as List<Object?>;
    try {
      return jsonEncode(
          await channel.invokeMethod<Object?>(method, jsonDecode(args)));
    } on PlatformException catch (e) {
      return jsonEncode({'error': e.code});
    }
  }

  @override
  Future<ui.AppExitResponse> didRequestAppExit() async {
    final exit = await _channel.invokeMethod<bool>('exitRequested');
    return exit! ? ui.AppExitResponse.exit : ui.AppExitResponse.cancel;
  }

  bool _reportKey(KeyEvent event) {
    _channel.invokeMethod<void>('key', [
      switch (event) {
        KeyDownEvent() => 'down',
        KeyRepeatEvent() => 'repeat',
        _ => 'up',
      },
      event.physicalKey.usbHidUsage,
      event.logicalKey.keyId,
      event.timeStamp.inMicroseconds,
      event.character ?? '',
    ]);
    return false;
  }

  @override
  void didChangeViewFocus(ui.ViewFocusEvent event) =>
      _channel.invokeMethod<void>('viewFocus',
          '${event.viewId} ${event.state.name} ${event.direction.name}');

  // Also called when views are added or removed
  @override
  void didChangeMetrics() => setState(() {});

  @override
  Widget build(BuildContext context) {
    return ViewCollection(views: [
      for (final view in WidgetsBinding.instance.platformDispatcher.views)
        View(
            view: view,
            child: MaterialApp(
                title: 'Button App',
                onGenerateRoute: (settings) => MaterialPageRoute<void>(
                    settings: settings,
                    traversalEdgeBehavior:
                        TraversalEdgeBehavior.leaveFlutterView,
                    builder: (_) => const ButtonPage()))),
    ]);
  }
}

class ButtonPage extends StatefulWidget {
  const ButtonPage({super.key});

  @override
  State<ButtonPage> createState() => _ButtonPageState();
}

class _ButtonPageState extends State<ButtonPage> {
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addPostFrameCallback((_) => _report('ready'));
  }

  void _report(String event) =>
      _channel.invokeMethod<void>(event, View.of(context).viewId);

  void _reportPointer(String type, PointerEvent event,
          [List<double> values = const []]) =>
      _channel.invokeMethod<void>('pointer', [
        type,
        event.viewId,
        [event.position.dx, event.position.dy, ...values],
      ]);

  void _reportButtons(PointerEvent event) =>
      _channel.invokeMethod<void>('buttons', event.buttons);

  @override
  Widget build(BuildContext context) {
    return Listener(
      onPointerDown: (event) {
        _channel.invokeMethod<void>(
            'pointerDown', event.timeStamp.inMicroseconds);
        _reportButtons(event);
      },
      onPointerMove: (event) {
        _reportButtons(event);
        _reportPointer('move', event);
      },
      onPointerUp: _reportButtons,
      onPointerHover: (event) => _reportPointer('hover', event),
      onPointerPanZoomStart: (event) => _reportPointer('panZoomStart', event),
      onPointerPanZoomUpdate: (event) => _reportPointer('panZoomUpdate', event,
          [event.pan.dx, event.pan.dy, event.scale, event.rotation]),
      onPointerPanZoomEnd: (event) => _reportPointer('panZoomEnd', event),
      onPointerSignal: (event) {
        if (event is PointerScrollEvent) {
          _reportPointer(
              'scroll', event, [event.scrollDelta.dx, event.scrollDelta.dy]);
        }
      },
      child: MouseRegion(
        onEnter: (event) => _reportPointer('enter', event),
        onExit: (event) => _reportPointer('exit', event),
        child: Scaffold(
          body: Stack(
            children: [
              const Align(
                alignment: Alignment.topCenter,
                child: SizedBox(
                  width: 300,
                  child: Column(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      TextInputField('single'),
                      TextInputField('multiline', multiline: true),
                      TextInputField('password', obscureText: true),
                      DeltaField(),
                    ],
                  ),
                ),
              ),
              Align(
                alignment: Alignment.bottomCenter,
                child: SizedBox(
                  width: 300,
                  height: 100,
                  child: NotificationListener<ScrollUpdateNotification>(
                    onNotification: (notification) {
                      _channel.invokeMethod<void>(
                          'scrollOffset', notification.metrics.pixels);
                      return true;
                    },
                    child: ListView.builder(
                      itemExtent: 20,
                      itemCount: 1000,
                      itemBuilder: (_, index) => Text('$index'),
                    ),
                  ),
                ),
              ),
              const Align(alignment: Alignment.centerLeft, child: RedImage()),
              const Align(
                  alignment: Alignment.topLeft, child: PlatformViewList()),
              ValueListenableBuilder(
                valueListenable: _platformView,
                builder: (_, view, __) => view?['covered'] == true
                    ? const Align(
                        alignment: Alignment.topLeft,
                        child: ColoredBox(
                            color: Colors.black,
                            child: SizedBox(width: 300, height: 300)))
                    : const SizedBox(),
              ),
              Align(
                alignment: Alignment.centerRight,
                child: SizedBox(
                  width: 64,
                  height: 64,
                  child: ValueListenableBuilder(
                    valueListenable: _textureId,
                    builder: (_, id, __) =>
                        id == null ? const SizedBox() : Texture(textureId: id),
                  ),
                ),
              ),
              Center(
                child: SizedBox(
                  width: 200,
                  height: 100,
                  child: ElevatedButton(
                    onPressed: () => _report('clicked'),
                    child: const Text('Click me'),
                  ),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class PlatformViewList extends StatelessWidget {
  const PlatformViewList({super.key});

  @override
  Widget build(BuildContext context) {
    return ValueListenableBuilder(
      valueListenable: _platformView,
      builder: (_, view, __) => view == null
          ? const SizedBox()
          : SizedBox(
              width: 300,
              height: 300,
              child: NotificationListener<ScrollUpdateNotification>(
                onNotification: (notification) {
                  _channel.invokeMethod<void>(
                      'scrollOffset', notification.metrics.pixels);
                  return true;
                },
                child: ListView(
                  children: [
                    Align(
                      alignment: Alignment.topLeft,
                      child: SizedBox(
                        width: (view['width'] as num).toDouble(),
                        height: (view['height'] as num).toDouble(),
                        child: RotatedBox(
                          quarterTurns: view['quarterTurns'] as int? ?? 0,
                          child: AndroidView(
                            viewType: view['type'] as String,
                            creationParams: view['params'],
                            creationParamsCodec: const StandardMessageCodec(),
                            onPlatformViewCreated: (id) => _channel
                                .invokeMethod<void>('platformViewCreated', id),
                          ),
                        ),
                      ),
                    ),
                    const SizedBox(height: 2000),
                  ],
                ),
              ),
            ),
    );
  }
}

// Decoded by the engine, so it's uploaded with the resource context
class RedImage extends StatefulWidget {
  const RedImage({super.key});

  @override
  State<RedImage> createState() => _RedImageState();
}

class _RedImageState extends State<RedImage> {
  ui.Image? _image;

  @override
  void initState() {
    super.initState();
    final pixels = Uint8List(64 * 64 * 4);
    for (var i = 0; i < pixels.length; i += 4) {
      pixels[i] = pixels[i + 3] = 255;
    }
    ui.decodeImageFromPixels(pixels, 64, 64, ui.PixelFormat.rgba8888, (image) {
      if (mounted) setState(() => _image = image);
    });
  }

  @override
  void dispose() {
    _image?.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) =>
      RawImage(image: _image, width: 64, height: 64);
}

// ButtonApp::fieldCenter() depends on it
const double _fieldHeight = 36;

void _reportText(BuildContext context, String name, TextEditingValue value) =>
    _channel.invokeMethod<void>('text', [
      '$name${View.of(context).viewId}',
      value.text,
      value.selection.baseOffset,
      value.selection.extentOffset,
      value.composing.start,
      value.composing.end,
    ]);

class TextInputField extends StatefulWidget {
  const TextInputField(this.name,
      {super.key, this.multiline = false, this.obscureText = false});

  final String name;
  final bool multiline;
  final bool obscureText;

  @override
  State<TextInputField> createState() => _TextInputFieldState();
}

class _TextInputFieldState extends State<TextInputField> {
  final _controller = TextEditingController();

  @override
  void initState() {
    super.initState();
    _controller.addListener(
        () => _reportText(context, widget.name, _controller.value));
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: _fieldHeight,
      child: TextField(
        controller: _controller,
        obscureText: widget.obscureText,
        maxLines: widget.multiline ? null : 1,
        expands: widget.multiline,
        decoration: const InputDecoration.collapsed(hintText: ''),
        onSubmitted: (text) =>
            _channel.invokeMethod<void>('submitted', [widget.name, text]),
      ),
    );
  }
}

class DeltaField extends StatefulWidget {
  const DeltaField({super.key});

  @override
  State<DeltaField> createState() => _DeltaFieldState();
}

class _DeltaFieldState extends State<DeltaField>
    with TextInputClient, DeltaTextInputClient {
  TextEditingValue _value = TextEditingValue.empty;
  TextInputConnection? _connection;

  void _attach() {
    _value = TextEditingValue.empty;
    _connection = TextInput.attach(
      this,
      TextInputConfiguration(
        viewId: View.of(context).viewId,
        enableDeltaModel: true,
      ),
    )
      ..setEditingState(_value)
      ..show();
  }

  @override
  void dispose() {
    _connection?.close();
    super.dispose();
  }

  @override
  void updateEditingValueWithDeltas(List<TextEditingDelta> deltas) {
    for (final delta in deltas) {
      _value = delta.apply(_value);
      _channel.invokeMethod<void>('delta', '${delta.runtimeType}');
    }
    _reportText(context, 'delta', _value);
  }

  @override
  TextEditingValue get currentTextEditingValue => _value;

  @override
  AutofillScope? get currentAutofillScope => null;

  @override
  void updateEditingValue(TextEditingValue value) {}

  @override
  void performAction(TextInputAction action) {}

  @override
  void performPrivateCommand(String action, Map<String, dynamic> data) {}

  @override
  void updateFloatingCursor(RawFloatingCursorPoint point) {}

  @override
  void showAutocorrectionPromptRect(int start, int end) {}

  @override
  void connectionClosed() => _connection = null;

  @override
  Widget build(BuildContext context) {
    return TapRegion(
      onTapOutside: (_) {
        _connection?.close();
        _connection = null;
      },
      child: GestureDetector(
        onTap: _attach,
        child: Container(height: _fieldHeight, color: Colors.grey),
      ),
    );
  }
}

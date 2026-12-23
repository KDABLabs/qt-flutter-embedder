import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

const _channel = MethodChannel('qtembedder.kdab.com/buttonTest');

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

  // Also called when views are added or removed
  @override
  void didChangeMetrics() => setState(() {});

  @override
  Widget build(BuildContext context) {
    return ViewCollection(views: [
      for (final view in WidgetsBinding.instance.platformDispatcher.views)
        View(view: view, child: const MaterialApp(home: ButtonPage())),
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
      onPointerMove: _reportButtons,
      onPointerUp: _reportButtons,
      child: Scaffold(
        body: Center(
          child: SizedBox(
            width: 200,
            height: 100,
            child: ElevatedButton(
              onPressed: () => _report('clicked'),
              child: const Text('Click me'),
            ),
          ),
        ),
      ),
    );
  }
}

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

const _channel = MethodChannel('qtembedder.kdab.com/buttonTest');

void main() {
  runApp(const ButtonApp());
  WidgetsBinding.instance.waitUntilFirstFrameRasterized
      .then((_) => _channel.invokeMethod<void>('ready'));
}

class ButtonApp extends StatelessWidget {
  const ButtonApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      home: Scaffold(
        body: Center(
          child: SizedBox(
            width: 200,
            height: 100,
            child: ElevatedButton(
              onPressed: () => _channel.invokeMethod<void>('clicked'),
              child: const Text('Click me'),
            ),
          ),
        ),
      ),
    );
  }
}

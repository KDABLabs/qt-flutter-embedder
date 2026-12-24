// This file is part of qt-flutter-embedder.
//
// SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
// Author: Sérgio Martins <sergio.martins@kdab.com>
//
// SPDX-License-Identifier: GPL-3.0-only
//
// Contact KDAB at <info@kdab.com> for commercial licensing options.

import 'dart:ui' as ui;

import 'package:flutter/rendering.dart';
import 'package:flutter/services.dart';

/// Tells the embedder which platform view is under the mouse, as Flutter
/// doesn't forward hover and wheel events to them.
///
/// It's registered automatically, there's nothing to call.
abstract final class QtEmbedder {
  static const _channel = 'qtembedder/platform_views';
  static const _codec = StandardMessageCodec();

  // Runs before main(), so it can't create the binding, as the app might want its own
  static void registerWith() {
    ui.channelBuffers.setListener(_channel, (data, reply) {
      reply(_codec.encodeMessage(_hitTest(_codec.decodeMessage(data))));
    });
    ui.PlatformDispatcher.instance.sendPlatformMessage(_channel, null, null);
  }

  /// Takes the Flutter view and the position, returns the platform view and the position in it
  static List<Object>? _hitTest(Object? message) {
    final [viewId as int, x as double, y as double] = message! as List<Object?>;
    final result = HitTestResult();
    RendererBinding.instance.hitTestInView(result, Offset(x, y), viewId);
    for (final entry in result.path) {
      final target = entry.target;
      if (target is PlatformViewRenderBox && entry is BoxHitTestEntry) {
        return [
          target.controller.viewId,
          entry.localPosition.dx,
          entry.localPosition.dy,
        ];
      }
    }
    return null;
  }
}

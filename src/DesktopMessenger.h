// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the src/3rdparty/flutter/LICENSE file.

// Based on shell/platform/glfw/flutter_glfw.cc

#pragma once

#include "incoming_message_dispatcher.h"

#include <embedder.h>
#include <flutter_messenger.h>

#include <atomic>
#include <mutex>

/// How flutter::BinaryMessenger talks to the engine: it uses the functions of flutter_messenger.h,
/// which each embedder implements.
/// Refcounted, as handlers can reply to a message after the Embedder is destroyed.
struct FlutterDesktopMessenger
{
    /// nullptr if it isn't running. Has to be called before shutting it down.
    void setEngine(_FlutterEngine *);

    /// Calls the handler of the message's channel
    void handleMessage(const FlutterPlatformMessage &);

    std::atomic<int> refCount = 0;
    std::mutex mutex; // Held while replying, which can be from any thread
    _FlutterEngine *engine = nullptr;
    flutter::IncomingMessageDispatcher dispatcher { this };
};

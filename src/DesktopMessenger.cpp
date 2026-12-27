// Copyright 2013 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the src/3rdparty/flutter/LICENSE file.

#include "DesktopMessenger.h"

#include <QDebug>

void FlutterDesktopMessenger::setEngine(_FlutterEngine *newEngine)
{
    const std::scoped_lock lock(mutex);
    engine = newEngine;
}

void FlutterDesktopMessenger::handleMessage(const FlutterPlatformMessage &message)
{
    const FlutterDesktopMessage desktopMessage = {
        .struct_size = sizeof(FlutterDesktopMessage),
        .channel = message.channel,
        .message = message.message,
        .message_size = message.message_size,
        .response_handle = message.response_handle,
    };
    dispatcher.HandleMessage(desktopMessage, [] { }, [] { });
}

FlutterDesktopMessengerRef FlutterDesktopMessengerAddRef(FlutterDesktopMessengerRef messenger)
{
    ++messenger->refCount;
    return messenger;
}

void FlutterDesktopMessengerRelease(FlutterDesktopMessengerRef messenger)
{
    if (--messenger->refCount == 0)
        delete messenger;
}

bool FlutterDesktopMessengerIsAvailable(FlutterDesktopMessengerRef messenger)
{
    return messenger->engine;
}

FlutterDesktopMessengerRef FlutterDesktopMessengerLock(FlutterDesktopMessengerRef messenger)
{
    messenger->mutex.lock();
    return messenger;
}

void FlutterDesktopMessengerUnlock(FlutterDesktopMessengerRef messenger)
{
    messenger->mutex.unlock();
}

void FlutterDesktopMessengerSetCallback(FlutterDesktopMessengerRef messenger, const char *channel,
                                        FlutterDesktopMessageCallback callback, void *user_data)
{
    messenger->dispatcher.SetMessageCallback(channel, callback, user_data);
}

bool FlutterDesktopMessengerSend(FlutterDesktopMessengerRef messenger, const char *channel, const uint8_t *message,
                                 const size_t message_size)
{
    return FlutterDesktopMessengerSendWithReply(messenger, channel, message, message_size, nullptr, nullptr);
}

bool FlutterDesktopMessengerSendWithReply(FlutterDesktopMessengerRef messenger, const char *channel,
                                          const uint8_t *message, const size_t message_size,
                                          const FlutterDesktopBinaryReply reply, void *user_data)
{
    FlutterPlatformMessageResponseHandle *responseHandle = nullptr;
    if (reply
        && FlutterPlatformMessageCreateResponseHandle(messenger->engine, reply, user_data, &responseHandle) != kSuccess) {
        qWarning() << "FlutterDesktopMessenger: Failed to create a response handle for" << channel;
        return false;
    }

    const FlutterPlatformMessage platformMessage = {
        .struct_size = sizeof(FlutterPlatformMessage),
        .channel = channel,
        .message = message,
        .message_size = message_size,
        .response_handle = responseHandle,
    };
    const auto result = FlutterEngineSendPlatformMessage(messenger->engine, &platformMessage);

    if (responseHandle)
        FlutterPlatformMessageReleaseResponseHandle(messenger->engine, responseHandle);

    return result == kSuccess;
}

void FlutterDesktopMessengerSendResponse(FlutterDesktopMessengerRef messenger,
                                         const FlutterDesktopMessageResponseHandle *handle, const uint8_t *data,
                                         size_t data_length)
{
    FlutterEngineSendPlatformMessageResponse(messenger->engine, handle, data, data_length);
}

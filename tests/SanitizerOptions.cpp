// This file is part of qt-flutter-embedder.
//
// SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group
// company <info@kdab.com> Author: Sérgio Martins <sergio.martins@kdab.com>
// SPDX-License-Identifier: GPL-3.0-only Contact KDAB at <info@kdab.com> for
// commercial licensing options.

// Used with ENABLE_TSAN. Qt, Flutter's engine and Mesa aren't instrumented, so it doesn't see how they synchronize.

// On Linux ignore_noninstrumented_modules also hides races in the memcpy() and free() calls of our own code
extern "C" const char *__tsan_default_options()
{
    return "ignore_noninstrumented_modules=1 report_thread_leaks=0";
}

// Calls queued to the main thread
extern "C" const char *__tsan_default_suppressions()
{
    return "race:QtEmbedderMapToNativeWindow\n"
           "race:QtPrivate::QCallableObject<void (KDAB::FlutterWindow::*)()\n";
}

// Used with ENABLE_ASAN. Send() leaks the reply's functions if Dart doesn't reply before the engine shuts down.
extern "C" const char *__lsan_default_suppressions()
{
    return "leak:libflutter_engine.so\n"
           "leak:flutter::BinaryMessengerImpl::Send\n"
           "leak:libxcb.so\n";
}

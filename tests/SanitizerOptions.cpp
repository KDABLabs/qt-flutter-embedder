// This file is part of qt-flutter-embedder.
//
// SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group
// company <info@kdab.com> Author: Sérgio Martins <sergio.martins@kdab.com>
// SPDX-License-Identifier: GPL-3.0-only Contact KDAB at <info@kdab.com> for
// commercial licensing options.

#include <cstdlib>

// Used with ENABLE_TSAN, needs a Qt built with TSan.
// Flutter's engine and Mesa aren't instrumented, so it doesn't see how they synchronize.

// On Linux ignore_noninstrumented_modules also hides races in the memcpy() and free() calls of our own code
extern "C" const char *__tsan_default_options()
{
    return "ignore_noninstrumented_modules=1 report_thread_leaks=0";
}

// Both are inside Qt
extern "C" const char *__tsan_default_suppressions()
{
    return "race_top:QQuickWindowQmlImpl::~QQuickWindowQmlImpl\n"
           "deadlock:QOpenGLContextGroupPrivate::deletePendingResources\n";
}

// Used with ENABLE_ASAN. The default check runs after Mesa was unloaded, and reports everything it still had as leaked.
extern "C" __attribute__((weak)) void __lsan_do_leak_check();
[[maybe_unused]] static const bool s_checksLeaksEarly = __lsan_do_leak_check && std::atexit(__lsan_do_leak_check) == 0;

// Send() leaks the reply's functions if Dart doesn't reply before the engine shuts down.
extern "C" const char *__lsan_default_suppressions()
{
    return "leak:libflutter_engine.so\n"
           "leak:flutter::BinaryMessengerImpl::Send\n";
}

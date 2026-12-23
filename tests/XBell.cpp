/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "XBell.h"

#include <X11/XKBlib.h>

struct XBell::Private
{
    Display *display = nullptr;
    int eventBase = 0;
    int count = 0;
};

XBell::XBell()
    : d(std::make_unique<Private>())
{
    d->display = XkbOpenDisplay(nullptr, &d->eventBase, nullptr, nullptr, nullptr, nullptr);
    if (d->display) {
        XkbSelectEvents(d->display, XkbUseCoreKbd, XkbBellNotifyMask, XkbBellNotifyMask);
        XSync(d->display, False);
    }
}

XBell::~XBell()
{
    if (d->display)
        XCloseDisplay(d->display);
}

bool XBell::isValid() const
{
    return d->display;
}

int XBell::count()
{
    while (XPending(d->display)) {
        XkbEvent event;
        XNextEvent(d->display, &event.core);
        if (event.type == d->eventBase && event.any.xkb_type == XkbBellNotify)
            ++d->count;
    }
    return d->count;
}

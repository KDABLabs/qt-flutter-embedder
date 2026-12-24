/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/
#pragma once

#include "ButtonApp.h"
#include "QmlPlatformView.h"

#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>

/// The QML view sets itself here
class Probe : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem *item READ item WRITE setItem)
public:
    QQuickItem *item() const { return m_item; }
    void setItem(QQuickItem *item) { m_item = item; }

private:
    QPointer<QQuickItem> m_item;
};

/// An app with the QML view registered
class PlatformViewApp : public ButtonApp
{
public:
    inline static const QString s_type = "test-view";
    inline static const QString s_inputType = "input-view";

    PlatformViewApp()
    {
        m_qmlEngine.rootContext()->setContextProperty("probe", &m_probe);
        beforeRun = [this](KDAB::Embedder &embedder) {
            KDAB::QmlPlatformView::registerType(embedder, s_type.toStdString(), QUrl::fromLocalFile(QML_DIR "/TestView.qml"), &m_qmlEngine);
            KDAB::QmlPlatformView::registerType(embedder, s_inputType.toStdString(), QUrl::fromLocalFile(QML_DIR "/InputView.qml"), &m_qmlEngine);
            KDAB::QmlPlatformView::registerType(embedder, "missing", QUrl::fromLocalFile(QML_DIR "/Missing.qml"));
            KDAB::QmlPlatformView::registerType(embedder, "not-an-item", QUrl::fromLocalFile(QML_DIR "/NotAnItem.qml"));
        };
    }

    /// The root of the last created view, nullptr if it was destroyed
    QQuickItem *item() const
    {
        return m_probe.item();
    }

    bool show(QSize size, const QJsonObject &params = {}, const QString &type = s_type)
    {
        const auto count = platformViews().size();
        showPlatformView(type, size, params);
        return QTest::qWaitFor([&] { return platformViews().size() > count; }) && item();
    }

    QString log(const char *name) const
    {
        return item()->property(name).toString();
    }

    KDAB::FlutterWindow &window() const
    {
        return embedder().mainWindow();
    }

private:
    Probe m_probe;
    QQmlEngine m_qmlEngine;
};

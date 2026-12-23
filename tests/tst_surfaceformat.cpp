/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "Embedder.h"

#include <QSurfaceFormat>
#include <QTest>

using namespace KDAB;

class TestSurfaceFormat : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void renderableType_data()
    {
        QTest::addColumn<Embedder::Features>("features");
        QTest::addColumn<QSurfaceFormat::RenderableType>("expected");

        QTest::newRow("default") << Embedder::Features() << QSurfaceFormat::OpenGL;
        QTest::newRow("gl") << Embedder::Features(Embedder::Feature::GL) << QSurfaceFormat::OpenGL;
        QTest::newRow("gles") << Embedder::Features(Embedder::Feature::GLES) << QSurfaceFormat::OpenGLES;
        QTest::newRow("gles-multiwindow") << (Embedder::Features(Embedder::Feature::GLES) | Embedder::Feature::MultiWindow)
                                          << QSurfaceFormat::OpenGLES;
    }

    // RENDER-001
    void renderableType()
    {
        QFETCH(Embedder::Features, features);
        QFETCH(QSurfaceFormat::RenderableType, expected);

        QCOMPARE(Embedder::surfaceFormat(features).renderableType(), expected);
    }

    // RENDER-001
    void buffers()
    {
        const QSurfaceFormat format = Embedder::surfaceFormat({});
        QCOMPARE(format.alphaBufferSize(), 8);
        QCOMPARE(format.stencilBufferSize(), 8);
    }
};

QTEST_GUILESS_MAIN(TestSurfaceFormat)

#include "tst_surfaceformat.moc"

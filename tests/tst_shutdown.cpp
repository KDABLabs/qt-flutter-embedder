/*
  This file is part of qt-flutter-embedder.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
  Author: Sérgio Martins <sergio.martins@kdab.com>

  SPDX-License-Identifier: GPL-3.0-only

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

#include "ButtonApp.h"

#include <QDir>
#include <QFile>

using namespace KDAB;

class TestShutdown : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    // API-008
    void destructorShutsDownEngine()
    {
        auto app = std::make_unique<ButtonApp>();
        QVERIFY(app->run({}));
        QTRY_VERIFY_WITH_TIMEOUT(app->isReady(0), 30000);
        QVERIFY(hasUiThread());

        app.reset();

        QVERIFY(!hasUiThread());

        // Tasks the engine had posted must not run anymore
        QTest::qWait(100);
    }

    // API-009
    void eachEmbedderHasTheImplicitView()
    {
        Embedder first;
        Embedder second;
        QEXPECT_FAIL("", "The ids are global", Continue);
        QVERIFY(first.mainWindow().id() == 0 && second.mainWindow().id() == 0);
    }

private:
    static bool hasUiThread()
    {
        const QDir tasks("/proc/self/task");
        const QStringList ids = tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        return std::any_of(ids.cbegin(), ids.cend(), [&tasks](const QString &id) {
            QFile comm(tasks.filePath(id + "/comm"));
            return comm.open(QIODevice::ReadOnly) && comm.readAll().trimmed() == "io.flutter.ui";
        });
    }
};

int main(int argc, char **argv)
{
    return runFlutterTest<TestShutdown>(argc, argv);
}

#include "tst_shutdown.moc"

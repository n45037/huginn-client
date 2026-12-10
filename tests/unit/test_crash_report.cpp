// Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
// Copyright (C) 2026 Artemii Fedotov (n45037)
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as published
// by the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

#include "app/crash_handler.h"

#include <QtTest>

#include <string>

class CrashReportTest final : public QObject {
    Q_OBJECT

private slots:
    void reportNamesVersionTimeAndSignal() {
        const std::string report = huginn::crash_handler::formatCrashReport(11);
        const QString text = QString::fromStdString(report);
        QVERIFY(text.contains(QStringLiteral(HUGINN_CLIENT_VERSION)));
        QVERIFY(text.contains(QStringLiteral("time: ")));
        QVERIFY(text.contains(QStringLiteral("signal: 11")));
        QVERIFY(text.startsWith(QStringLiteral("Huginn Client ")));
    }

    void reportDoesNotDumpEnvironment() {
        const QString text = QString::fromStdString(huginn::crash_handler::formatCrashReport(6));
        QVERIFY(!text.contains(QStringLiteral("HOME")));
        QVERIFY(!text.contains(QStringLiteral("PATH")));
    }

    void crashLogLivesInTheDataDirectory() {
        const QString path = huginn::crash_handler::crashLogPath(QStringLiteral("/tmp"));
        QVERIFY(path.endsWith(QStringLiteral("crash.log")));
    }
};

QTEST_GUILESS_MAIN(CrashReportTest)

#include "test_crash_report.moc"

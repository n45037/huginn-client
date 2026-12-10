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

#include "core/build_info.h"

#include <QtTest>

class BuildInfoTest final : public QObject {
    Q_OBJECT

private slots:
    void versionsArePresent() {
        QVERIFY(!huginn::build_info::clientVersion().isEmpty());
        QCOMPARE(huginn::build_info::specVersion(), QStringLiteral(HUGINN_SPEC_VERSION));
        QVERIFY(huginn::build_info::qtVersion().startsWith(QStringLiteral("6.")));
    }

    void summaryNamesEveryVersion() {
        const QString summary = huginn::build_info::summary();
        QVERIFY(summary.contains(huginn::build_info::clientVersion()));
        QVERIFY(summary.contains(huginn::build_info::qtVersion()));
        QVERIFY(summary.contains(huginn::build_info::specVersion()));
    }
};

QTEST_GUILESS_MAIN(BuildInfoTest)

#include "test_build_info.moc"

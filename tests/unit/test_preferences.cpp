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

#include "app/config.h"
#include "app/preferences.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

class PreferencesTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void usesConfigDefaults();
    void savesAndReloads();
};

void PreferencesTest::initTestCase() {
    QCoreApplication::setOrganizationName(QStringLiteral("HuginnTest"));
    QCoreApplication::setApplicationName(QStringLiteral("PreferencesTest"));
}

void PreferencesTest::usesConfigDefaults() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings().clear();

    huginn::Config defaults;
    defaults.theme = QStringLiteral("dark");
    defaults.notificationsDesktop = true;
    const auto preferences = huginn::loadPreferences(defaults);
    QCOMPARE(preferences.theme, QStringLiteral("dark"));
    QVERIFY(preferences.desktopNotifications);
    QVERIFY(!preferences.mentionsOnly);
}

void PreferencesTest::savesAndReloads() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings().clear();

    huginn::Config defaults;
    defaults.theme = QStringLiteral("dark");
    defaults.notificationsDesktop = true;

    huginn::AppPreferences preferences;
    preferences.theme = QStringLiteral("light");
    preferences.desktopNotifications = false;
    preferences.mentionsOnly = true;
    huginn::savePreferences(preferences);

    const auto loaded = huginn::loadPreferences(defaults);
    QCOMPARE(loaded.theme, QStringLiteral("light"));
    QVERIFY(!loaded.desktopNotifications);
    QVERIFY(loaded.mentionsOnly);
}

QTEST_GUILESS_MAIN(PreferencesTest)

#include "test_preferences.moc"

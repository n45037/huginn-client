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

#include "app/logging.h"

#include <QtTest>

class LoggingTest final : public QObject {
    Q_OBJECT

private slots:
    void keepsPlainText() {
        QCOMPARE(huginn::logging::redact(QStringLiteral("message hello")),
                 QStringLiteral("message hello"));
    }

    void redactsBearerTokens() {
        const QString result = huginn::logging::redact(
            QStringLiteral("Authorization: Bearer abcdefghijklmnopqrstuvwxyz"));
        QVERIFY(!result.contains(QStringLiteral("abcdefghijklmnopqrstuvwxyz")));
        QVERIFY(result.contains(QStringLiteral("<redacted>")));
    }

    void redactsTokenFields() {
        const QString result = huginn::logging::redact(
            QStringLiteral("access_token=secret-token-value refresh_token: \"rotating-secret\""));
        QVERIFY(!result.contains(QStringLiteral("secret-token-value")));
        QVERIFY(!result.contains(QStringLiteral("rotating-secret")));
    }

    void redactsTokenQueryParameters() {
        const QString result = huginn::logging::redact(
            QStringLiteral("https://nest.example.test/callback?access_token=abc123&x=1"));
        QVERIFY(!result.contains(QStringLiteral("abc123")));
        QVERIFY(result.contains(QStringLiteral("x=1")));
    }

    void redactsChallengesAndSignatures() {
        const QString result = huginn::logging::redact(
            QStringLiteral("challenge=abcdefghijklmnop signature: \"abcdefghijklmnop\""));
        QVERIFY(!result.contains(QStringLiteral("abcdefghijklmnop")));
    }
};

QTEST_GUILESS_MAIN(LoggingTest)

#include "test_logging.moc"

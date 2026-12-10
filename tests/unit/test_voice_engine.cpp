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

#include "core/voice/voice_engine.h"

#include <QtTest>

class VoiceEngineTest final : public QObject {
    Q_OBJECT

private slots:
    void engineMatchesTheBuildFeature() {
        const auto engine = huginn::voice::create_voice_engine();
        QVERIFY(engine);

#if HUGINN_VOICE_ENABLED
        // The spike fails loudly if libwebrtc cannot build its default media
        // stack. No audio device or network socket is opened by the test.
        QVERIFY2(engine->available(), "libwebrtc peer connection factory is unavailable");
        QCOMPARE(engine->backendName(), QStringLiteral("webrtc"));
#else
        QVERIFY(!engine->available());
        QCOMPARE(engine->backendName(), QStringLiteral("null"));
#endif
    }
};

QTEST_GUILESS_MAIN(VoiceEngineTest)

#include "test_voice_engine.moc"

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

#include <QJsonObject>
#include <QJsonValue>
#include <QMetaObject>
#include <QVector>
#include <QtTest>

#include <memory>

class VoiceEngineTest final : public QObject {
    Q_OBJECT

private slots:
    void engineMatchesTheBuildFeature();
    void enumeratesAudioDevices();
    void negotiatesLoopback();
    void listenOnlyOfferReceivesAudio();
    void rollsBackOnGlare();
};

void VoiceEngineTest::engineMatchesTheBuildFeature() {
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

void VoiceEngineTest::enumeratesAudioDevices() {
    const auto engine = huginn::voice::create_voice_engine();
    QVERIFY(engine);
    if (!engine->available()) {
        QSKIP("voice is not compiled in");
    }
    const auto inputs = engine->inputDevices();
    const auto outputs = engine->outputDevices();
    for (const auto& device : inputs) {
        QVERIFY(device.index >= 0);
    }
    for (const auto& device : outputs) {
        QVERIFY(device.index >= 0);
    }
    QVERIFY(!engine->selectInputDevice(-1));
    QVERIFY(!engine->selectInputDevice(9999));
    QVERIFY(!engine->selectOutputDevice(-1));
    QVERIFY(!engine->selectOutputDevice(9999));
    if (!inputs.isEmpty()) {
        QVERIFY(engine->selectInputDevice(inputs.constFirst().index));
        QVERIFY(engine->selectInputDevice(inputs.constFirst().index));
    }
    if (!outputs.isEmpty()) {
        QVERIFY(engine->selectOutputDevice(outputs.constFirst().index));
    }
    if (engine->createMicrophoneTest([](double) {}, [](const QString&) {}) == nullptr) {
        QSKIP("the audio device module cannot be created");
    }
}

void VoiceEngineTest::negotiatesLoopback() {
    const auto engine = huginn::voice::create_voice_engine();
    QVERIFY(engine);
    if (!engine->available()) {
        QSKIP("voice is not compiled in");
    }

    QObject shuttle;
    huginn::voice::VoicePeer* peerA = nullptr;
    huginn::voice::VoicePeer* peerB = nullptr;
    bool aConnected = false;
    bool bConnected = false;
    bool aAnswered = false;
    bool bOffered = false;
    int aCandidates = 0;
    int bCandidates = 0;
    QString lastError;

    const auto post = [&shuttle](auto functor) {
        QMetaObject::invokeMethod(&shuttle, std::move(functor), Qt::QueuedConnection);
    };

    huginn::voice::VoicePeerConfig configA;
    configA.polite = true;
    configA.canSpeak = true;
    configA.selfMute = true;
    huginn::voice::VoicePeerCallbacks callbacksA;
    callbacksA.localDescription = [&](const QString& type, const QString& negotiationId,
                                      const QString& sdp) {
        if (type != QStringLiteral("offer")) {
            return;
        }
        post([&, negotiationId, sdp] {
            bOffered = true;
            if (peerB != nullptr) {
                peerB->setRemoteOffer(negotiationId, sdp);
            }
        });
    };
    callbacksA.localCandidate = [&](const QString& negotiationId, const QJsonValue& candidate) {
        if (!candidate.isObject()) {
            return;
        }
        const QJsonObject object = candidate.toObject();
        ++aCandidates;
        post([&, negotiationId, object] {
            if (peerB != nullptr) {
                peerB->addRemoteCandidate(negotiationId, object);
            }
        });
    };
    callbacksA.connected = [&] { post([&] { aConnected = true; }); };
    callbacksA.error = [&](bool, const QString& message) {
        post([&, message] { lastError = message; });
    };

    huginn::voice::VoicePeerConfig configB;
    configB.polite = true;
    configB.canSpeak = false;
    huginn::voice::VoicePeerCallbacks callbacksB;
    callbacksB.localDescription = [&](const QString& type, const QString& negotiationId,
                                      const QString& sdp) {
        if (type != QStringLiteral("answer")) {
            return;
        }
        post([&, negotiationId, sdp] {
            aAnswered = true;
            if (peerA != nullptr) {
                peerA->setRemoteAnswer(negotiationId, sdp);
            }
        });
    };
    callbacksB.localCandidate = [&](const QString& negotiationId, const QJsonValue& candidate) {
        if (!candidate.isObject()) {
            return;
        }
        const QJsonObject object = candidate.toObject();
        ++bCandidates;
        post([&, negotiationId, object] {
            if (peerA != nullptr) {
                peerA->addRemoteCandidate(negotiationId, object);
            }
        });
    };
    callbacksB.connected = [&] { post([&] { bConnected = true; }); };
    callbacksB.error = [&](bool, const QString& message) {
        post([&, message] { lastError = message; });
    };

    auto a = engine->createPeer(configA, std::move(callbacksA));
    auto b = engine->createPeer(configB, std::move(callbacksB));
    QVERIFY(a);
    QVERIFY(b);
    peerA = a.get();
    peerB = b.get();
    a->start();
    b->start();

    QTRY_VERIFY_WITH_TIMEOUT(aAnswered, 20000);
    QTRY_VERIFY_WITH_TIMEOUT(bOffered, 20000);
    QTRY_VERIFY_WITH_TIMEOUT(aCandidates > 0, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(bCandidates > 0, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(aConnected, 20000);
    QTRY_VERIFY_WITH_TIMEOUT(bConnected, 20000);
    QVERIFY2(lastError.isEmpty(), qPrintable(lastError));

    a->close();
    b->close();
}

void VoiceEngineTest::listenOnlyOfferReceivesAudio() {
    const auto engine = huginn::voice::create_voice_engine();
    QVERIFY(engine);
    if (!engine->available()) {
        QSKIP("voice is not compiled in");
    }

    huginn::voice::VoicePeerConfig config;
    config.polite = true;
    config.canSpeak = false;
    QString offer;
    QString error;
    huginn::voice::VoicePeerCallbacks callbacks;
    callbacks.localDescription = [&](const QString& type, const QString&, const QString& sdp) {
        if (type == QStringLiteral("offer")) {
            offer = sdp;
        }
    };
    callbacks.error = [&](bool, const QString& message) { error = message; };
    auto peer = engine->createPeer(config, std::move(callbacks));
    QVERIFY(peer);
    peer->start();
    QTRY_VERIFY_WITH_TIMEOUT(!offer.isEmpty(), 10000);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(offer.contains(QStringLiteral("m=audio")));
    QVERIFY(offer.contains(QStringLiteral("a=recvonly")));
    QVERIFY(offer.contains(QStringLiteral("a=fingerprint:")));
    QVERIFY(offer.contains(QStringLiteral("UDP/TLS/RTP/SAVPF")));
    QVERIFY(!offer.contains(QStringLiteral("a=sendrecv")));
    peer->close();
}

void VoiceEngineTest::rollsBackOnGlare() {
    const auto engine = huginn::voice::create_voice_engine();
    QVERIFY(engine);
    if (!engine->available()) {
        QSKIP("voice is not compiled in");
    }

    QObject shuttle;
    QString aOfferId;
    QString aOfferSdp;
    QString bOfferId;
    QString bOfferSdp;
    QString aAnswerId;
    QString aAnswerSdp;
    QString aReofferId;
    QString aReofferSdp;
    bool sawAnswer = false;
    bool sawReoffer = false;
    QString lastError;

    const auto post = [&shuttle](auto functor) {
        QMetaObject::invokeMethod(&shuttle, std::move(functor), Qt::QueuedConnection);
    };

    huginn::voice::VoicePeerConfig configA;
    configA.polite = true;
    configA.canSpeak = true;
    configA.selfMute = true;
    huginn::voice::VoicePeerCallbacks callbacksA;
    callbacksA.localDescription = [&](const QString& type, const QString& negotiationId,
                                      const QString& sdp) {
        post([&, type, negotiationId, sdp] {
            if (type == QStringLiteral("offer")) {
                if (!sawAnswer) {
                    aOfferId = negotiationId;
                    aOfferSdp = sdp;
                } else {
                    aReofferId = negotiationId;
                    aReofferSdp = sdp;
                    sawReoffer = true;
                }
            } else if (type == QStringLiteral("answer")) {
                aAnswerId = negotiationId;
                aAnswerSdp = sdp;
                sawAnswer = true;
            }
        });
    };
    callbacksA.error = [&](bool, const QString& message) {
        post([&, message] { lastError = message; });
    };

    huginn::voice::VoicePeerConfig configB;
    configB.polite = false;
    configB.canSpeak = true;
    configB.selfMute = true;
    huginn::voice::VoicePeerCallbacks callbacksB;
    callbacksB.localDescription = [&](const QString& type, const QString& negotiationId,
                                      const QString& sdp) {
        if (type != QStringLiteral("offer")) {
            return;
        }
        post([&, negotiationId, sdp] {
            bOfferId = negotiationId;
            bOfferSdp = sdp;
        });
    };
    callbacksB.error = [&](bool, const QString& message) {
        post([&, message] { lastError = message; });
    };

    auto a = engine->createPeer(configA, std::move(callbacksA));
    auto b = engine->createPeer(configB, std::move(callbacksB));
    QVERIFY(a);
    QVERIFY(b);
    a->start();
    b->start();
    QTRY_VERIFY_WITH_TIMEOUT(!aOfferId.isEmpty(), 10000);
    QTRY_VERIFY_WITH_TIMEOUT(!bOfferId.isEmpty(), 10000);

    // A has an outstanding offer and receives B's offer. As the polite peer it
    // rolls back, answers B, and reoffers under a fresh negotiation ID.
    a->setRemoteOffer(bOfferId, bOfferSdp);
    QTRY_VERIFY_WITH_TIMEOUT(sawAnswer, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(sawReoffer, 10000);
    QCOMPARE(aAnswerId, bOfferId);
    QVERIFY(!aAnswerSdp.isEmpty());
    QVERIFY(aReofferId != aOfferId);
    QVERIFY(aReofferId != bOfferId);
    QVERIFY(!aReofferSdp.isEmpty());

    b->setRemoteAnswer(aAnswerId, aAnswerSdp);
    QVERIFY2(lastError.isEmpty(), qPrintable(lastError));

    a->close();
    b->close();
}

QTEST_GUILESS_MAIN(VoiceEngineTest)

#include "test_voice_engine.moc"

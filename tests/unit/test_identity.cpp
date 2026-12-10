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

#include "core/identity/identity.h"
#include "core/identity/mnemonic.h"

#include <sodium.h>

#include <QTest>

namespace {

constexpr const char* kZeroEntropy =
    "0000000000000000000000000000000000000000000000000000000000000000";
constexpr const char* kZeroMnemonic =
    "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon "
    "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon "
    "abandon art";
constexpr const char* kSevenEntropy =
    "7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f7f";
constexpr const char* kSevenMnemonic =
    "legal winner thank year wave sausage worth useful legal winner thank year wave sausage worth "
    "useful legal winner thank year wave sausage worth title";

QByteArray fromHex(const char* hex) {
    return QByteArray::fromHex(QByteArray(hex));
}

} // namespace

class IdentityTest final : public QObject {
    Q_OBJECT

private slots:
    void officialVectors_data();
    void officialVectors();
    void decodeIsCaseAndWhitespaceTolerant();
    void rejectsUnknownWord();
    void rejectsWrongLength();
    void rejectsBadChecksum();
    void generatedIdentityRoundTrips();
    void signsAndVerifies();
    void publicKeyIsBase64Url();
    void restoreMatchesCreatedKey();
};

void IdentityTest::officialVectors_data() {
    QTest::addColumn<QByteArray>("entropy");
    QTest::addColumn<QString>("mnemonic");
    QTest::newRow("zero") << fromHex(kZeroEntropy) << QString::fromLatin1(kZeroMnemonic);
    QTest::newRow("seven") << fromHex(kSevenEntropy) << QString::fromLatin1(kSevenMnemonic);
}

void IdentityTest::officialVectors() {
    QFETCH(QByteArray, entropy);
    QFETCH(QString, mnemonic);

    QString error;
    QCOMPARE(huginn::identity::encodeMnemonic(entropy, &error), mnemonic);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(huginn::identity::decodeMnemonic(mnemonic, &error), entropy);
    QVERIFY2(error.isEmpty(), qPrintable(error));
}

void IdentityTest::decodeIsCaseAndWhitespaceTolerant() {
    QString error;
    QString noisy = QString::fromLatin1(kZeroMnemonic);
    noisy.replace(QLatin1Char(' '), QStringLiteral("  \n "));
    noisy = QStringLiteral("  ") + noisy.toUpper() + QStringLiteral("  ");
    QCOMPARE(huginn::identity::decodeMnemonic(noisy, &error), fromHex(kZeroEntropy));
    QVERIFY(error.isEmpty());
}

void IdentityTest::rejectsUnknownWord() {
    QString error;
    QString phrase = QString::fromLatin1(kZeroMnemonic);
    phrase.replace(QStringLiteral("art"), QStringLiteral("notaword"));
    QVERIFY(huginn::identity::decodeMnemonic(phrase, &error).isEmpty());
    QVERIFY(error.contains(QStringLiteral("unknown word")));
}

void IdentityTest::rejectsWrongLength() {
    QString error;
    QVERIFY(huginn::identity::decodeMnemonic(QStringLiteral("abandon abandon"), &error).isEmpty());
    QVERIFY(error.contains(QStringLiteral("24 words")));
}

void IdentityTest::rejectsBadChecksum() {
    QString error;
    QString phrase = QString::fromLatin1(kZeroMnemonic);
    phrase.replace(QStringLiteral("art"), QStringLiteral("zoo"));
    QVERIFY(huginn::identity::decodeMnemonic(phrase, &error).isEmpty());
    QVERIFY(error.contains(QStringLiteral("checksum")));
}

void IdentityTest::generatedIdentityRoundTrips() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY2(identity.has_value(), qPrintable(error));
    QCOMPARE(identity->seed().size(), huginn::identity::kSeedSize);

    const QString phrase = identity->mnemonic();
    QCOMPARE(phrase.split(QLatin1Char(' ')).size(), 24);

    auto restored = huginn::identity::Identity::fromMnemonic(phrase, &error);
    QVERIFY2(restored.has_value(), qPrintable(error));
    QCOMPARE(restored->publicKey(), identity->publicKey());

    auto fromSeed = huginn::identity::Identity::fromSeed(identity->seed(), &error);
    QVERIFY2(fromSeed.has_value(), qPrintable(error));
    QCOMPARE(fromSeed->publicKey(), identity->publicKey());
}

void IdentityTest::signsAndVerifies() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY2(identity.has_value(), qPrintable(error));

    const QByteArray message = QByteArrayLiteral("HUGINN-AUTH-V1\nnst_test\nchallenge");
    const QByteArray signature = identity->sign(message);
    QCOMPARE(signature.size(), 64);

    const QByteArray publicKey = identity->publicKey();
    QCOMPARE(publicKey.size(), 32);
    QCOMPARE(
        crypto_sign_verify_detached(reinterpret_cast<const unsigned char*>(signature.constData()),
                                    reinterpret_cast<const unsigned char*>(message.constData()),
                                    static_cast<unsigned long long>(message.size()),
                                    reinterpret_cast<const unsigned char*>(publicKey.constData())),
        0);
}

void IdentityTest::publicKeyIsBase64Url() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    const QString encoded = identity->publicKeyBase64Url();
    QCOMPARE(encoded.size(), 43);
    QVERIFY(!encoded.contains(QLatin1Char('=')));
    QVERIFY(!encoded.contains(QLatin1Char('+')));
    QVERIFY(!encoded.contains(QLatin1Char('/')));
    QCOMPARE(QByteArray::fromBase64(encoded.toLatin1(), QByteArray::Base64UrlEncoding),
             identity->publicKey());
}

void IdentityTest::restoreMatchesCreatedKey() {
    QString error;
    auto identity = huginn::identity::Identity::generate(&error);
    QVERIFY(identity.has_value());
    const QString phrase = identity->mnemonic();
    const QString publicKey = identity->publicKeyBase64Url();

    auto restored = huginn::identity::Identity::fromMnemonic(phrase, &error);
    QVERIFY2(restored.has_value(), qPrintable(error));
    QCOMPARE(restored->publicKeyBase64Url(), publicKey);
    QVERIFY(huginn::identity::Identity::fromSeed(QByteArrayLiteral("short"), &error) ==
            std::nullopt);
    QVERIFY(error.contains(QStringLiteral("32 bytes")));
}

QTEST_GUILESS_MAIN(IdentityTest)

#include "test_identity.moc"

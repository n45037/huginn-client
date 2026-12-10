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

#include "model/identity_service.h"
#include "ui/dialogs/identity_dialog.h"
#include "ui/dialogs/onboarding_dialog.h"
#include "ui/theme.h"

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTest>

namespace {

constexpr const char* kTestPhrase =
    "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon "
    "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon "
    "abandon art";

class FakeIdentityService final : public huginn::model::IdentityService {
public:
    [[nodiscard]] bool hasIdentity() const override { return hasIdentity_; }
    [[nodiscard]] QString publicKeyBase64Url() const override {
        return QStringLiteral("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
    }
    [[nodiscard]] QString backendName() const override { return QStringLiteral("fake"); }

    [[nodiscard]] bool create(QString* recoveryPhrase, QString* error) override {
        Q_UNUSED(error);
        if (recoveryPhrase != nullptr) {
            *recoveryPhrase = QString::fromLatin1(kTestPhrase);
        }
        hasIdentity_ = true;
        created_ = true;
        return true;
    }

    [[nodiscard]] bool restore(const QString& recoveryPhrase, QString* error) override {
        if (recoveryPhrase.simplified().split(QLatin1Char(' ')).size() != 24) {
            if (error != nullptr) {
                *error = QStringLiteral("the recovery phrase must have 24 words");
            }
            return false;
        }
        hasIdentity_ = true;
        return true;
    }

    [[nodiscard]] bool persist(QString* error) override {
        Q_UNUSED(error);
        persisted_ = true;
        return true;
    }

    bool persisted_ = false;
    bool created_ = false;

private:
    bool hasIdentity_ = false;
};

} // namespace

class OnboardingTest final : public QObject {
    Q_OBJECT

private slots:
    void createFlow();
    void wrongConfirmationShowsError();
    void restoreFlow();
    void identityDialogShowsOnlyPublicKey();
};

void OnboardingTest::createFlow() {
    huginn::ui::applyTheme(*qApp, huginn::ui::ThemeMode::Dark);
    FakeIdentityService service;
    huginn::ui::OnboardingDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    auto* create = dialog.findChild<QPushButton*>(QStringLiteral("createIdentityButton"));
    auto* phrase = dialog.findChild<QPlainTextEdit*>(QStringLiteral("recoveryPhrase"));
    auto* written = dialog.findChild<QCheckBox*>(QStringLiteral("phraseWrittenCheck"));
    auto* proceed = dialog.findChild<QPushButton*>(QStringLiteral("continueButton"));
    QVERIFY(create);
    QVERIFY(phrase);
    QVERIFY(written);
    QVERIFY(proceed);
    QVERIFY(!proceed->isEnabled());

    create->click();
    QCoreApplication::processEvents();
    const QStringList words = phrase->toPlainText().split(QLatin1Char(' '));
    QCOMPARE(words.size(), 24);
    QVERIFY(!proceed->isEnabled());

    written->setChecked(true);
    QVERIFY(proceed->isEnabled());
    proceed->click();
    QCoreApplication::processEvents();

    auto* word5 = dialog.findChild<QLineEdit*>(QStringLiteral("confirmWord1"));
    auto* word13 = dialog.findChild<QLineEdit*>(QStringLiteral("confirmWord2"));
    auto* word21 = dialog.findChild<QLineEdit*>(QStringLiteral("confirmWord3"));
    auto* confirm = dialog.findChild<QPushButton*>(QStringLiteral("confirmPhraseButton"));
    QVERIFY(word5);
    QVERIFY(word13);
    QVERIFY(word21);
    QVERIFY(confirm);
    word5->setText(words.at(4));
    word13->setText(words.at(12));
    word21->setText(words.at(20));
    confirm->click();
    QCoreApplication::processEvents();

    QVERIFY(service.persisted_);
    auto* done = dialog.findChild<QLabel*>(QStringLiteral("identityPublicKey"));
    QVERIFY(done);
    QVERIFY(!done->text().isEmpty());
    QCOMPARE(dialog.result(), 0); // not accepted until Finish is pressed
}

void OnboardingTest::wrongConfirmationShowsError() {
    FakeIdentityService service;
    huginn::ui::OnboardingDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    dialog.findChild<QPushButton*>(QStringLiteral("createIdentityButton"))->click();
    dialog.findChild<QCheckBox*>(QStringLiteral("phraseWrittenCheck"))->setChecked(true);
    dialog.findChild<QPushButton*>(QStringLiteral("continueButton"))->click();
    QCoreApplication::processEvents();

    auto* word5 = dialog.findChild<QLineEdit*>(QStringLiteral("confirmWord1"));
    word5->setText(QStringLiteral("wrong"));
    dialog.findChild<QPushButton*>(QStringLiteral("confirmPhraseButton"))->click();
    QCoreApplication::processEvents();

    auto* error = dialog.findChild<QLabel*>(QStringLiteral("confirmError"));
    QVERIFY(error);
    QVERIFY(error->isVisible());
    QVERIFY(!service.persisted_);
}

void OnboardingTest::restoreFlow() {
    FakeIdentityService service;
    huginn::ui::OnboardingDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    dialog.findChild<QPushButton*>(QStringLiteral("restoreIdentityButton"))->click();
    QCoreApplication::processEvents();

    auto* phrase = dialog.findChild<QPlainTextEdit*>(QStringLiteral("restorePhrase"));
    QVERIFY(phrase);
    phrase->setPlainText(QString::fromLatin1(kTestPhrase));
    dialog.findChild<QPushButton*>(QStringLiteral("restoreButton"))->click();
    QCoreApplication::processEvents();

    QVERIFY(service.persisted_);
    auto* done = dialog.findChild<QLabel*>(QStringLiteral("identityPublicKey"));
    QVERIFY(done);
    QVERIFY(!done->text().isEmpty());
}

void OnboardingTest::identityDialogShowsOnlyPublicKey() {
    FakeIdentityService service;
    huginn::ui::IdentityDialog dialog(service);
    dialog.show();
    QCoreApplication::processEvents();

    auto* key = dialog.findChild<QLabel*>(QStringLiteral("identityPublicKey"));
    QVERIFY(key);
    QCOMPARE(key->text(), service.publicKeyBase64Url());
    QVERIFY(!key->text().contains(QStringLiteral("abandon")));
}

QTEST_MAIN(OnboardingTest)

#include "test_onboarding.moc"

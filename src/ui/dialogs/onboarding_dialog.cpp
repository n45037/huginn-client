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

#include "ui/dialogs/onboarding_dialog.h"

#include "model/identity_service.h"

#include <QCheckBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace huginn::ui {
namespace {

QFont headingFont(const QFont& base) {
    QFont font = base;
    font.setBold(true);
#if defined(Q_OS_MACOS)
    font.setPixelSize(20);
#else
    font.setPointSize(base.pointSize() + 6);
#endif
    return font;
}

QLabel* bodyLabel(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

} // namespace

OnboardingDialog::OnboardingDialog(model::IdentityService& service, QWidget* parent)
    : QDialog(parent), service_(service) {
    setObjectName(QStringLiteral("onboardingDialog"));
    setWindowTitle(tr("Set up your Huginn identity"));
    setModal(true);
    resize(580, 460);

    auto* layout = new QVBoxLayout(this);
    pages_ = new QStackedWidget(this);
    pages_->setObjectName(QStringLiteral("onboardingPages"));
    layout->addWidget(pages_);

    pages_->addWidget(buildWelcomePage());
    pages_->addWidget(buildCreatePage());
    pages_->addWidget(buildConfirmPage());
    pages_->addWidget(buildRestorePage());
    pages_->addWidget(buildDonePage());
    showPage(Page::Welcome);
}

QWidget* OnboardingDialog::buildWelcomePage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(12);
    layout->addStretch(1);

    auto* title = new QLabel(tr("Welcome to Huginn"), page);
    title->setFont(headingFont(font()));
    layout->addWidget(title);

    layout->addWidget(bodyLabel(
        tr("Your identity is an Ed25519 key pair created on this computer. The same identity "
           "works on every nest, and a 24-word recovery phrase is the only way to restore it. "
           "There is no account server."),
        page));

    welcomeError_ = new QLabel(page);
    welcomeError_->setObjectName(QStringLiteral("onboardingError"));
    welcomeError_->setStyleSheet(QStringLiteral("color: palette(bright-text);"));
    welcomeError_->setVisible(false);
    layout->addWidget(welcomeError_);

    auto* createButton = new QPushButton(tr("Create a new identity"), page);
    createButton->setObjectName(QStringLiteral("createIdentityButton"));
    createButton->setDefault(true);
    connect(createButton, &QPushButton::clicked, this, &OnboardingDialog::startCreate);
    layout->addWidget(createButton);

    auto* restoreButton = new QPushButton(tr("Restore from a recovery phrase"), page);
    restoreButton->setObjectName(QStringLiteral("restoreIdentityButton"));
    connect(restoreButton, &QPushButton::clicked, this, [this] { showPage(Page::Restore); });
    layout->addWidget(restoreButton);

    auto* cancelButton = new QPushButton(tr("Cancel"), page);
    cancelButton->setObjectName(QStringLiteral("onboardingCancelButton"));
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    layout->addWidget(cancelButton, 0, Qt::AlignRight);
    layout->addStretch(1);
    return page;
}

QWidget* OnboardingDialog::buildCreatePage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Write down your recovery phrase"), page);
    title->setFont(headingFont(font()));
    layout->addWidget(title);
    layout->addWidget(bodyLabel(
        tr("These 24 words are the only way to restore your identity. Write them down in order "
           "and keep them offline. Never share them: anyone with this phrase can sign as you."),
        page));

    phraseView_ = new QPlainTextEdit(page);
    phraseView_->setObjectName(QStringLiteral("recoveryPhrase"));
    phraseView_->setReadOnly(true);
    phraseView_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    phraseView_->setMinimumHeight(130);
    layout->addWidget(phraseView_);

    writtenCheck_ = new QCheckBox(tr("I have written down my recovery phrase"), page);
    writtenCheck_->setObjectName(QStringLiteral("phraseWrittenCheck"));
    connect(writtenCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (continueButton_ != nullptr) {
            continueButton_->setEnabled(checked);
        }
    });
    layout->addWidget(writtenCheck_);

    auto* row = new QHBoxLayout();
    auto* back = new QPushButton(tr("Back"), page);
    back->setObjectName(QStringLiteral("onboardingBackButton"));
    connect(back, &QPushButton::clicked, this, [this] { showPage(Page::Welcome); });
    row->addWidget(back);
    row->addStretch(1);
    continueButton_ = new QPushButton(tr("Continue"), page);
    continueButton_->setObjectName(QStringLiteral("continueButton"));
    continueButton_->setEnabled(false);
    connect(continueButton_, &QPushButton::clicked, this, &OnboardingDialog::continueFromPhrase);
    row->addWidget(continueButton_);
    layout->addLayout(row);
    return page;
}

QWidget* OnboardingDialog::buildConfirmPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Confirm your recovery phrase"), page);
    title->setFont(headingFont(font()));
    layout->addWidget(title);
    layout->addWidget(
        bodyLabel(tr("Enter words 5, 13, and 21 from your phrase to confirm the copy."), page));

    const auto addWord = [&](const QString& label, const QString& objectName, QLineEdit*& edit) {
        auto* row = new QHBoxLayout();
        auto* caption = new QLabel(label, page);
        caption->setMinimumWidth(90);
        edit = new QLineEdit(page);
        edit->setObjectName(objectName);
        edit->setClearButtonEnabled(true);
        row->addWidget(caption);
        row->addWidget(edit, 1);
        layout->addLayout(row);
    };
    addWord(tr("Word 5"), QStringLiteral("confirmWord1"), confirmWord1_);
    addWord(tr("Word 13"), QStringLiteral("confirmWord2"), confirmWord2_);
    addWord(tr("Word 21"), QStringLiteral("confirmWord3"), confirmWord3_);

    confirmError_ = new QLabel(page);
    confirmError_->setObjectName(QStringLiteral("confirmError"));
    confirmError_->setStyleSheet(QStringLiteral("color: palette(bright-text);"));
    confirmError_->setVisible(false);
    layout->addWidget(confirmError_);

    auto* row = new QHBoxLayout();
    auto* back = new QPushButton(tr("Back"), page);
    back->setObjectName(QStringLiteral("onboardingBackButton"));
    connect(back, &QPushButton::clicked, this, [this] { showPage(Page::Create); });
    row->addWidget(back);
    row->addStretch(1);
    auto* confirm = new QPushButton(tr("Confirm and save"), page);
    confirm->setObjectName(QStringLiteral("confirmPhraseButton"));
    confirm->setDefault(true);
    connect(confirm, &QPushButton::clicked, this, &OnboardingDialog::confirmPhrase);
    row->addWidget(confirm);
    layout->addLayout(row);
    layout->addStretch(1);
    return page;
}

QWidget* OnboardingDialog::buildRestorePage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Restore your identity"), page);
    title->setFont(headingFont(font()));
    layout->addWidget(title);
    layout->addWidget(bodyLabel(
        tr("Enter your 24-word recovery phrase separated by spaces. It is used only on this "
           "computer."),
        page));

    restoreView_ = new QPlainTextEdit(page);
    restoreView_->setObjectName(QStringLiteral("restorePhrase"));
    restoreView_->setPlaceholderText(tr("Enter the 24 words..."));
    restoreView_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    restoreView_->setMinimumHeight(130);
    layout->addWidget(restoreView_);

    restoreError_ = new QLabel(page);
    restoreError_->setObjectName(QStringLiteral("restoreError"));
    restoreError_->setStyleSheet(QStringLiteral("color: palette(bright-text);"));
    restoreError_->setVisible(false);
    layout->addWidget(restoreError_);

    auto* row = new QHBoxLayout();
    auto* back = new QPushButton(tr("Back"), page);
    back->setObjectName(QStringLiteral("onboardingBackButton"));
    connect(back, &QPushButton::clicked, this, [this] { showPage(Page::Welcome); });
    row->addWidget(back);
    row->addStretch(1);
    auto* restore = new QPushButton(tr("Restore and save"), page);
    restore->setObjectName(QStringLiteral("restoreButton"));
    restore->setDefault(true);
    connect(restore, &QPushButton::clicked, this, &OnboardingDialog::startRestore);
    row->addWidget(restore);
    layout->addLayout(row);
    layout->addStretch(1);
    return page;
}

QWidget* OnboardingDialog::buildDonePage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(12);
    layout->addStretch(1);

    auto* title = new QLabel(tr("Your identity is ready"), page);
    title->setFont(headingFont(font()));
    layout->addWidget(title);

    layout->addWidget(bodyLabel(tr("This is your public key. It is safe to share."), page));
    publicKeyLabel_ = new QLabel(page);
    publicKeyLabel_->setObjectName(QStringLiteral("identityPublicKey"));
    publicKeyLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    publicKeyLabel_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    publicKeyLabel_->setWordWrap(true);
    layout->addWidget(publicKeyLabel_);

    backendLabel_ = new QLabel(page);
    backendLabel_->setObjectName(QStringLiteral("identityBackend"));
    layout->addWidget(backendLabel_);

    auto* finish = new QPushButton(tr("Continue"), page);
    finish->setObjectName(QStringLiteral("onboardingFinishButton"));
    finish->setDefault(true);
    connect(finish, &QPushButton::clicked, this, &QDialog::accept);
    layout->addWidget(finish, 0, Qt::AlignRight);
    layout->addStretch(1);
    return page;
}

void OnboardingDialog::showPage(Page page) {
    pages_->setCurrentIndex(static_cast<int>(page));
}

void OnboardingDialog::startCreate() {
    QString error;
    QString phrase;
    if (!service_.create(&phrase, &error)) {
        welcomeError_->setText(error);
        welcomeError_->setVisible(true);
        return;
    }
    welcomeError_->setVisible(false);
    phrase_ = phrase;
    words_ = phrase_.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    phraseView_->setPlainText(phrase_);
    writtenCheck_->setChecked(false);
    continueButton_->setEnabled(false);
    showPage(Page::Create);
}

void OnboardingDialog::continueFromPhrase() {
    phraseView_->clear();
    confirmWord1_->clear();
    confirmWord2_->clear();
    confirmWord3_->clear();
    confirmError_->setVisible(false);
    showPage(Page::Confirm);
    confirmWord1_->setFocus();
}

void OnboardingDialog::confirmPhrase() {
    const auto matches = [this](int index, const QLineEdit* edit) {
        return index < words_.size() &&
               edit->text().trimmed().compare(words_.at(index), Qt::CaseInsensitive) == 0;
    };
    if (!matches(4, confirmWord1_) || !matches(12, confirmWord2_) || !matches(20, confirmWord3_)) {
        confirmError_->setText(tr("Those words do not match the phrase. Check your copy."));
        confirmError_->setVisible(true);
        return;
    }

    QString error;
    if (!service_.persist(&error)) {
        confirmError_->setText(error);
        confirmError_->setVisible(true);
        return;
    }
    confirmError_->setVisible(false);
    phrase_.fill(QLatin1Char(' '));
    words_.clear();
    publicKeyLabel_->setText(service_.publicKeyBase64Url());
    backendLabel_->setText(tr("Saved in: %1").arg(service_.backendName()));
    showPage(Page::Done);
}

void OnboardingDialog::startRestore() {
    QString error;
    if (!service_.restore(restoreView_->toPlainText(), &error)) {
        restoreError_->setText(error);
        restoreError_->setVisible(true);
        return;
    }
    if (!service_.persist(&error)) {
        restoreError_->setText(error);
        restoreError_->setVisible(true);
        return;
    }
    restoreError_->setVisible(false);
    restoreView_->clear();
    publicKeyLabel_->setText(service_.publicKeyBase64Url());
    backendLabel_->setText(tr("Saved in: %1").arg(service_.backendName()));
    showPage(Page::Done);
}

} // namespace huginn::ui

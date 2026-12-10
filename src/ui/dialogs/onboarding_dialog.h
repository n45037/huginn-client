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

#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;

namespace huginn::model {
class IdentityService;
}

namespace huginn::ui {

/// First-run identity creation or recovery. The phrase is shown once and
/// confirmed before the identity is written to the secure store.
class OnboardingDialog final : public QDialog {
    Q_OBJECT

public:
    explicit OnboardingDialog(model::IdentityService& service, QWidget* parent = nullptr);

private:
    enum class Page {
        Welcome,
        Create,
        Confirm,
        Restore,
        Done,
    };

    QWidget* buildWelcomePage();
    QWidget* buildCreatePage();
    QWidget* buildConfirmPage();
    QWidget* buildRestorePage();
    QWidget* buildDonePage();

    void showPage(Page page);
    void startCreate();
    void continueFromPhrase();
    void confirmPhrase();
    void startRestore();

    model::IdentityService& service_;
    QStackedWidget* pages_ = nullptr;

    QLabel* welcomeError_ = nullptr;
    QPlainTextEdit* phraseView_ = nullptr;
    QCheckBox* writtenCheck_ = nullptr;
    QPushButton* continueButton_ = nullptr;
    QLineEdit* confirmWord1_ = nullptr;
    QLineEdit* confirmWord2_ = nullptr;
    QLineEdit* confirmWord3_ = nullptr;
    QLabel* confirmError_ = nullptr;
    QPlainTextEdit* restoreView_ = nullptr;
    QLabel* restoreError_ = nullptr;
    QLabel* publicKeyLabel_ = nullptr;
    QLabel* backendLabel_ = nullptr;

    QString phrase_;
    QStringList words_;
};

} // namespace huginn::ui

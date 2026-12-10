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

#include "ui/dialogs/identity_dialog.h"

#include "model/identity_service.h"

#include <QClipboard>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace huginn::ui {

IdentityDialog::IdentityDialog(const model::IdentityService& service, QWidget* parent)
    : QDialog(parent), service_(service) {
    setObjectName(QStringLiteral("identityDialog"));
    setWindowTitle(tr("Identity"));
    setModal(true);
    resize(520, 260);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Your public key"), this);
    QFont titleFont = font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    auto* key = new QLabel(service_.publicKeyBase64Url(), this);
    key->setObjectName(QStringLiteral("identityPublicKey"));
    key->setTextInteractionFlags(Qt::TextSelectableByMouse);
    key->setWordWrap(true);
    key->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(key);

    auto* explanation = new QLabel(
        tr("This key is your portable identity on every Huginn nest. The recovery phrase and "
           "private key are never shown here."),
        this);
    explanation->setWordWrap(true);
    layout->addWidget(explanation);

    auto* backend = new QLabel(tr("Stored in: %1").arg(service_.backendName()), this);
    backend->setObjectName(QStringLiteral("identityBackend"));
    layout->addWidget(backend);

    layout->addStretch(1);

    auto* row = new QHBoxLayout();
    auto* copy = new QPushButton(tr("Copy public key"), this);
    copy->setObjectName(QStringLiteral("copyPublicKeyButton"));
    connect(copy, &QPushButton::clicked, this,
            [this] { QGuiApplication::clipboard()->setText(service_.publicKeyBase64Url()); });
    row->addWidget(copy);
    row->addStretch(1);
    auto* close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("identityCloseButton"));
    close->setDefault(true);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    row->addWidget(close);
    layout->addLayout(row);
}

} // namespace huginn::ui

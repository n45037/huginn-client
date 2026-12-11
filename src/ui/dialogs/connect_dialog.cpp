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

#include "ui/dialogs/connect_dialog.h"

#include "model/connection_service.h"

#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace huginn::ui {

ConnectDialog::ConnectDialog(model::ConnectionService& service, QWidget* parent)
    : QDialog(parent), service_(service) {
    setObjectName(QStringLiteral("connectDialog"));
    setWindowTitle(tr("Connect to a nest"));
    setModal(true);
    resize(560, 560);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Connect to a nest"), this);
    QFont titleFont = font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    auto* form = new QFormLayout();
    form->setSpacing(8);
    address_ = new QLineEdit(this);
    address_->setObjectName(QStringLiteral("nestAddress"));
    address_->setPlaceholderText(QStringLiteral("https://nest.example"));
    address_->setClearButtonEnabled(true);
    form->addRow(tr("Address"), address_);

    username_ = new QLineEdit(this);
    username_->setObjectName(QStringLiteral("registerUsername"));
    username_->setPlaceholderText(tr("Only needed for a new account"));
    username_->setClearButtonEnabled(true);
    form->addRow(tr("Username"), username_);

    inviteCode_ = new QLineEdit(this);
    inviteCode_->setObjectName(QStringLiteral("inviteCode"));
    inviteCode_->setPlaceholderText(tr("Only when the nest requires an invite"));
    inviteCode_->setClearButtonEnabled(true);
    form->addRow(tr("Invite code"), inviteCode_);
    layout->addLayout(form);

    auto* connectRow = new QHBoxLayout();
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("connectStatus"));
    status_->setWordWrap(true);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    connectRow->addWidget(status_, 1);
    connectButton_ = new QPushButton(tr("Connect"), this);
    connectButton_->setObjectName(QStringLiteral("connectButton"));
    connectButton_->setDefault(true);
    connectRow->addWidget(connectButton_);
    layout->addLayout(connectRow);

    auto* separator = new QFrame(this);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separator);

    auto* directoryTitle = new QLabel(tr("Directory"), this);
    QFont directoryFont = font();
    directoryFont.setBold(true);
    directoryTitle->setFont(directoryFont);
    layout->addWidget(directoryTitle);

    auto* searchRow = new QHBoxLayout();
    query_ = new QLineEdit(this);
    query_->setObjectName(QStringLiteral("directoryQuery"));
    query_->setPlaceholderText(tr("Search public nests"));
    query_->setClearButtonEnabled(true);
    searchRow->addWidget(query_, 1);
    searchButton_ = new QPushButton(tr("Search"), this);
    searchButton_->setObjectName(QStringLiteral("directorySearchButton"));
    searchRow->addWidget(searchButton_);
    layout->addLayout(searchRow);

    results_ = new QListWidget(this);
    results_->setObjectName(QStringLiteral("directoryResults"));
    results_->setAlternatingRowColors(true);
    layout->addWidget(results_, 1);

    directoryStatus_ = new QLabel(this);
    directoryStatus_->setObjectName(QStringLiteral("directoryStatus"));
    directoryStatus_->setWordWrap(true);
    layout->addWidget(directoryStatus_);

    auto* closeRow = new QHBoxLayout();
    closeRow->addStretch(1);
    auto* closeButton = new QPushButton(tr("Close"), this);
    closeButton->setObjectName(QStringLiteral("connectCloseButton"));
    closeRow->addWidget(closeButton);
    layout->addLayout(closeRow);

    if (service_.directoryOrigins().isEmpty()) {
        searchButton_->setEnabled(false);
        query_->setEnabled(false);
        directoryStatus_->setText(tr("No directory is configured. Direct addresses still work."));
    }

    connect(connectButton_, &QPushButton::clicked, this, &ConnectDialog::startConnect);
    connect(searchButton_, &QPushButton::clicked, this, &ConnectDialog::startSearch);
    connect(query_, &QLineEdit::returnPressed, this, &ConnectDialog::startSearch);
    connect(address_, &QLineEdit::returnPressed, this, &ConnectDialog::startConnect);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(results_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const QString url = item->data(Qt::UserRole).toString();
        if (!url.isEmpty()) {
            address_->setText(url);
            address_->setFocus();
        }
    });

    connect(&service_, &model::ConnectionService::connecting, this, [this](const QString& address) {
        status_->setStyleSheet(QString());
        status_->setText(tr("Connecting to %1…").arg(address));
        connectButton_->setEnabled(false);
    });
    connect(&service_, &model::ConnectionService::connected, this,
            [this](const model::ConnectResult& result) {
                status_->setText(
                    tr("Connected to %1 as %2.").arg(result.nestName, result.displayName));
                connectButton_->setEnabled(true);
                accept();
            });
    connect(&service_, &model::ConnectionService::failed, this,
            [this](const QString& message, const QString& code) {
                status_->setStyleSheet(QStringLiteral("color: palette(bright-text);"));
                status_->setText(message);
                connectButton_->setEnabled(true);
                if (code == QStringLiteral("not_registered") ||
                    code == QStringLiteral("username_taken")) {
                    username_->setFocus();
                } else if (code == QStringLiteral("registration_closed") ||
                           code == QStringLiteral("invalid_invite")) {
                    inviteCode_->setFocus();
                }
            });
    connect(&service_, &model::ConnectionService::directoryResults, this,
            [this](const QVector<model::DirectoryEntry>& entries) {
                results_->clear();
                for (const auto& entry : entries) {
                    auto* item = new QListWidgetItem(
                        QStringLiteral("%1 — %2").arg(entry.name, entry.url), results_);
                    item->setData(Qt::UserRole, entry.url);
                    QString tooltip = entry.description;
                    if (!entry.tags.isEmpty()) {
                        tooltip += tooltip.isEmpty() ? QString() : QStringLiteral("\n");
                        tooltip += entry.tags.join(QStringLiteral(", "));
                    }
                    item->setToolTip(tooltip);
                }
                directoryStatus_->setText(entries.isEmpty() ? tr("No nests matched.") : QString());
                searchButton_->setEnabled(true);
            });
    connect(&service_, &model::ConnectionService::directoryFailed, this,
            [this](const QString& message) {
                results_->clear();
                directoryStatus_->setText(message);
                searchButton_->setEnabled(true);
            });
}

void ConnectDialog::setAddress(const QString& address) {
    address_->setText(address);
    address_->setFocus();
}

void ConnectDialog::startConnect() {
    const QString address = address_->text().trimmed();
    if (address.isEmpty()) {
        status_->setStyleSheet(QStringLiteral("color: palette(bright-text);"));
        status_->setText(tr("Enter a nest address."));
        address_->setFocus();
        return;
    }
    connectButton_->setEnabled(false);
    status_->setStyleSheet(QString());
    status_->setText(tr("Connecting…"));
    service_.connectToNest(address, username_->text(), inviteCode_->text());
}

void ConnectDialog::startSearch() {
    if (service_.directoryOrigins().isEmpty()) {
        return;
    }
    searchButton_->setEnabled(false);
    directoryStatus_->setText(tr("Searching…"));
    service_.searchDirectory(query_->text());
}

} // namespace huginn::ui

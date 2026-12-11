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

#include "ui/notifier.h"

#include <QApplication>
#include <QIcon>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QWidget>

namespace huginn::ui {

Notifier::Notifier(QObject* parent) : QObject(parent) {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    QIcon icon = QApplication::windowIcon();
    if (icon.isNull()) {
        icon = QApplication::style()->standardIcon(QStyle::SP_MessageBoxInformation);
    }
    tray_ = new QSystemTrayIcon(icon, this);
    tray_->setToolTip(QStringLiteral("Huginn Client"));
    tray_->show();
    connect(tray_, &QSystemTrayIcon::messageClicked, this, [] {
        if (auto* window = QApplication::activeWindow()) {
            window->raise();
            window->activateWindow();
        }
    });
}

Notifier::~Notifier() {
    if (tray_ != nullptr) {
        tray_->hide();
    }
}

bool Notifier::available() const {
    return tray_ != nullptr;
}

void Notifier::show(const QString& title, const QString& body) {
    if (tray_ == nullptr) {
        return;
    }
    tray_->showMessage(title, body, QSystemTrayIcon::Information, 6000);
}

} // namespace huginn::ui

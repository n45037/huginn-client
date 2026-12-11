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
#include <QVector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace huginn::model {
class ConnectionService;
struct DirectoryEntry;
} // namespace huginn::model

namespace huginn::ui {

/// Connects to a nest by address or through a configured flock directory. The
/// dialog never performs network calls itself; it drives `ConnectionService`.
class ConnectDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ConnectDialog(model::ConnectionService& service, QWidget* parent = nullptr);

    void setAddress(const QString& address);

private:
    void startConnect();
    void startSearch();

    model::ConnectionService& service_;
    QLineEdit* address_ = nullptr;
    QLineEdit* username_ = nullptr;
    QLineEdit* inviteCode_ = nullptr;
    QPushButton* connectButton_ = nullptr;
    QLabel* status_ = nullptr;
    QLineEdit* query_ = nullptr;
    QPushButton* searchButton_ = nullptr;
    QListWidget* results_ = nullptr;
    QLabel* directoryStatus_ = nullptr;
};

} // namespace huginn::ui

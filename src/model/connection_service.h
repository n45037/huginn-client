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

#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace huginn::model {

struct ConnectResult {
    QString nestId;
    QString nestName;
    QString userId;
    QString displayName;
    QString address;
};

struct DirectoryEntry {
    QString name;
    QString description;
    QString url;
    QStringList tags;
};

/// The Connect dialog's contract. The core implementation owns the network and
/// authentication; the dialog only renders results and error text.
class ConnectionService : public QObject {
    Q_OBJECT

public:
    explicit ConnectionService(QObject* parent = nullptr) : QObject(parent) {}
    ~ConnectionService() override = default;

    [[nodiscard]] virtual QStringList directoryOrigins() const = 0;

    virtual void connectToNest(const QString& address, const QString& username,
                               const QString& inviteCode) = 0;
    virtual void searchDirectory(const QString& query) = 0;

signals:
    void connecting(const QString& address);
    void connected(const huginn::model::ConnectResult& result);
    void failed(const QString& message, const QString& code);
    void directoryResults(const QVector<huginn::model::DirectoryEntry>& entries);
    void directoryFailed(const QString& message);
};

} // namespace huginn::model

Q_DECLARE_METATYPE(huginn::model::ConnectResult)
Q_DECLARE_METATYPE(QVector<huginn::model::DirectoryEntry>)

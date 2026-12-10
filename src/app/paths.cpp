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

#include "app/paths.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QtGlobal>

namespace huginn::paths {

QString configPath() {
    if (qEnvironmentVariableIsSet("HUGINN_CONFIG")) {
        return qEnvironmentVariable("HUGINN_CONFIG");
    }
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(directory).filePath(QStringLiteral("config.toml"));
}

QString dataDir() {
    if (qEnvironmentVariableIsSet("HUGINN_DATA_DIR")) {
        return qEnvironmentVariable("HUGINN_DATA_DIR");
    }
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}

bool ensureDataDir(const QString& path, QString* error) {
    if (path.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("the data directory path is empty");
        }
        return false;
    }

    QDir directory(path);
    if (!directory.mkpath(QStringLiteral("."))) {
        if (error != nullptr) {
            *error = QStringLiteral("cannot create the data directory %1").arg(path);
        }
        return false;
    }

#ifndef Q_OS_WIN
    const QFile::Permissions ownerOnly = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
    if (!QFile::setPermissions(path, ownerOnly)) {
        if (error != nullptr) {
            *error = QStringLiteral("cannot restrict permissions on %1").arg(path);
        }
        return false;
    }
#endif

    return true;
}

} // namespace huginn::paths

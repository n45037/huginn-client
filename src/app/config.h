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

#include <QString>
#include <QStringList>

namespace huginn {

struct Config {
    QString configPath;
    QString dataDir;
    QString logFilter = QStringLiteral("info");
    QString theme = QStringLiteral("dark");
    QString keyStore = QStringLiteral("keychain");
    QStringList flocks;
    bool notificationsDesktop = true;

    /// Loads defaults, then the TOML file, then environment overrides.
    /// Non-fatal problems are appended to `warning`; the returned config is
    /// always usable.
    [[nodiscard]] static Config load(QString* warning = nullptr);
};

} // namespace huginn

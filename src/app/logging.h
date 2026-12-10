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

namespace huginn::logging {

/// Installs the stderr message handler. `level` is one of debug, info,
/// warning, or critical.
void initialize(const QString& level);

/// Restores the previous Qt message handler.
void shutdown();

/// Removes bearer tokens, token fields, and token query parameters from a
/// message. This is used by the handler and by tests.
[[nodiscard]] QString redact(const QString& message);

} // namespace huginn::logging

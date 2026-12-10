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

#include "core/build_info.h"

#include <QtCore/qglobal.h>

namespace huginn::build_info {

QString clientVersion() {
    return QStringLiteral(HUGINN_CLIENT_VERSION);
}

QString specVersion() {
    return QStringLiteral(HUGINN_SPEC_VERSION);
}

QString qtVersion() {
    return QString::fromLatin1(qVersion());
}

QString summary() {
    return QStringLiteral("Huginn Client %1, Qt %2, huginn-protocol %3")
        .arg(clientVersion(), qtVersion(), specVersion());
}

} // namespace huginn::build_info

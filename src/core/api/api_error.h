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

namespace huginn::api {

/// A typed API failure. It never retains the response body, a token, a signature,
/// or a challenge.
struct ApiError {
    int status = 0;
    QString code;
    QString message;
    QString requestId;
    int retryAfterMs = 0;

    [[nodiscard]] bool isError() const { return !code.isEmpty(); }
};

} // namespace huginn::api

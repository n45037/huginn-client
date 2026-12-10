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

#include <memory>

namespace huginn::voice {

/// The media engine boundary. C02 chooses the implementation; C10 implements
/// the session controller on top of it.
class VoiceEngine {
public:
    virtual ~VoiceEngine() = default;

    [[nodiscard]] virtual bool available() const = 0;
    [[nodiscard]] virtual QString backendName() const = 0;
};

/// Returns the engine selected at build time. Without the `voice` feature this
/// is the null engine, which reports itself as unavailable.
[[nodiscard]] std::unique_ptr<VoiceEngine> create_voice_engine();

} // namespace huginn::voice

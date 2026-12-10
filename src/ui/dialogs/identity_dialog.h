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

namespace huginn::model {
class IdentityService;
}

namespace huginn::ui {

/// Shows the public half of the identity. It never shows the seed or phrase.
class IdentityDialog final : public QDialog {
    Q_OBJECT

public:
    explicit IdentityDialog(const model::IdentityService& service, QWidget* parent = nullptr);

private:
    const model::IdentityService& service_;
};

} // namespace huginn::ui

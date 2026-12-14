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

#include <QLineEdit>
#include <QString>

namespace huginn::ui {

/// A read-only field that turns the next key chord into portable
/// QKeySequence text. Escape cancels, Backspace or Delete clears, and the
/// field rejects modifier-only or system-reserved combinations.
class HotkeyCaptureEdit final : public QLineEdit {
    Q_OBJECT

public:
    explicit HotkeyCaptureEdit(QWidget* parent = nullptr);

    [[nodiscard]] QString sequence() const;
    void setSequence(const QString& sequence);

signals:
    void sequenceChanged(const QString& sequence);
    void rejected(const QString& reason);

protected:
    void keyPressEvent(QKeyEvent* event) override;
};

} // namespace huginn::ui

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

#include "model/settings.h"

#include <QDialog>

class QListWidget;
class QPushButton;

namespace huginn::ui {

/// Lists saved nests. It emits connect and remove intents; the app owns the
/// session and the Connect dialog.
class BookmarksDialog final : public QDialog {
    Q_OBJECT

public:
    explicit BookmarksDialog(const huginn::model::BookmarkList& bookmarks,
                             QWidget* parent = nullptr);

signals:
    void connectRequested(const QString& url);
    void removeRequested(const QString& url);

private:
    [[nodiscard]] QString selectedUrl() const;
    void removeSelected();

    QListWidget* list_ = nullptr;
    QPushButton* connectButton_ = nullptr;
    QPushButton* removeButton_ = nullptr;
};

} // namespace huginn::ui

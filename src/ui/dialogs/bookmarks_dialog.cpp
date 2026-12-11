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

#include "ui/dialogs/bookmarks_dialog.h"

#include <QDialogButtonBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace huginn::ui {

BookmarksDialog::BookmarksDialog(const huginn::model::BookmarkList& bookmarks, QWidget* parent)
    : QDialog(parent) {
    setObjectName(QStringLiteral("bookmarksDialog"));
    setWindowTitle(tr("Bookmarks"));
    setModal(true);
    resize(520, 380);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(10);

    auto* title = new QLabel(tr("Bookmarks"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    if (titleFont.pixelSize() > 0) {
        titleFont.setPixelSize(titleFont.pixelSize() + 4);
    } else {
        titleFont.setPointSize(qMax(10, titleFont.pointSize() + 2));
    }
    title->setFont(titleFont);
    layout->addWidget(title);

    auto* hint = new QLabel(tr("A nest is added here after a successful connection. Connect from a "
                               "bookmark or remove it from this list."),
                            this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("bookmarkList"));
    list_->setAlternatingRowColors(true);
    for (const auto& bookmark : bookmarks) {
        auto* item = new QListWidgetItem(
            bookmark.displayName.isEmpty() ? bookmark.url : bookmark.displayName, list_);
        item->setData(Qt::UserRole, bookmark.url);
        if (!bookmark.displayName.isEmpty()) {
            item->setToolTip(bookmark.url);
        }
    }
    layout->addWidget(list_, 1);

    auto* row = new QHBoxLayout();
    connectButton_ = new QPushButton(tr("Connect"), this);
    connectButton_->setObjectName(QStringLiteral("bookmarkConnectButton"));
    removeButton_ = new QPushButton(tr("Remove"), this);
    removeButton_->setObjectName(QStringLiteral("bookmarkRemoveButton"));
    row->addWidget(connectButton_);
    row->addWidget(removeButton_);
    row->addStretch(1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    row->addWidget(buttons);
    layout->addLayout(row);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) {
        if (!selectedUrl().isEmpty()) {
            const QString url = selectedUrl();
            accept();
            emit connectRequested(url);
        }
    });
    connect(connectButton_, &QPushButton::clicked, this, [this] {
        const QString url = selectedUrl();
        if (!url.isEmpty()) {
            accept();
            emit connectRequested(url);
        }
    });
    connect(removeButton_, &QPushButton::clicked, this, &BookmarksDialog::removeSelected);
    if (list_->count() == 0) {
        connectButton_->setEnabled(false);
        removeButton_->setEnabled(false);
    }
}

QString BookmarksDialog::selectedUrl() const {
    const auto* item = list_->currentItem();
    return item == nullptr ? QString() : item->data(Qt::UserRole).toString();
}

void BookmarksDialog::removeSelected() {
    const QString url = selectedUrl();
    if (url.isEmpty()) {
        return;
    }
    delete list_->takeItem(list_->currentRow());
    removeButton_->setEnabled(list_->count() > 0);
    connectButton_->setEnabled(list_->count() > 0);
    emit removeRequested(url);
}

} // namespace huginn::ui

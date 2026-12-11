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

#include "ui/tree/member_list_delegate.h"

#include "model/member_list_model.h"

#include <QApplication>
#include <QColor>
#include <QPainter>
#include <QStyleOptionViewItem>

#include <algorithm>

namespace huginn::ui {

MemberListDelegate::MemberListDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void MemberListDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                               const QModelIndex& index) const {
    QStyleOptionViewItem viewOption(option);
    initStyleOption(&viewOption, index);

    const auto kind = static_cast<huginn::model::MemberListModel::Kind>(
        index.data(huginn::model::MemberListModel::KindRole).toInt());
    if (kind == huginn::model::MemberListModel::Header) {
        QFont font = viewOption.font;
        font.setBold(true);
        viewOption.font = font;
        viewOption.text = index.data(Qt::DisplayRole).toString().toUpper();
    } else {
        const QString colorName =
            index.data(huginn::model::MemberListModel::RoleColorRole).toString();
        const QColor color(colorName);
        if (!colorName.isEmpty() && color.isValid()) {
            viewOption.palette.setColor(QPalette::Text, color);
        }
    }

    QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &viewOption, painter);
}

} // namespace huginn::ui

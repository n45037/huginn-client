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

#include "ui/chat/chat_delegate.h"

#include "model/chat_model.h"

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QTextDocument>

#include <algorithm>

namespace huginn::ui {
namespace {

QString rowHtml(const QModelIndex& index, const QPalette& palette) {
    const QString time = index.data(huginn::model::ChatModel::TimeRole).toString();
    const QString author = index.data(huginn::model::ChatModel::AuthorRole).toString();
    const QString content = index.data(huginn::model::ChatModel::ContentRole).toString();
    const bool edited = index.data(huginn::model::ChatModel::EditedRole).toBool();
    const bool pending = index.data(huginn::model::ChatModel::PendingRole).toBool();
    const bool failed = index.data(huginn::model::ChatModel::FailedRole).toBool();
    const QColor muted = palette.color(QPalette::PlaceholderText);
    const QColor text = palette.text().color();

    QString suffix;
    if (edited) {
        suffix += QStringLiteral(" <span style=\"color:%1\">(edited)</span>").arg(muted.name());
    }
    if (pending) {
        suffix += QStringLiteral(" <span style=\"color:%1\">sending…</span>").arg(muted.name());
    }
    if (failed) {
        suffix += QStringLiteral(" <span style=\"color:%1\">not sent</span>")
                      .arg(palette.color(QPalette::BrightText).name());
    }

    return QStringLiteral("<span style=\"color:%1\">%2</span> "
                          "<b style=\"color:%3\">%4</b>: %5%6")
        .arg(muted.name(), time.toHtmlEscaped(), text.name(), author.toHtmlEscaped(),
             content.toHtmlEscaped(), suffix);
}

int layoutHeight(const QModelIndex& index, const QStyleOptionViewItem& option, int width) {
    if (!index.isValid()) {
        return 0;
    }
    QTextDocument document;
    document.setDefaultFont(option.font);
    document.setDocumentMargin(0);
    document.setHtml(rowHtml(index, option.palette));
    document.setTextWidth(std::max(1, width));
    return static_cast<int>(document.size().height()) + 4;
}

} // namespace

ChatDelegate::ChatDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void ChatDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                         const QModelIndex& index) const {
    painter->save();
    painter->setClipRect(option.rect);
    if ((option.state & QStyle::State_Selected) != 0) {
        painter->fillRect(option.rect, option.palette.highlight());
    }
    QTextDocument document;
    document.setDefaultFont(option.font);
    document.setDocumentMargin(0);
    document.setHtml(rowHtml(index, option.palette));
    document.setTextWidth(option.rect.width() - 8);
    painter->translate(option.rect.topLeft() + QPoint(4, 2));
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette = option.palette;
    document.documentLayout()->draw(painter, context);
    painter->restore();
}

QSize ChatDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    const int width = option.rect.width() > 0 ? option.rect.width() : 600;
    return {width, layoutHeight(index, option, width - 8)};
}

} // namespace huginn::ui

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

#include "ui/tree/channel_tree_delegate.h"

#include "model/channel_tree_model.h"

#include <QApplication>
#include <QPainter>
#include <QStyle>

namespace huginn::ui {
namespace {

constexpr int kRowHeight = 24;
constexpr int kTwoLineHeight = 38;
constexpr int kParticipantHeight = 22;
constexpr int kSpeakingDot = 7;

QFont roomFont(const QFont& base) {
    QFont font = base;
    font.setBold(true);
    return font;
}

} // namespace

ChannelTreeDelegate::ChannelTreeDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void ChannelTreeDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                                const QModelIndex& index) const {
    using huginn::model::ChannelTreeModel;
    painter->save();
    painter->setClipRect(option.rect);

    const bool selected = (option.state & QStyle::State_Selected) != 0;
    const QPalette& palette = option.palette;
    if (selected) {
        painter->fillRect(option.rect, palette.highlight());
    }

    const auto kind =
        static_cast<ChannelTreeModel::Kind>(index.data(ChannelTreeModel::KindRole).toInt());
    const QColor textColor = selected ? palette.highlightedText().color() : palette.text().color();
    const QColor secondary =
        selected ? palette.highlightedText().color() : palette.color(QPalette::PlaceholderText);

    QRect content = option.rect.adjusted(4, 0, -6, 0);
    if (index.column() == 1) {
        const int unread = index.data(ChannelTreeModel::UnreadCountRole).toInt();
        if (unread > 0) {
            QFont font = option.font;
            font.setBold(true);
            painter->setFont(font);
            painter->setPen(textColor);
            painter->drawText(content, Qt::AlignRight | Qt::AlignVCenter, QString::number(unread));
        }
        painter->restore();
        return;
    }

    if (kind == ChannelTreeModel::Kind::Participant) {
        const bool speaking = index.data(ChannelTreeModel::SpeakingRole).toBool();
        const bool muted = index.data(ChannelTreeModel::SelfMuteRole).toBool() ||
                           index.data(ChannelTreeModel::ServerMuteRole).toBool();
        const bool deafened = index.data(ChannelTreeModel::SelfDeafRole).toBool() ||
                              index.data(ChannelTreeModel::ServerDeafRole).toBool();
        QColor dot = palette.color(QPalette::PlaceholderText);
        dot.setAlpha(90);
        if (speaking) {
            dot = QColor(QStringLiteral("#3fa34d"));
        } else if (muted || deafened) {
            dot = palette.color(QPalette::PlaceholderText);
            dot.setAlpha(180);
        }
        painter->setPen(Qt::NoPen);
        painter->setBrush(dot);
        const int dotTop = content.center().y() - kSpeakingDot / 2;
        painter->drawEllipse(QRect(content.left(), dotTop, kSpeakingDot, kSpeakingDot));

        QFont nameFont = option.font;
        if (speaking) {
            nameFont.setBold(true);
        }
        painter->setFont(nameFont);
        painter->setPen(speaking ? QColor(QStringLiteral("#3fa34d")) : textColor);
        const QString name = index.data(ChannelTreeModel::NameRole).toString();
        const int textLeft = content.left() + kSpeakingDot + 7;
        const int badgeWidth = (muted || deafened) ? 76 : 0;
        const QRect nameRect(textLeft, content.top(),
                             content.width() - (textLeft - content.left()) - badgeWidth,
                             content.height());
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(name, Qt::ElideRight, nameRect.width()));

        if (muted || deafened) {
            QFont badgeFont = option.font;
            badgeFont.setPointSize(qMax(7, option.font.pointSize() - 2));
            painter->setFont(badgeFont);
            painter->setPen(secondary);
            QString badge = muted ? tr("muted") : QString();
            if (deafened) {
                badge = badge.isEmpty() ? tr("deaf") : badge + QStringLiteral(" · ") + tr("deaf");
            }
            painter->drawText(content, Qt::AlignRight | Qt::AlignVCenter, badge);
        }
        painter->restore();
        return;
    }

    int textLeft = content.left();
    if (kind != ChannelTreeModel::Kind::Room) {
        const QIcon icon = QApplication::style()->standardIcon(
            kind == ChannelTreeModel::Kind::Voice ? QStyle::SP_MediaVolume : QStyle::SP_FileIcon);
        icon.paint(painter, QRect(content.left(), content.center().y() - 8, 16, 16));
        textLeft += 22;
    }

    const QString name = index.data(ChannelTreeModel::NameRole).toString();
    const QString topic = index.data(ChannelTreeModel::TopicRole).toString();
    const bool mentioned = index.data(ChannelTreeModel::MentionedRole).toBool();

    QFont nameFont = kind == ChannelTreeModel::Kind::Room ? roomFont(option.font) : option.font;
    if (mentioned) {
        nameFont.setBold(true);
    }
    painter->setFont(nameFont);
    painter->setPen(mentioned && !selected ? palette.highlight().color() : textColor);
    const QRect nameRect(textLeft, content.top(), content.width() - (textLeft - content.left()),
                         topic.isEmpty() ? content.height() : kRowHeight);
    painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                      option.fontMetrics.elidedText(name, Qt::ElideRight, nameRect.width()));

    if (!topic.isEmpty()) {
        painter->setFont(option.font);
        painter->setPen(secondary);
        const QRect topicRect(textLeft, content.top() + kRowHeight,
                              content.width() - (textLeft - content.left()),
                              kTwoLineHeight - kRowHeight);
        painter->drawText(topicRect, Qt::AlignLeft | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(topic, Qt::ElideRight, topicRect.width()));
    }
    painter->restore();
}

QSize ChannelTreeDelegate::sizeHint(const QStyleOptionViewItem& option,
                                    const QModelIndex& index) const {
    using huginn::model::ChannelTreeModel;
    const auto kind =
        static_cast<ChannelTreeModel::Kind>(index.data(ChannelTreeModel::KindRole).toInt());
    if (kind == ChannelTreeModel::Kind::Participant) {
        return {option.rect.width(), kParticipantHeight};
    }
    const QString topic = index.data(ChannelTreeModel::TopicRole).toString();
    return {option.rect.width(), topic.isEmpty() ? kRowHeight : kTwoLineHeight};
}

} // namespace huginn::ui

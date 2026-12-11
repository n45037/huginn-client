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

#include "ui/theme.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QPalette>
#include <QStyleFactory>

namespace huginn::ui {
namespace {

QString styleSheet(const ThemeColors& colors) {
    return QStringLiteral(
               "QMainWindow, QDialog { background: %1; }"
               "QToolBar { background: %2; border: 0; border-bottom: 1px solid %3; "
               "  padding: 3px; spacing: 4px; }"
               "QToolBar::separator { background: %3; width: 1px; margin: 4px 6px; }"
               "QToolButton { border: 1px solid transparent; border-radius: 4px; "
               "  padding: 4px 8px; color: %4; }"
               "QToolButton:hover { background: %5; border-color: %3; }"
               "QToolButton:pressed { background: %6; }"
               "QToolButton:disabled { color: %7; }"
               "QTreeWidget, QTextBrowser, QPlainTextEdit { background: %2; color: %4; "
               "  border: 1px solid %3; }"
               "QTreeWidget::item { padding: 2px 4px; }"
               "QTreeWidget::item:selected { background: %6; color: %8; }"
               "QTabWidget::pane { border: 0; border-top: 1px solid %3; background: %2; }"
               "QTabBar::tab { background: %1; color: %7; border: 1px solid %3; "
               "  border-bottom: 0; padding: 6px 12px; margin-right: 2px; }"
               "QTabBar::tab:selected { background: %2; color: %4; }"
               "QPlainTextEdit { border: 1px solid %3; border-radius: 4px; padding: 4px; }"
               "QStatusBar { background: %2; border-top: 1px solid %3; }"
               "QStatusBar QLabel { color: %7; padding: 0 6px; }"
               "QFrame#voiceStrip { background: %1; border-top: 1px solid %3; }"
               "QLabel#connectionPrompt { color: %7; }"
               "QLabel#welcomeTitle { color: %4; }"
               "QLabel#welcomeText, QLabel#typingLine { color: %7; }"
               "QLabel#nestBadge { color: %7; padding: 4px 8px; }")
        .arg(colors.window.name(), colors.panel.name(), colors.border.name(), colors.text.name(),
             colors.selection.name(), colors.accent.name(), colors.secondary.name(),
             colors.selectionText.name());
}

} // namespace

ThemeMode themeModeFromString(const QString& value) {
    return value.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0 ? ThemeMode::Light
                                                                            : ThemeMode::Dark;
}

QString themeName(ThemeMode mode) {
    return mode == ThemeMode::Light ? QStringLiteral("light") : QStringLiteral("dark");
}

ThemeColors themeColors(ThemeMode mode) {
    if (mode == ThemeMode::Light) {
        return {QColor(0xf0, 0xf0, 0xf0), QColor(0xff, 0xff, 0xff), QColor(0x1a, 0x1a, 0x1a),
                QColor(0x6b, 0x6b, 0x6b), QColor(0x3c, 0x7f, 0xb1), QColor(0xff, 0xff, 0xff),
                QColor(0x2f, 0x6f, 0xa7), QColor(0x05, 0x63, 0xc1), QColor(0xc8, 0xc8, 0xc8),
                QColor(0xfa, 0xea, 0xa6), QColor(0x3f, 0xa3, 0x4d), QColor(0xb3, 0x26, 0x1e)};
    }
    return {QColor(0x2b, 0x2b, 0x2b), QColor(0x32, 0x32, 0x32), QColor(0xdc, 0xdc, 0xdc),
            QColor(0x9a, 0x9a, 0x9a), QColor(0x2f, 0x5d, 0x8a), QColor(0xff, 0xff, 0xff),
            QColor(0x4a, 0x90, 0xd9), QColor(0x7a, 0xb4, 0xf0), QColor(0x4a, 0x4a, 0x4a),
            QColor(0x5a, 0x4a, 0x12), QColor(0x4f, 0xc2, 0x5e), QColor(0xf2, 0x8b, 0x82)};
}

void applyTheme(QApplication& application, ThemeMode mode) {
    application.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
#if defined(Q_OS_MACOS)
    // The offscreen platform reports the missing "Sans Serif" alias and pays a
    // large font-alias population cost on every start. The native macOS font is
    // a real family; use Helvetica only for the offscreen alias.
    if (font.family().contains(QStringLiteral("Sans Serif"))) {
        font.setFamily(QStringLiteral("Helvetica"));
    }
    font.setPixelSize(13);
#elif defined(Q_OS_WIN)
    font.setPointSize(9);
#else
    font.setPointSize(10);
#endif
    application.setFont(font);

    const ThemeColors colors = themeColors(mode);
    QPalette palette;
    palette.setColor(QPalette::Window, colors.window);
    palette.setColor(QPalette::WindowText, colors.text);
    palette.setColor(QPalette::Base, colors.panel);
    palette.setColor(QPalette::AlternateBase, colors.window);
    palette.setColor(QPalette::Text, colors.text);
    palette.setColor(QPalette::Button, colors.window);
    palette.setColor(QPalette::ButtonText, colors.text);
    palette.setColor(QPalette::BrightText, colors.error);
    palette.setColor(QPalette::Highlight, colors.selection);
    palette.setColor(QPalette::HighlightedText, colors.selectionText);
    palette.setColor(QPalette::Link, colors.link);
    palette.setColor(QPalette::LinkVisited, colors.link);
    palette.setColor(QPalette::ToolTipBase, colors.panel);
    palette.setColor(QPalette::ToolTipText, colors.text);
    palette.setColor(QPalette::PlaceholderText, colors.secondary);
    palette.setColor(QPalette::Disabled, QPalette::Text, colors.secondary);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, colors.secondary);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, colors.secondary);
    application.setPalette(palette);

    application.setStyleSheet(styleSheet(colors));
}

} // namespace huginn::ui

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

#include "ui/widgets/hotkey_capture_edit.h"

#include "model/hotkeys.h"

#include <QKeyEvent>
#include <QKeySequence>

namespace huginn::ui {
namespace {

bool isModifierKey(Qt::Key key) {
    switch (key) {
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_AltGr:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_ScrollLock:
    case Qt::Key_unknown:
        return true;
    default:
        return false;
    }
}

QString canonicalSequence(const QKeyCombination& combination) {
    return QKeySequence(combination).toString(QKeySequence::PortableText);
}

} // namespace

HotkeyCaptureEdit::HotkeyCaptureEdit(QWidget* parent) : QLineEdit(parent) {
    setReadOnly(true);
    setPlaceholderText(tr("Not set"));
    setClearButtonEnabled(false);
}

QString HotkeyCaptureEdit::sequence() const {
    return text();
}

void HotkeyCaptureEdit::setSequence(const QString& sequence) {
    const QString trimmed = sequence.trimmed();
    if (trimmed.isEmpty()) {
        clear();
        return;
    }
    const QKeySequence parsed = QKeySequence::fromString(trimmed, QKeySequence::PortableText);
    setText(parsed.isEmpty() ? trimmed : parsed.toString(QKeySequence::PortableText));
}

void HotkeyCaptureEdit::keyPressEvent(QKeyEvent* event) {
    if (event->isAutoRepeat()) {
        event->accept();
        return;
    }

    const Qt::Key key = static_cast<Qt::Key>(event->key());
    if (key == Qt::Key_Escape) {
        // Keep the current binding and leave the field; the dialog stays open.
        clearFocus();
        event->accept();
        return;
    }
    if (isModifierKey(key)) {
        // Wait for the real key of the chord instead of reporting an error for
        // every modifier press.
        event->accept();
        return;
    }
    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        if (!text().isEmpty()) {
            clear();
            emit sequenceChanged(QString());
        }
        event->accept();
        return;
    }

    const Qt::KeyboardModifiers modifiers =
        event->modifiers() &
        (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
    const QKeyCombination combination(modifiers, key);
    if (!model::isValidGlobalHotkey(combination)) {
        emit rejected(tr("Use Ctrl or Alt with a letter, digit, function key, or navigation "
                         "key. The Windows key and Shift alone are reserved."));
        event->accept();
        return;
    }

    const QString canonical = canonicalSequence(combination);
    if (canonical.isEmpty()) {
        emit rejected(tr("That key combination cannot be stored."));
        event->accept();
        return;
    }
    if (canonical != text()) {
        setText(canonical);
        emit sequenceChanged(canonical);
    }
    event->accept();
}

} // namespace huginn::ui

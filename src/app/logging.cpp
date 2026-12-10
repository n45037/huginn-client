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

#include "app/logging.h"

#include <QDateTime>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>

#include <cstddef>
#include <cstdio>
#include <cstdlib>

namespace huginn::logging {
namespace {

int minimumLevel = 1; // info
QMutex mutex;
QtMessageHandler previousHandler = nullptr;

QString levelName(QtMsgType type) {
    switch (type) {
    case QtDebugMsg:
        return QStringLiteral("debug");
    case QtInfoMsg:
        return QStringLiteral("info");
    case QtWarningMsg:
        return QStringLiteral("warning");
    case QtCriticalMsg:
        return QStringLiteral("critical");
    case QtFatalMsg:
        return QStringLiteral("fatal");
    }
    return QStringLiteral("unknown");
}

int levelValue(QtMsgType type) {
    switch (type) {
    case QtDebugMsg:
        return 0;
    case QtInfoMsg:
        return 1;
    case QtWarningMsg:
        return 2;
    case QtCriticalMsg:
        return 3;
    case QtFatalMsg:
        return 4;
    }
    return 1;
}

void messageHandler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    if (levelValue(type) < minimumLevel) {
        return;
    }

    const QString line = QStringLiteral("%1 [%2] %3\n")
                             .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),
                                  levelName(type), redact(message));
    const QByteArray bytes = line.toUtf8();
    {
        const QMutexLocker locker(&mutex);
        std::fwrite(bytes.constData(), 1, static_cast<std::size_t>(bytes.size()), stderr);
        std::fflush(stderr);
    }

    if (type == QtFatalMsg) {
        std::abort();
    }
    Q_UNUSED(context)
}

} // namespace

void initialize(const QString& level) {
    const QString normalized = level.toLower();
    if (normalized == QStringLiteral("debug")) {
        minimumLevel = 0;
    } else if (normalized == QStringLiteral("warning")) {
        minimumLevel = 2;
    } else if (normalized == QStringLiteral("critical")) {
        minimumLevel = 3;
    } else {
        minimumLevel = 1;
    }

    if (previousHandler == nullptr) {
        previousHandler = qInstallMessageHandler(messageHandler);
    }
}

void shutdown() {
    if (previousHandler != nullptr) {
        qInstallMessageHandler(previousHandler);
        previousHandler = nullptr;
    }
}

QString redact(const QString& message) {
    QString result = message;

    static const QRegularExpression bearer(
        QString::fromLatin1(R"re((Bearer\s+)[A-Za-z0-9._~+/=-]{8,})re"));
    static const QRegularExpression tokenField(QString::fromLatin1(
        R"re((?i)("?(?:access_token|refresh_token|resume_token|signature|challenge|password)"?\s*[:=]\s*"?)[^"\s,}&<>]+)re"));
    static const QRegularExpression tokenQuery(
        QString::fromLatin1(R"re((?i)([?&](?:token|access_token|refresh_token)=)[^&\s]+)re"));

    result.replace(bearer, QStringLiteral("\\1<redacted>"));
    result.replace(tokenQuery, QStringLiteral("\\1<redacted>"));
    result.replace(tokenField, QStringLiteral("\\1<redacted>"));
    return result;
}

} // namespace huginn::logging

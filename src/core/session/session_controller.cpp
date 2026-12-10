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

#include "core/session/session_controller.h"

#include <QDir>
#include <QJsonDocument>
#include <QTimer>
#include <QUuid>

#include <algorithm>

namespace huginn::session {
namespace {

constexpr int kOutboxBaseDelayMs = 1000;
constexpr int kOutboxMaximumDelayMs = 60000;

QUrl endpoint(const QUrl& base, const QString& path) {
    QUrl url = base;
    QString basePath = url.path();
    while (basePath.endsWith(QLatin1Char('/'))) {
        basePath.chop(1);
    }
    url.setPath(basePath + path);
    url.setQuery(QString());
    url.setFragment(QString());
    return url;
}

} // namespace

SessionController::SessionController(QString dataDir, QObject* parent)
    : QObject(parent), dataDir_(std::move(dataDir)), outboxTimer_(new QTimer(this)) {
    outboxTimer_->setSingleShot(true);
    connect(outboxTimer_, &QTimer::timeout, this, &SessionController::flushOutbox);

    connect(&gateway_, &gateway::GatewayClient::stateChanged, this,
            [this](model::ConnectionState state) {
                emit stateChanged(state);
                if (state == model::ConnectionState::Online) {
                    flushOutbox();
                }
            });
    connect(&gateway_, &gateway::GatewayClient::reconnecting, this,
            &SessionController::reconnecting);
    connect(&gateway_, &gateway::GatewayClient::dispatch, this,
            [this](qint64 sequence, const QString& event, const QJsonObject& data) {
                persistDispatch(sequence, event, data);
            });
    connect(&gateway_, &gateway::GatewayClient::resyncRequired, this, [this] {
        QString error;
        if (database_.isOpen() && !database_.clearNestData(discovery_.nestId, &error)) {
            emit errorOccurred(error);
            return;
        }
        emit resyncRequired();
    });
    connect(&gateway_, &gateway::GatewayClient::authRejected, this,
            &SessionController::errorOccurred);
    connect(&gateway_, &gateway::GatewayClient::fatal, this, &SessionController::errorOccurred);
}

SessionController::~SessionController() {
    stop();
}

bool SessionController::cacheOpen() const {
    return database_.isOpen();
}

model::ConnectionState SessionController::state() const {
    return gateway_.state();
}

void SessionController::start(const api::NestDiscovery& discovery, const api::AuthTokens& tokens) {
    stop();
    discovery_ = discovery;
    tokens_ = tokens;
    nestUrl_ = discovery.origin.toString();

    QDir().mkpath(dataDir_);
    QString error;
    if (!database_.open(dataDir_ + QStringLiteral("/cache.sqlite"), &error)) {
        emit errorOccurred(error);
        return;
    }

    store::NestRecord nest;
    nest.url = nestUrl_;
    nest.nestId = discovery.nestId;
    nest.name = discovery.nestName;
    nest.apiMajor = discovery.apiMajor;
    nest.gatewayVersion = discovery.gatewayVersion;
    QJsonObject features;
    for (auto it = discovery.features.constBegin(); it != discovery.features.constEnd(); ++it) {
        features.insert(it.key(), it.value());
    }
    nest.featuresJson = QJsonDocument(features).toJson(QJsonDocument::Compact);
    nest.lastSeenAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    if (!database_.saveNest(nest, &error)) {
        emit errorOccurred(error);
    }

    started_ = true;
    gateway_.setAutoAck(false);
    gateway_.start(discovery_, tokens_);
}

void SessionController::stop() {
    if (!started_ && !database_.isOpen()) {
        return;
    }
    started_ = false;
    gateway_.stop();
    outboxTimer_->stop();
    outboxBusy_ = false;
    database_.close();
}

void SessionController::persistDispatch(qint64 sequence, const QString& event,
                                        const QJsonObject& data) {
    if (!database_.isOpen()) {
        return;
    }

    QString error;
    if (event == QStringLiteral("message.create") || event == QStringLiteral("message.update")) {
        store::MessageRecord message;
        message.channelId = data.value(QStringLiteral("channel_id")).toString();
        message.messageId = data.value(QStringLiteral("id")).toString();
        message.authorId =
            data.value(QStringLiteral("author")).toObject().value(QStringLiteral("id")).toString();
        message.createdAt = data.value(QStringLiteral("created_at")).toString();
        message.editedAt = data.value(QStringLiteral("edited_at")).toString();
        message.canonicalJson = QJsonDocument(data).toJson(QJsonDocument::Compact);
        if (!message.channelId.isEmpty() && !message.messageId.isEmpty() &&
            database_.saveMessage(message, &error)) {
            database_.updateNestSequence(nestUrl_, sequence);
            gateway_.acknowledge(sequence);
            emit messageCached(sequence, message.channelId, message.messageId);
            return;
        }
    } else if (event == QStringLiteral("message.delete")) {
        const QString channelId = data.value(QStringLiteral("channel_id")).toString();
        const QString messageId = data.value(QStringLiteral("message_id")).toString();
        if (!channelId.isEmpty() && !messageId.isEmpty() &&
            database_.deleteMessage(channelId, messageId, &error)) {
            database_.updateNestSequence(nestUrl_, sequence);
            gateway_.acknowledge(sequence);
            emit messageCached(sequence, channelId, messageId);
            return;
        }
    } else {
        database_.updateNestSequence(nestUrl_, sequence, &error);
        gateway_.acknowledge(sequence);
        return;
    }

    if (!error.isEmpty()) {
        emit errorOccurred(error);
    }
    // Do not acknowledge an event that could not be persisted. The resume
    // point stays behind and C07's reconnect path can refetch.
}

QString SessionController::enqueueMessage(const QString& channelId, const QString& content,
                                          QString* error) {
    if (channelId.isEmpty() || content.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("a message needs a channel and content");
        }
        return {};
    }
    const QString nonce =
        QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
    QJsonObject request;
    request[QStringLiteral("content")] = content;
    request[QStringLiteral("nonce")] = nonce;

    store::OutboxRecord entry;
    entry.nonce = nonce;
    entry.channelId = channelId;
    entry.requestJson = QJsonDocument(request).toJson(QJsonDocument::Compact);
    entry.nextRetryAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    if (!database_.enqueueOutbox(entry, error)) {
        return {};
    }
    flushOutbox();
    return nonce;
}

void SessionController::flushOutbox() {
    if (outboxBusy_ || !database_.isOpen() || gateway_.state() != model::ConnectionState::Online) {
        return;
    }
    QString error;
    const auto entries = database_.pendingOutbox(
        QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs), 1, &error);
    if (!error.isEmpty()) {
        emit errorOccurred(error);
        return;
    }
    if (entries.isEmpty()) {
        return;
    }
    outboxBusy_ = true;
    sendOutboxEntry(entries.constFirst());
}

void SessionController::sendOutboxEntry(const store::OutboxRecord& entry) {
    const QUrl url =
        endpoint(discovery_.apiBaseUrl,
                 QStringLiteral("/channels/") + entry.channelId + QStringLiteral("/messages"));
    http_.postJson(
        url, entry.requestJson, tokens_.accessToken.toUtf8(),
        [this, entry](api::HttpResponse response) {
            outboxBusy_ = false;
            if (response.ok()) {
                QString error;
                database_.removeOutbox(entry.nonce, &error);
                emit outboxSent(entry.nonce);
                flushOutbox();
                return;
            }
            const int status = response.error.status;
            if (status == 400 || status == 403 || status == 404 || status == 409) {
                QString error;
                database_.removeOutbox(entry.nonce, &error);
                emit errorOccurred(response.error.message.isEmpty()
                                       ? QStringLiteral("A queued message failed.")
                                       : response.error.message);
                flushOutbox();
                return;
            }
            const int attempts = entry.attempts + 1;
            const int delay =
                std::min(kOutboxBaseDelayMs * (1 << std::min(attempts, 6)), kOutboxMaximumDelayMs);
            QString error;
            database_.rescheduleOutbox(
                entry.nonce, attempts,
                QDateTime::currentDateTimeUtc().addMSecs(delay).toString(Qt::ISODateWithMs),
                &error);
            scheduleOutboxRetry(delay);
        });
}

void SessionController::scheduleOutboxRetry(int delayMs) {
    if (outboxTimer_->isActive()) {
        return;
    }
    outboxTimer_->start(std::max(1, delayMs));
}

} // namespace huginn::session

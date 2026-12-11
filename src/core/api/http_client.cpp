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

#include "core/api/http_client.h"

#include <nlohmann/json.hpp>

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace huginn::api {
namespace {

constexpr qint64 kMaxResponseBytes = 1024 * 1024;
constexpr int kTimeoutMs = 15000;

void setError(ApiError& error, int status, const QString& code, const QString& message,
              const QString& requestId = {}, int retryAfterMs = 0) {
    error.status = status;
    error.code = code;
    error.message = message;
    error.requestId = requestId;
    error.retryAfterMs = retryAfterMs;
}

ApiError networkError(QNetworkReply* reply) {
    ApiError error;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    setError(error, status, QStringLiteral("network_error"), reply->errorString());
    return error;
}

ApiError envelopeError(const QByteArray& body, int status, const QString& requestIdHeader,
                       int retryAfterMs) {
    ApiError error;
    try {
        const auto document = nlohmann::json::parse(body.constData());
        const auto& envelope = document.at("error");
        QString code = QString::fromStdString(envelope.value("code", std::string()));
        QString message = QString::fromStdString(envelope.value("message", std::string()));
        QString requestId = QString::fromStdString(envelope.value("request_id", std::string()));
        if (requestId.isEmpty()) {
            requestId = requestIdHeader;
        }
        setError(error, status, code.isEmpty() ? QStringLiteral("http_%1").arg(status) : code,
                 message, requestId, retryAfterMs);
    } catch (const std::exception&) {
        setError(error, status, QStringLiteral("http_%1").arg(status),
                 QStringLiteral("the server returned an unreadable error"), requestIdHeader,
                 retryAfterMs);
    }
    return error;
}

} // namespace

HttpClient::HttpClient(QObject* parent)
    : QObject(parent), manager_(new QNetworkAccessManager(this)) {}

bool HttpClient::allowedUrl(const QUrl& url, QString* reason) {
    const auto fail = [reason](const QString& message) {
        if (reason != nullptr) {
            *reason = message;
        }
        return false;
    };
    if (!url.isValid() || url.host().isEmpty()) {
        return fail(QStringLiteral("the address is not a valid URL"));
    }
    if (!url.userInfo().isEmpty()) {
        return fail(QStringLiteral("the address must not contain credentials"));
    }
    if (url.hasFragment()) {
        return fail(QStringLiteral("the address must not contain a fragment"));
    }
    if (url.scheme() == QStringLiteral("https")) {
        return true;
    }
    if (url.scheme() != QStringLiteral("http")) {
        return fail(QStringLiteral("only HTTPS addresses are allowed"));
    }
    const QString host = url.host().toLower();
    const bool loopback = host == QStringLiteral("localhost") || host == QStringLiteral("::1") ||
                          host.startsWith(QStringLiteral("127."));
    if (!loopback) {
        return fail(QStringLiteral("plain HTTP is allowed only on loopback addresses"));
    }
    return true;
}

void HttpClient::get(const QUrl& url, const QByteArray& bearer, Callback callback) {
    QString reason;
    if (!allowedUrl(url, &reason)) {
        HttpResponse response;
        setError(response.error, 0, QStringLiteral("invalid_url"), reason);
        callback(std::move(response));
        return;
    }
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kTimeoutMs);
    if (!bearer.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + bearer);
    }
    send(manager_->get(request), std::move(callback));
}

void HttpClient::postJson(const QUrl& url, const QByteArray& body, const QByteArray& bearer,
                          Callback callback) {
    QString reason;
    if (!allowedUrl(url, &reason)) {
        HttpResponse response;
        setError(response.error, 0, QStringLiteral("invalid_url"), reason);
        callback(std::move(response));
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kTimeoutMs);
    if (!bearer.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + bearer);
    }
    send(manager_->post(request, body), std::move(callback));
}

void HttpClient::patchJson(const QUrl& url, const QByteArray& body, const QByteArray& bearer,
                           Callback callback) {
    QString reason;
    if (!allowedUrl(url, &reason)) {
        HttpResponse response;
        setError(response.error, 0, QStringLiteral("invalid_url"), reason);
        callback(std::move(response));
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kTimeoutMs);
    if (!bearer.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + bearer);
    }
    send(manager_->sendCustomRequest(request, "PATCH", body), std::move(callback));
}

void HttpClient::deleteResource(const QUrl& url, const QByteArray& bearer, Callback callback) {
    QString reason;
    if (!allowedUrl(url, &reason)) {
        HttpResponse response;
        setError(response.error, 0, QStringLiteral("invalid_url"), reason);
        callback(std::move(response));
        return;
    }
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kTimeoutMs);
    if (!bearer.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + bearer);
    }
    send(manager_->deleteResource(request), std::move(callback));
}

void HttpClient::send(QNetworkReply* reply, Callback callback) {
    connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)] {
        HttpResponse response;
        response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        response.body = reply->readAll();
        const QString requestId = QString::fromLatin1(reply->rawHeader("X-Request-Id"));

        if (reply->error() != QNetworkReply::NoError && response.status == 0) {
            response.error = networkError(reply);
        } else if (response.body.size() > kMaxResponseBytes) {
            setError(response.error, response.status, QStringLiteral("response_too_large"),
                     QStringLiteral("the response is larger than 1 MiB"), requestId);
        } else if (response.status < 200 || response.status >= 300) {
            bool retryAfterOk = false;
            const int retryAfter =
                QString::fromLatin1(reply->rawHeader("Retry-After")).toInt(&retryAfterOk);
            response.error = envelopeError(response.body, response.status, requestId,
                                           retryAfterOk ? retryAfter * 1000 : 0);
        }

        // A non-2xx body is never retained; a success body is the caller's data.
        if (!response.ok()) {
            response.body.clear();
        }
        reply->deleteLater();
        callback(std::move(response));
    });
}

} // namespace huginn::api

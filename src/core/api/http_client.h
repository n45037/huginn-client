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

#include "core/api/api_error.h"

#include <QByteArray>
#include <QObject>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace huginn::api {

struct HttpResponse {
    int status = 0;
    QByteArray body;
    ApiError error;

    [[nodiscard]] bool ok() const { return status >= 200 && status < 300; }
};

/// An asynchronous JSON client. It accepts HTTPS only, plus HTTP on loopback for
/// development and tests, never follows redirects, never disables TLS
/// verification, and caps a response at 1 MiB.
class HttpClient final : public QObject {
    Q_OBJECT

public:
    using Callback = std::function<void(HttpResponse)>;

    explicit HttpClient(QObject* parent = nullptr);

    void get(const QUrl& url, const QByteArray& bearer, Callback callback);
    void postJson(const QUrl& url, const QByteArray& body, const QByteArray& bearer,
                  Callback callback);
    void patchJson(const QUrl& url, const QByteArray& body, const QByteArray& bearer,
                   Callback callback);
    void deleteResource(const QUrl& url, const QByteArray& bearer, Callback callback);

    /// True for https URLs anywhere, or http URLs on localhost, 127.0.0.0/8, or
    /// ::1. Rejects embedded credentials and fragments.
    [[nodiscard]] static bool allowedUrl(const QUrl& url, QString* reason = nullptr);

private:
    void send(QNetworkReply* reply, Callback callback);

    QNetworkAccessManager* manager_;
};

} // namespace huginn::api

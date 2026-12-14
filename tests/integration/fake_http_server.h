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

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QString>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

#include <functional>
#include <memory>
#include <utility>

/// A minimal loopback HTTP/1.1 server for integration tests. It answers one
/// request per connection and closes the socket.
class FakeHttpServer final : public QTcpServer {
public:
    struct Request {
        QByteArray method;
        QString path;
        QHash<QByteArray, QByteArray> headers;
        QByteArray body;
    };

    struct Response {
        int status = 200;
        QByteArray body = "{}";
    };

    using Handler = std::function<Response(const Request&)>;

    explicit FakeHttpServer(QObject* parent = nullptr) : QTcpServer(parent) {
        listen(QHostAddress::LocalHost, 0);
    }

    [[nodiscard]] bool ready() const { return isListening(); }

    [[nodiscard]] QUrl url() const {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(serverPort()));
    }

    void route(const QByteArray& method, const QString& path, Handler handler) {
        routes_.insert(method + ' ' + path.toUtf8(), std::move(handler));
    }

    void routeJson(const QByteArray& method, const QString& path, const QByteArray& body,
                   int status = 200) {
        route(method, path, [body, status](const Request&) {
            Response response;
            response.status = status;
            response.body = body;
            return response;
        });
    }

    /// Every request path seen so far, in order.
    QList<QString> paths;

protected:
    void incomingConnection(qintptr handle) override {
        auto* socket = new QTcpSocket(this);
        socket->setSocketDescriptor(handle);
        auto buffer = std::make_shared<QByteArray>();
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer] {
            buffer->append(socket->readAll());
            const qsizetype headerEnd = buffer->indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            const QByteArray headerBlock = buffer->left(headerEnd);
            const QList<QByteArray> lines = headerBlock.split('\n');
            if (lines.isEmpty()) {
                socket->disconnectFromHost();
                return;
            }
            const QList<QByteArray> requestLine = lines.first().trimmed().split(' ');
            if (requestLine.size() < 2) {
                socket->disconnectFromHost();
                return;
            }
            Request request;
            request.method = requestLine.at(0);
            const QByteArray target = requestLine.at(1);
            request.path = QUrl(QStringLiteral("http://x") + QString::fromUtf8(target)).path();
            for (qsizetype index = 1; index < lines.size(); ++index) {
                const QByteArray line = lines.at(index).trimmed();
                const qsizetype colon = line.indexOf(':');
                if (colon > 0) {
                    request.headers.insert(line.left(colon).toLower(),
                                           line.mid(colon + 1).trimmed());
                }
            }
            const qint64 contentLength = request.headers.value("content-length", "0").toLongLong();
            const qsizetype bodyStart = headerEnd + 4;
            if (buffer->size() - bodyStart < contentLength) {
                return;
            }
            request.body = buffer->mid(bodyStart, contentLength);
            disconnect(socket, &QTcpSocket::readyRead, this, nullptr);
            paths.append(request.path);

            Response response;
            const auto handler = routes_.constFind(request.method + ' ' + request.path.toUtf8());
            if (handler == routes_.cend()) {
                response.status = 404;
                response.body =
                    R"({"error":{"code":"not_found","message":"no route","details":null,"request_id":"test"}})";
            } else {
                response = handler.value()(request);
            }

            const QByteArray reason = response.status == 200   ? "OK"
                                      : response.status == 201 ? "Created"
                                      : response.status == 401 ? "Unauthorized"
                                      : response.status == 403 ? "Forbidden"
                                      : response.status == 404 ? "Not Found"
                                                               : "Error";
            QByteArray out = "HTTP/1.1 " + QByteArray::number(response.status) + ' ' + reason +
                             "\r\nContent-Type: application/json\r\nContent-Length: " +
                             QByteArray::number(response.body.size()) +
                             "\r\nX-Request-Id: test-request\r\nConnection: close\r\n\r\n" +
                             response.body;
            socket->write(out);
            socket->disconnectFromHost();
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }

private:
    QHash<QByteArray, Handler> routes_;
};

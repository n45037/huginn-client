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

#include "app/config.h"

#include "app/paths.h"

#include <QFileInfo>
#include <QStringList>
#include <QUrl>

#include <toml++/toml.hpp>

#include <string>
#include <string_view>

namespace huginn {
namespace {

void appendWarning(QString* warning, const QString& text) {
    if (warning == nullptr) {
        return;
    }
    if (!warning->isEmpty()) {
        warning->append(QLatin1Char('\n'));
    }
    warning->append(text);
}

bool isLoopbackHost(const QString& host) {
    const QString lower = host.toLower();
    return lower == QStringLiteral("localhost") || lower == QStringLiteral("127.0.0.1") ||
           lower == QStringLiteral("::1");
}

bool validFlockUrl(const QString& raw) {
    const QUrl url(raw, QUrl::StrictMode);
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        return false;
    }
    if (!url.userInfo().isEmpty()) {
        return false;
    }
    if (url.hasQuery() || url.hasFragment()) {
        return false;
    }
    if (!url.path().isEmpty() && url.path() != QStringLiteral("/")) {
        return false;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("https")) {
        return true;
    }
    return scheme == QStringLiteral("http") && isLoopbackHost(url.host());
}

void addFlock(Config& config, const QString& raw, QString* warning) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    if (!validFlockUrl(trimmed)) {
        appendWarning(warning,
                      QStringLiteral("ignoring flock URL '%1': HTTPS is required outside loopback")
                          .arg(trimmed));
        return;
    }
    if (!config.flocks.contains(trimmed)) {
        config.flocks.append(trimmed);
    }
}

void readString(const toml::table& table, std::string_view section, std::string_view key,
                QString& target, const QString& label, QString* warning) {
    const toml::table* values = table[section].as_table();
    if (values == nullptr) {
        return;
    }
    if (const auto value = (*values)[key].value<std::string>()) {
        target = QString::fromStdString(*value);
    } else if ((*values)[key]) {
        appendWarning(warning, QStringLiteral("%1 must be a string").arg(label));
    }
}

void readBool(const toml::table& table, std::string_view section, std::string_view key,
              bool& target, const QString& label, QString* warning) {
    const toml::table* values = table[section].as_table();
    if (values == nullptr) {
        return;
    }
    if (const auto value = (*values)[key].value<bool>()) {
        target = *value;
    } else if ((*values)[key]) {
        appendWarning(warning, QStringLiteral("%1 must be a boolean").arg(label));
    }
}

void validate(Config& config, QString* warning) {
    if (config.theme != QStringLiteral("light") && config.theme != QStringLiteral("dark")) {
        appendWarning(warning, QStringLiteral("unknown theme '%1'; using dark").arg(config.theme));
        config.theme = QStringLiteral("dark");
    }

    if (config.keyStore != QStringLiteral("keychain") &&
        config.keyStore != QStringLiteral("file")) {
        appendWarning(
            warning, QStringLiteral("unknown key store '%1'; using keychain").arg(config.keyStore));
        config.keyStore = QStringLiteral("keychain");
    }

    static const QStringList levels = {
        QStringLiteral("debug"),
        QStringLiteral("info"),
        QStringLiteral("warning"),
        QStringLiteral("critical"),
    };
    const QString level = config.logFilter.toLower();
    if (level == QStringLiteral("warn") || level == QStringLiteral("error")) {
        config.logFilter = level == QStringLiteral("warn") ? QStringLiteral("warning")
                                                           : QStringLiteral("critical");
    } else if (!levels.contains(level)) {
        appendWarning(warning,
                      QStringLiteral("unknown log filter '%1'; using info").arg(config.logFilter));
        config.logFilter = QStringLiteral("info");
    } else {
        config.logFilter = level;
    }
}

} // namespace

Config Config::load(QString* warning) {
    Config config;
    config.configPath = paths::configPath();
    config.dataDir = paths::dataDir();

    const bool explicitConfig = qEnvironmentVariableIsSet("HUGINN_CONFIG");
    if (!QFileInfo::exists(config.configPath)) {
        if (explicitConfig) {
            appendWarning(warning,
                          QStringLiteral("config file '%1' was not found").arg(config.configPath));
        }
    } else {
        try {
            const toml::table table = toml::parse_file(config.configPath.toStdString());
            readString(table, "logging", "filter", config.logFilter,
                       QStringLiteral("logging.filter"), warning);
            readString(table, "ui", "theme", config.theme, QStringLiteral("ui.theme"), warning);
            readString(table, "security", "key_store", config.keyStore,
                       QStringLiteral("security.key_store"), warning);
            readBool(table, "notifications", "desktop", config.notificationsDesktop,
                     QStringLiteral("notifications.desktop"), warning);

            if (const toml::table* discovery = table["discovery"].as_table()) {
                if (const toml::array* flocks = (*discovery)["flocks"].as_array()) {
                    config.flocks.clear();
                    for (const auto& item : *flocks) {
                        if (const auto value = item.value<std::string>()) {
                            addFlock(config, QString::fromStdString(*value), warning);
                        } else {
                            appendWarning(warning, QStringLiteral(
                                                       "discovery.flocks entries must be strings"));
                        }
                    }
                }
            }
        } catch (const toml::parse_error& error) {
            appendWarning(warning,
                          QStringLiteral("cannot parse '%1': %2")
                              .arg(config.configPath,
                                   QString::fromStdString(std::string(error.description()))));
        }
    }

    if (qEnvironmentVariableIsSet("HUGINN_LOG_FILTER")) {
        config.logFilter = qEnvironmentVariable("HUGINN_LOG_FILTER");
    }
    if (qEnvironmentVariableIsSet("HUGINN_THEME")) {
        config.theme = qEnvironmentVariable("HUGINN_THEME");
    }
    if (qEnvironmentVariableIsSet("HUGINN_KEY_STORE")) {
        config.keyStore = qEnvironmentVariable("HUGINN_KEY_STORE");
    }
    if (qEnvironmentVariableIsSet("HUGINN_FLOCKS")) {
        config.flocks.clear();
        const QStringList entries =
            qEnvironmentVariable("HUGINN_FLOCKS").split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString& entry : entries) {
            addFlock(config, entry, warning);
        }
    }

    validate(config, warning);
    return config;
}

} // namespace huginn

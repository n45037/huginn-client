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

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

namespace {

class EnvGuard {
public:
    explicit EnvGuard(const char* name) : name_(name) {
        had_ = qEnvironmentVariableIsSet(name);
        if (had_) {
            old_ = qgetenv(name);
        }
    }

    ~EnvGuard() {
        if (had_) {
            qputenv(name_.constData(), old_);
        } else {
            qunsetenv(name_.constData());
        }
    }

    EnvGuard(const EnvGuard&) = delete;
    EnvGuard& operator=(const EnvGuard&) = delete;

    void set(const QByteArray& value) { qputenv(name_.constData(), value); }
    void set(const QString& value) { set(value.toUtf8()); }
    void unset() { qunsetenv(name_.constData()); }

private:
    QByteArray name_;
    QByteArray old_;
    bool had_ = false;
};

QString writeConfig(const QTemporaryDir& directory, const QString& contents) {
    const QString path = QDir(directory.path()).filePath(QStringLiteral("config.toml"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return QString();
    }
    file.write(contents.toUtf8());
    file.close();
    return path;
}

} // namespace

class ConfigTest final : public QObject {
    Q_OBJECT

private:
    QTemporaryDir directory_;

private slots:
    void init() { QVERIFY(directory_.isValid()); }

    void defaults() {
        EnvGuard configEnv("HUGINN_CONFIG");
        EnvGuard dataEnv("HUGINN_DATA_DIR");
        EnvGuard filterEnv("HUGINN_LOG_FILTER");
        EnvGuard themeEnv("HUGINN_THEME");
        EnvGuard storeEnv("HUGINN_KEY_STORE");
        EnvGuard flocksEnv("HUGINN_FLOCKS");

        const QString path = writeConfig(directory_, QString());
        QVERIFY(!path.isEmpty());
        configEnv.set(path);
        dataEnv.set(directory_.path());
        filterEnv.unset();
        themeEnv.unset();
        storeEnv.unset();
        flocksEnv.unset();

        QString warning;
        const huginn::Config config = huginn::Config::load(&warning);
        QCOMPARE(config.configPath, path);
        QCOMPARE(config.dataDir, directory_.path());
        QCOMPARE(config.logFilter, QStringLiteral("info"));
        QCOMPARE(config.theme, QStringLiteral("dark"));
        QCOMPARE(config.keyStore, QStringLiteral("keychain"));
        QVERIFY(config.flocks.isEmpty());
        QVERIFY(config.notificationsDesktop);
        QVERIFY(warning.isEmpty());
    }

    void readsToml() {
        EnvGuard configEnv("HUGINN_CONFIG");
        EnvGuard dataEnv("HUGINN_DATA_DIR");
        EnvGuard filterEnv("HUGINN_LOG_FILTER");
        EnvGuard themeEnv("HUGINN_THEME");
        EnvGuard storeEnv("HUGINN_KEY_STORE");
        EnvGuard flocksEnv("HUGINN_FLOCKS");

        const QString path = writeConfig(
            directory_, QStringLiteral("[logging]\nfilter = \"debug\"\n\n"
                                       "[ui]\ntheme = \"light\"\n\n"
                                       "[security]\nkey_store = \"file\"\n\n"
                                       "[discovery]\nflocks = [\"https://flock.example.test\", "
                                       "\"http://127.0.0.1:8081\"]\n\n"
                                       "[notifications]\ndesktop = false\n"));
        QVERIFY(!path.isEmpty());
        configEnv.set(path);
        dataEnv.set(directory_.path());
        filterEnv.unset();
        themeEnv.unset();
        storeEnv.unset();
        flocksEnv.unset();

        QString warning;
        const huginn::Config config = huginn::Config::load(&warning);
        QCOMPARE(config.logFilter, QStringLiteral("debug"));
        QCOMPARE(config.theme, QStringLiteral("light"));
        QCOMPARE(config.keyStore, QStringLiteral("file"));
        QCOMPARE(config.flocks.size(), 2);
        QVERIFY(config.flocks.contains(QStringLiteral("https://flock.example.test")));
        QVERIFY(config.flocks.contains(QStringLiteral("http://127.0.0.1:8081")));
        QVERIFY(!config.notificationsDesktop);
        QVERIFY(warning.isEmpty());
    }

    void environmentOverrides() {
        EnvGuard configEnv("HUGINN_CONFIG");
        EnvGuard dataEnv("HUGINN_DATA_DIR");
        EnvGuard filterEnv("HUGINN_LOG_FILTER");
        EnvGuard themeEnv("HUGINN_THEME");
        EnvGuard storeEnv("HUGINN_KEY_STORE");
        EnvGuard flocksEnv("HUGINN_FLOCKS");

        const QString path = writeConfig(directory_, QStringLiteral("[ui]\ntheme = \"dark\"\n"));
        QVERIFY(!path.isEmpty());
        configEnv.set(path);
        dataEnv.set(directory_.path());
        filterEnv.set(QStringLiteral("warning"));
        themeEnv.set(QStringLiteral("light"));
        storeEnv.set(QStringLiteral("file"));
        flocksEnv.set(QStringLiteral(
            "https://a.example.test,http://127.0.0.1:8081,http://insecure.example.test"));

        QString warning;
        const huginn::Config config = huginn::Config::load(&warning);
        QCOMPARE(config.logFilter, QStringLiteral("warning"));
        QCOMPARE(config.theme, QStringLiteral("light"));
        QCOMPARE(config.keyStore, QStringLiteral("file"));
        QCOMPARE(config.flocks.size(), 2);
        QVERIFY(config.flocks.contains(QStringLiteral("https://a.example.test")));
        QVERIFY(warning.contains(QStringLiteral("ignoring flock URL")));
    }

    void invalidValuesFallback() {
        EnvGuard configEnv("HUGINN_CONFIG");
        EnvGuard dataEnv("HUGINN_DATA_DIR");

        const QString path =
            writeConfig(directory_, QStringLiteral("[ui]\ntheme = \"neon\"\n\n"
                                                   "[security]\nkey_store = \"magic\"\n\n"
                                                   "[logging]\nfilter = \"verbose\"\n"));
        QVERIFY(!path.isEmpty());
        configEnv.set(path);
        dataEnv.set(directory_.path());

        QString warning;
        const huginn::Config config = huginn::Config::load(&warning);
        QCOMPARE(config.theme, QStringLiteral("dark"));
        QCOMPARE(config.keyStore, QStringLiteral("keychain"));
        QCOMPARE(config.logFilter, QStringLiteral("info"));
        QVERIFY(warning.contains(QStringLiteral("unknown theme")));
        QVERIFY(warning.contains(QStringLiteral("unknown key store")));
        QVERIFY(warning.contains(QStringLiteral("unknown log filter")));
    }

    void flockValidation() {
        EnvGuard configEnv("HUGINN_CONFIG");
        EnvGuard dataEnv("HUGINN_DATA_DIR");
        EnvGuard flocksEnv("HUGINN_FLOCKS");

        const QString path = writeConfig(directory_, QStringLiteral(""));
        QVERIFY(!path.isEmpty());
        configEnv.set(path);
        dataEnv.set(directory_.path());
        flocksEnv.unset();

        const QString pathWithFlocks =
            writeConfig(directory_, QStringLiteral("[discovery]\nflocks = [\n"
                                                   "  \"https://good.example.test\",\n"
                                                   "  \"http://127.0.0.1:8081\",\n"
                                                   "  \"http://insecure.example.test\",\n"
                                                   "  \"https://user:pass@bad.example.test\",\n"
                                                   "  \"https://bad.example.test/api\",\n"
                                                   "  \"https://bad.example.test?x=1\"\n"
                                                   "]\n"));
        QVERIFY(!pathWithFlocks.isEmpty());
        configEnv.set(pathWithFlocks);

        QString warning;
        const huginn::Config config = huginn::Config::load(&warning);
        QCOMPARE(config.flocks.size(), 2);
        QVERIFY(config.flocks.contains(QStringLiteral("https://good.example.test")));
        QVERIFY(config.flocks.contains(QStringLiteral("http://127.0.0.1:8081")));
        QCOMPARE(warning.count(QStringLiteral("ignoring flock URL")), 4);
    }

    void missingExplicitConfigWarns() {
        EnvGuard configEnv("HUGINN_CONFIG");
        EnvGuard dataEnv("HUGINN_DATA_DIR");
        EnvGuard flocksEnv("HUGINN_FLOCKS");

        configEnv.set(QDir(directory_.path()).filePath(QStringLiteral("missing.toml")));
        dataEnv.set(directory_.path());
        flocksEnv.unset();

        QString warning;
        (void)huginn::Config::load(&warning);
        QVERIFY(warning.contains(QStringLiteral("was not found")));
    }

    void dataDirectoryIsOwnerOnly() {
        const QString path = QDir(directory_.path()).filePath(QStringLiteral("data"));
        QString error;
        QVERIFY2(huginn::paths::ensureDataDir(path, &error), qPrintable(error));
        QVERIFY(QFileInfo(path).isDir());

#ifndef Q_OS_WIN
        const QFile::Permissions permissions = QFileInfo(path).permissions();
        QVERIFY((permissions & QFile::ReadGroup) == 0);
        QVERIFY((permissions & QFile::WriteGroup) == 0);
        QVERIFY((permissions & QFile::ExeGroup) == 0);
        QVERIFY((permissions & QFile::ReadOther) == 0);
        QVERIFY((permissions & QFile::WriteOther) == 0);
        QVERIFY((permissions & QFile::ExeOther) == 0);
#endif
    }
};

QTEST_GUILESS_MAIN(ConfigTest)

#include "test_config.moc"

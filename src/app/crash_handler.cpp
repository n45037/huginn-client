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

#include "app/crash_handler.h"

#include "app/paths.h"

#include <QDir>

#include <cstdio>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace huginn::crash_handler {
namespace {

#ifdef _WIN32
std::string handlerPath;
#else
int handlerFd = -1;
#endif

void writeReport(const char* data, std::size_t size) {
#ifdef _WIN32
    if (handlerPath.empty()) {
        return;
    }
    HANDLE file = CreateFileA(handlerPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr);
    CloseHandle(file);
#else
    if (handlerFd < 0) {
        return;
    }
    std::size_t offset = 0;
    while (offset < size) {
        const ssize_t count = ::write(handlerFd, data + offset, size - offset);
        if (count <= 0) {
            return;
        }
        offset += static_cast<std::size_t>(count);
    }
#endif
}

#ifndef _WIN32
void handleSignal(int signalNumber) {
    const std::string report = formatCrashReport(signalNumber);
    writeReport(report.data(), report.size());
    ::_exit(128 + signalNumber);
}
#else
LONG WINAPI handleWindowsException(EXCEPTION_POINTERS* exception) {
    const int code = exception != nullptr && exception->ExceptionRecord != nullptr
                         ? static_cast<int>(exception->ExceptionRecord->ExceptionCode)
                         : -1;
    const std::string report = formatCrashReport(code);
    writeReport(report.data(), report.size());
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

} // namespace

std::string formatCrashReport(int signalNumber) {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char stamp[32] = {};
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ", &utc);

    char buffer[512] = {};
    std::snprintf(buffer, sizeof(buffer),
                  "Huginn Client %s crashed\n"
                  "time: %s\n"
                  "signal: %d\n",
                  HUGINN_CLIENT_VERSION, stamp, signalNumber);
    return std::string(buffer);
}

QString crashLogPath(const QString& dataDir) {
    return QDir(dataDir).filePath(QStringLiteral("crash.log"));
}

bool install(const QString& dataDir) {
    QString error;
    if (!paths::ensureDataDir(dataDir, &error)) {
        return false;
    }

#ifdef _WIN32
    handlerPath = crashLogPath(dataDir).toStdString();
    SetUnhandledExceptionFilter(handleWindowsException);
    return true;
#else
    const QString path = crashLogPath(dataDir);
    handlerFd = ::open(path.toUtf8().constData(), O_CREAT | O_WRONLY | O_APPEND, 0600);
    if (handlerFd < 0) {
        return false;
    }

    struct sigaction action{};
    action.sa_handler = handleSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND;

    const int crashSignals[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL};
    for (const int signalNumber : crashSignals) {
        sigaction(signalNumber, &action, nullptr);
    }
    return true;
#endif
}

} // namespace huginn::crash_handler

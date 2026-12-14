#!/bin/sh
# Huginn Client — the native, TeamSpeak-style desktop client for the Huginn network.
# Copyright (C) 2026 Artemii Fedotov (n45037)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

# Boot a disposable local nest with short-lived access tokens, run the live
# smoke binary, then tear the nest down. The nest repository is never modified;
# it only contributes its already-built binary and a generated temporary config.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
LIVE_BIN=${1:-"$ROOT/build/voice/test_live_nest"}
if [ "$#" -gt 0 ]; then
    shift
fi
NEST_REPO=${HUGINN_NEST_REPO:-"$ROOT/../nest"}
NEST_BIN=${HUGINN_LIVE_NEST_BIN:-"$NEST_REPO/bin/nest"}
RUN_DIR=${HUGINN_LIVE_DIR:-"$ROOT/build/live"}

if [ ! -x "$LIVE_BIN" ]; then
    echo "live-test: $LIVE_BIN is missing; run make live-test from the client repository" >&2
    exit 1
fi
if [ ! -x "$NEST_BIN" ]; then
    echo "live-test: $NEST_BIN is missing; build it with 'make build' in $NEST_REPO" >&2
    exit 1
fi
if ! command -v python3 >/dev/null 2>&1; then
    echo "live-test: python3 is required to pick a free loopback port" >&2
    exit 1
fi
if ! command -v curl >/dev/null 2>&1; then
    echo "live-test: curl is required to wait for the disposable nest" >&2
    exit 1
fi

rm -rf "$RUN_DIR"
mkdir -p "$RUN_DIR/data"

PORT=$(python3 - <<'PY'
import socket

sock = socket.socket()
sock.bind(("127.0.0.1", 0))
print(sock.getsockname()[1])
sock.close()
PY
)

CONFIG="$RUN_DIR/nest.toml"
cat >"$CONFIG" <<EOF
env = "development"
host = "127.0.0.1"
port = $PORT
public_url = "http://127.0.0.1:$PORT"
name = "Huginn Live Test Nest"
description = "Disposable nest for the Huginn client live smoke test."
data_dir = "$RUN_DIR/data"
log_level = "info"
log_format = "text"

[auth]
registration = "open"
access_token_ttl = "8s"
refresh_token_ttl = "1h"
challenge_ttl = "60s"
rate_limit_per_minute = 0
registration_limit_per_hour = 0

[gateway]
heartbeat_interval = "5s"
heartbeat_timeout = "5s"
identify_timeout = "10s"
resume_window = "5m"
connection_rate_per_minute = 0

[media]
enabled = true
video_enabled = false
max_participants = 10
EOF

NEST_LOG="$RUN_DIR/nest.log"
HUGINN_CONFIG="$CONFIG" "$NEST_BIN" serve >"$NEST_LOG" 2>&1 &
NEST_PID=$!

cleanup() {
    kill "$NEST_PID" 2>/dev/null || true
    wait "$NEST_PID" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

ready=0
attempt=0
while [ "$attempt" -lt 150 ]; do
    if curl -fsS "http://127.0.0.1:$PORT/.well-known/huginn" >/dev/null 2>&1; then
        ready=1
        break
    fi
    if ! kill -0 "$NEST_PID" 2>/dev/null; then
        echo "live-test: the disposable nest exited during startup" >&2
        tail -40 "$NEST_LOG" >&2
        exit 1
    fi
    attempt=$((attempt + 1))
    sleep 0.2
done

if [ "$ready" -ne 1 ]; then
    echo "live-test: the disposable nest did not become ready" >&2
    tail -40 "$NEST_LOG" >&2
    exit 1
fi

echo "live-test: disposable nest at http://127.0.0.1:$PORT (log: $NEST_LOG)"

if HUGINN_LIVE_NEST="http://127.0.0.1:$PORT" \
    HUGINN_LIVE_NEST_BIN="$NEST_BIN" \
    HUGINN_LIVE_NEST_CONFIG="$CONFIG" \
    "$LIVE_BIN" "$@"; then
    status=0
else
    status=$?
    echo "live-test: failed; last nest log lines:" >&2
    tail -40 "$NEST_LOG" >&2
fi
exit "$status"

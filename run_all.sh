#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
BACKEND_DIR="$ROOT_DIR/backend"
FRONTEND_DIR="$ROOT_DIR/frontend"
BACKEND_BIN="$BACKEND_DIR/virtual_icu"
FRONTEND_PORT="8080"
BRIDGE_SERVER="$ROOT_DIR/bridge_server.py"

cleanup() {
  echo ""
  echo "Stopping services..."

  if [[ -n "${BACKEND_PID:-}" ]] && kill -0 "$BACKEND_PID" 2>/dev/null; then
    kill "$BACKEND_PID" 2>/dev/null || true
  fi

  if [[ -n "${FRONTEND_PID:-}" ]] && kill -0 "$FRONTEND_PID" 2>/dev/null; then
    kill "$FRONTEND_PID" 2>/dev/null || true
  fi

  wait 2>/dev/null || true
  echo "All services stopped."
}

trap cleanup INT TERM EXIT

echo "Building backend..."
cd "$BACKEND_DIR"
g++ -std=c++17 -pthread -Iinclude src/*.cpp -o "$BACKEND_BIN"

echo "Starting backend simulation..."
cd "$BACKEND_DIR"
"$BACKEND_BIN" &
BACKEND_PID=$!

echo "Starting frontend+API bridge on http://localhost:${FRONTEND_PORT}/ ..."
cd "$ROOT_DIR"
ICU_BRIDGE_PORT="$FRONTEND_PORT" python3 "$BRIDGE_SERVER" &
FRONTEND_PID=$!

echo ""
echo "Backend PID: $BACKEND_PID"
echo "Frontend PID: $FRONTEND_PID"
echo "Open: http://localhost:${FRONTEND_PORT}/"
echo "Press Ctrl+C to stop both."

wait

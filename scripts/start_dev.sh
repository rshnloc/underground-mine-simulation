#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

if [ ! -f "data/block_model.csv" ]; then
  echo "Generating geological block model & mine layout..."
  python3 python/geology/generate_model.py
fi

if [ ! -f "engine/mine_engine" ]; then
  echo "Compiling C++ simulation engine..."
  make -C engine -j4
fi

if [ ! -d "dashboard/node_modules" ]; then
  echo "Installing dashboard dependencies..."
  (cd dashboard && npm install)
fi

cleanup() {
  echo ""
  echo "Stopping mine engine and dashboard..."
  kill "${ENGINE_PID:-}" "${DASH_PID:-}" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

echo "Starting C++ Mine Simulation Engine on http://localhost:8080 (ws://localhost:8080/ws)..."
./engine/mine_engine --data-dir data --port 8080 &
ENGINE_PID=$!

sleep 1
echo "Starting React + Three.js Dashboard on http://localhost:5173..."
(cd dashboard && npm run dev) &
DASH_PID=$!

wait

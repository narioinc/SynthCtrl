#!/usr/bin/env bash
set -euo pipefail

PORT="${1:-/dev/ttyACM0}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
P4_DIR="${SCRIPT_DIR}/../firmware/p4"

echo "==> Building & Flashing SynthCtrl ESP32-P4 on ${PORT}"
cd "${P4_DIR}"
idf.py set-target esp32p4
idf.py build
idf.py -p "${PORT}" flash monitor

#!/usr/bin/env bash
set -euo pipefail

PORT="${1:-/dev/ttyUSB0}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
C6_DIR="${SCRIPT_DIR}/../firmware/c6"

echo "==> Building & Flashing SynthCtrl ESP32-C6 on ${PORT}"
cd "${C6_DIR}"
idf.py set-target esp32c6
idf.py build
idf.py -p "${PORT}" flash monitor

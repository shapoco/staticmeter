#!/bin/bash
# Flash the CoreS3 over its USB-Serial/JTAG port.
#   ./upload.sh [PORT]      default: $PORT or /dev/ttyACM0
# Under WSL2 the CoreS3 must first be attached with usbipd (see ../README.md).
set -eu
: "${IDF_ROOT:?set IDF_ROOT to the ESP-IDF directory}"
if [ -f "$IDF_ROOT/export.sh" ]; then
  IDF_EXPORT="$IDF_ROOT/export.sh"
else
  IDF_EXPORT="$IDF_ROOT/esp-idf/export.sh"
fi
PORT="${1:-${PORT:-/dev/ttyACM0}}"
cd "$(dirname "$0")"
# shellcheck disable=SC1090
source "$IDF_EXPORT" >/dev/null
idf.py -p "$PORT" flash

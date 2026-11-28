#!/bin/bash
# Build the firmware with ESP-IDF. IDF_ROOT points at the esp-idf directory
# (the one holding export.sh); its parent directory is accepted as well.
set -eu
: "${IDF_ROOT:?set IDF_ROOT to the ESP-IDF directory}"
if [ -f "$IDF_ROOT/export.sh" ]; then
  IDF_EXPORT="$IDF_ROOT/export.sh"
else
  IDF_EXPORT="$IDF_ROOT/esp-idf/export.sh"
fi
cd "$(dirname "$0")"
# shellcheck disable=SC1090
source "$IDF_EXPORT" >/dev/null
idf.py build

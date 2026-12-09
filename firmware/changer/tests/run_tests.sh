#!/bin/sh
# Builds and runs the M-Bus core tests on your computer (no ESP32 needed).
set -e
cd "$(dirname "$0")/.."
g++ -std=c++17 -Wall -Wextra -I lib/mbus_core/src \
  lib/mbus_core/src/*.cpp tests/test_mbus.cpp -o /tmp/mbus_tests
/tmp/mbus_tests

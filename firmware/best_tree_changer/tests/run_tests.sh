#!/bin/sh
# Runs the sketch against a simulated radio on your computer. No ESP32 needed.
set -e
cd "$(dirname "$0")"
for build in 1 0; do
  echo "SHORT_BUILD=$build"
  c++ -std=c++17 -Wall -Wno-misleading-indentation -DSHORT_BUILD=$build -Istub test_changer.cpp -o /tmp/best_tree_tests
  /tmp/best_tree_tests
done

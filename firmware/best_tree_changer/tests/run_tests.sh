#!/bin/sh
# Runs the sketch against simulated radios on your computer. No ESP32 needed.
set -e
cd "$(dirname "$0")"
for t in test_bench test_mbus test_five; do
  c++ -std=c++17 -O2 -Wall -Wno-misleading-indentation -Istub $t.cpp -o /tmp/best_tree_tests
  echo "$t:"
  /tmp/best_tree_tests
done

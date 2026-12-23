#!/bin/sh
# Runs the sketch against a simulated radio on your computer. No ESP32 needed.
set -e
cd "$(dirname "$0")"
for build in 1 0; do
  echo "SHORT_BUILD=$build"
  for t in test_changer test_logs; do
    c++ -std=c++17 -O1 -Wall -Wno-misleading-indentation -DSHORT_BUILD=$build -Istub $t.cpp -o /tmp/best_tree_tests
    echo "$t:"
    /tmp/best_tree_tests
  done
done

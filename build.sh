#!/bin/sh
# Build the four programs on Linux or macOS (g++ or clang++ with C++17).
set -e
mkdir -p bin
for s in abic engine delia_sc gstats; do
  ${CXX:-g++} -O2 -std=c++17 -o bin/$s src/$s.cpp
done
echo "Built. Now run:  python3 run_windows.py --selftest"

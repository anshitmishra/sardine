#!/bin/bash
# Builds the command line for Linux: build/brine. Needs g++ 13 or newer.
set -e
cd "$(dirname "$0")"
mkdir -p build
g++ -O3 -mavx2 -mbmi2 -mpopcnt -ffp-contract=off -std=c++20 -w engine/src/main.cpp -o build/brine -lpthread
ls -l build/brine

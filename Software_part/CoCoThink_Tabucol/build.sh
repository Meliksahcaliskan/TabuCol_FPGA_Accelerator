#!/bin/sh
# Builds tabucol_cocothink_cpp.exe from the original CoCoThink TabuCol sources + main.cpp.
set -e
cd "$(dirname "$0")"
g++ -std=c++17 -O2 main.cpp TabuCol.cpp UndiGraph.cpp -o tabucol_cocothink_cpp.exe
echo "built $(pwd)/tabucol_cocothink_cpp.exe"

#!/bin/sh
# Builds tabucol_head_dyn.exe: HEAD's TabouSearch (TabuCol) + src/main_bench.cpp.
# head.cpp / main.cpp (the memetic algorithm) are not needed.
#   -std=gnu++17           static inline members in tabouSearch.h
#   -include rand_r_shim.h rand_r() for MinGW (no effect on Linux)
set -e
cd "$(dirname "$0")"
g++ -std=gnu++17 -O2 -include src/rand_r_shim.h \
    -Isrc -Isrc/util \
    src/main_bench.cpp src/tabouSearch.cpp src/solution.cpp src/graphe.cpp src/util/gfile.cpp \
    -o tabucol_head_dyn.exe
echo "built $(pwd)/tabucol_head_dyn.exe"

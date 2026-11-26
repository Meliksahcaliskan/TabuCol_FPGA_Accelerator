#!/bin/sh
# Builds tabucol_coloringutility_dyn.exe: ColoringUtility's tabu_base (TabuCol,
# mutate_tabu) + src/main_bench.cpp.
#   -std=c++14   algorithm_brelaz.cpp uses ++ on a bool (removed in C++17)
#   algorithm_brelaz.cpp / algorithm.cpp are only linked because tabu_base.cpp
#   references generate_Brelaz(); they are not used by the benchmark.
set -e
cd "$(dirname "$0")"
g++ -std=c++14 -O2 -Isrc \
    src/main_bench.cpp src/tabu_base.cpp src/random_generator.cpp \
    src/algorithm_brelaz.cpp src/algorithm.cpp \
    -o tabucol_coloringutility_dyn.exe
echo "built $(pwd)/tabucol_coloringutility_dyn.exe"

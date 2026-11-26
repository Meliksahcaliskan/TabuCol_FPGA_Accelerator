#!/bin/sh
# Builds tabucol_gcp_ahead_dyn.exe (dynamic-tenure harness) from the original gcp_ahead sources + src/main_bench.cpp.
# Requires {fmt}:  pacman -S mingw-w64-x86_64-fmt
#
# Portability flags (no source changes):
#   -D_USE_MATH_DEFINES          M_PI on MinGW
#   -Dulong / -Du_long           glibc typedefs used in Solution.hpp
#   -include cstdint             int64_t in utils.hpp
#   -include fmt/ranges.h        fmt::join moved there in fmt >= 11
#   -DNDEBUG                     release build: disables assert(check_solution())
#                                (the original is benchmarked this way)
#   -flto                        link-time optimization: lets the compiler inline the
#                                small Solution accessors (delta_conflicts_colors(),
#                                penalty(), nb_colors(), ...) that are defined in
#                                Solution.cpp but called in tabu_col's inner loop.
#                                Same moves/results, ~2x less time per iteration.
set -e
cd "$(dirname "$0")"
g++ -std=c++20 -O2 -flto -DNDEBUG \
    -D_USE_MATH_DEFINES '-Dulong=unsigned long' '-Du_long=unsigned long' \
    -include cstdint -include fmt/ranges.h \
    -Isrc -Isrc/representation -Isrc/methods -Isrc/utils \
    src/main_bench.cpp \
    src/representation/Graph.cpp src/representation/Solution.cpp \
    src/representation/Parameters.cpp \
    src/methods/LocalSearchAlgorithm.cpp src/methods/GreedyAlgorithm.cpp \
    src/utils/utils.cpp src/utils/random_generator.cpp \
    -lfmt -o tabucol_gcp_ahead_dyn.exe
echo "built $(pwd)/tabucol_gcp_ahead_dyn.exe"

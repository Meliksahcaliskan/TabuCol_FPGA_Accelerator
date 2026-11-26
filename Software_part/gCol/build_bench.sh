#!/bin/sh
# Builds tabucol_gcol_dyn.exe: gCol TabuCol (-tt branch of tabu.cpp, see
# tabu_dyn() in main_bench.cpp) + the original gCol data-structure routines.
# tabu.cpp / reactcol.cpp / main.cpp are not compiled (main_bench.cpp replaces them).
set -e
cd "$(dirname "$0")/PartialColAndTabuCol"
g++ -std=c++11 -O3 \
    main_bench.cpp Graph.cpp initializeColoring.cpp manipulateArrays.cpp \
    -o ../tabucol_gcol_dyn.exe
echo "built $(cd .. && pwd)/tabucol_gcol_dyn.exe"

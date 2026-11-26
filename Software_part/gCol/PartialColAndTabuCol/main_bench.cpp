/*
 * Benchmark harness for the TabuCol of Rhyd Lewis' gCol suite
 * (PartialColAndTabuCol/tabu.cpp, "-t -tt" mode: dynamic tabu tenure
 * tabuTenure = (int)(0.6*nc) + rand(0,9)). Same run scheme and CSV layout as
 * tabucol_hertz.c, but with the dynamic tenure parameters instead of
 * rep / fixed tenure.
 *
 * Usage:
 *   tabucol_gcol_dyn <vertex_N> <color_num> <alpha> <L> <iter>
 *                    <graph.edgelist> <single.csv> <multi.csv> [init=uniform]
 *
 *   alpha : tabuTenure = (int)(alpha * nc) + rand() % L,
 *           nc = #conflicting vertices before the move   (gCol: 0.6)
 *   L     : random part in [0, L-1]                      (gCol: 10)
 *   iter  : maximum number of TabuCol iterations per run.
 *   init  : uniform (default) - uniformly random k-coloring, rand() % k
 *                               (as tabucol_hertz)
 *           greedy            - gCol's own start: initializeColoringForTabu()
 *                               (random-order greedy that keeps / gives a legal
 *                               color, else a random one)
 *
 * tabu() in tabu.cpp cannot be called directly for this benchmark: its stop
 * criterion is the global constraint-check budget (numConfChecks), it does
 * not report the iteration count or the best value, alpha / L are hard-coded,
 * and it always applies initializeColoringForTabu(). tabu_dyn() below is
 * tabu.cpp's tabu() restricted to the -tt (staticTenure != 0) branch with
 * only these changes:
 *   - stop after `iter` iterations instead of maxChecks constraint checks,
 *   - 0.6 and 10 replaced by alpha and L,
 *   - optional uniform random start,
 *   - returns the best conflict count seen and the iteration count.
 * Everything else (move evaluation, aspiration, 1/n random tie-breaking,
 * the tenure being used one iteration after it is computed, tenure 1 in the
 * first iteration, the fallback random move) is unchanged. The data
 * structure routines (initializeArrays, moveNodeToColorForTabu, ...) are the
 * original files.
 *
 * Original-code quirk kept as is: when no admissible move exists, the
 * fallback picks a random node (not necessarily conflicting) and the loop
 *     while ((bestColor = rand() % k + 1) != c[bestNode])
 * ends with bestColor == c[bestNode], i.e. a no-op move. It only happens if
 * every candidate move is tabu and none satisfies the aspiration.
 *
 * Run r: srand(BASE_SEED + r). Timed region: initial coloring + tabu_dyn()
 * (which builds the conflict tables), as in tabucol_hertz. Graph loading and
 * the adjacency list are outside.
 *
 * CSV columns (same positions as tabucol_hertz; rep -> alpha, tenure -> L):
 *   single: time,run,alpha,fs,sec,max_iter,L,end_iter
 *   multi : time,alpha,fs_avg,sec_avg,sec_min,sec_max,sec_std,max_iter,L,sec_med
 */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "Graph.h"
#include "initializeColoring.h"
#include "manipulateArrays.h"

// Defined in gCol's main.cpp, used by the original routines.
unsigned long long numConfChecks = 0;

static const int NUM_RUNS = 35;
static const unsigned BASE_SEED = 1792829547u;

/* gCol TabuCol (tabu.cpp, -tt branch). Colors are 1..k. */
static int tabu_dyn(Graph &g, int *c, int k, long maxIterations, double alpha, int L,
                    bool uniformInit, int **neighbors, long *iterations) {
    int **nodesByColor;
    int *nbcPosition;
    int **conflicts;
    int **tabuStatus;
    int *nodesInConflict = new int[g.n + 1];
    int *confPosition = new int[g.n];

    long totalIterations = 0;
    int totalConflicts = 0;

    int tabuTenure = 1;  // -tt: staticTenure = 1 until the first update

    // Initial solution
    if (uniformInit) {
        for (int i = 0; i < g.n; i++) c[i] = std::rand() % k + 1;
    } else {
        for (int i = 0; i < g.n; i++) c[i] = 0;
        initializeColoringForTabu(g, c, k);
    }

    initializeArrays(nodesByColor, conflicts, tabuStatus, nbcPosition, g, c, k);

    nodesInConflict[0] = 0;
    for (int i = 0; i < g.n; i++) {
        numConfChecks++;
        if (conflicts[c[i]][i] > 0) {
            totalConflicts += conflicts[c[i]][i];
            nodesInConflict[(confPosition[i] = ++nodesInConflict[0])] = i;
        }
    }
    totalConflicts /= 2;

    int bestSolutionValue = totalConflicts;

    while (bestSolutionValue > 0 && totalIterations < maxIterations) {
        totalIterations++;

        int nc = nodesInConflict[0];

        int bestNode = -1, bestColor = -1, bestValue = g.n * g.n;
        int numBest = 0;

        // Try for every node in conflict
        for (int iNode = 1; iNode <= nodesInConflict[0]; iNode++) {
            int node = nodesInConflict[iNode];
            // to move it to every color except its existing one
            for (int color = 1; color <= k; color++) {
                if (color != c[node]) {
                    numConfChecks += 2;
                    int newValue = totalConflicts + conflicts[color][node] - conflicts[c[node]][node];
                    if (newValue <= bestValue && color != c[node]) {
                        if (newValue < bestValue) {
                            numBest = 0;
                        }
                        // Only consider the move if it is not tabu or leads to a new very best solution seen globally.
                        if (tabuStatus[node][color] < totalIterations || (newValue < bestSolutionValue)) {
                            // Select the nth move with probability 1/n
                            if (std::rand() % (numBest + 1) == 0) {
                                bestNode = node;
                                bestColor = color;
                                bestValue = newValue;
                            }
                            numBest++;
                        }
                    }
                }
            }
        }

        // If no non tabu moves have been found, take any random move (original code)
        if (bestNode == -1) {
            bestNode = std::rand() % g.n;
            numConfChecks++;
            while ((bestColor = (std::rand() % k) + 1) != c[bestNode]) numConfChecks++;
            numConfChecks += 2;
            bestValue = totalConflicts + conflicts[bestColor][bestNode] - conflicts[c[bestNode]][bestNode];
        }

        // Execute the move with the tenure computed in the previous iteration
        moveNodeToColorForTabu(bestNode, bestColor, g, c, nodesByColor, conflicts, nbcPosition,
                               neighbors, nodesInConflict, confPosition, tabuStatus,
                               totalIterations, tabuTenure);
        totalConflicts = bestValue;

        // Dynamic tenure (original: (int)(0.6 * nc) + rand() % 10)
        tabuTenure = (int)(alpha * nc) + std::rand() % L;

        if (totalConflicts < bestSolutionValue) bestSolutionValue = totalConflicts;
    }

    freeArrays(nodesByColor, conflicts, tabuStatus, nbcPosition, k, g.n);
    delete[] nodesInConflict;
    delete[] confPosition;

    *iterations = totalIterations;
    return bestSolutionValue;
}

static double calculate_population_std(const double *d, int n) {
    double s = 0, v = 0;
    for (int i = 0; i < n; i++) s += d[i];
    const double m = s / n;
    for (int i = 0; i < n; i++) v += (d[i] - m) * (d[i] - m);
    return std::sqrt(v / n);
}

static double calculate_median(const double *d, int n) {
    std::vector<double> t(d, d + n);
    std::sort(t.begin(), t.end());
    return (n % 2) ? t[n / 2] : 0.5 * (t[n / 2 - 1] + t[n / 2]);
}

static std::string now_str() {
    char buf[64];
    std::time_t raw = std::time(nullptr);
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&raw));
    return buf;
}

/* 0-indexed "u v" edge list -> gCol Graph (adjacency matrix, nbEdges), as
 * inputDimacsGraph() builds it from a .col file. Duplicates / self loops
 * are dropped. */
static bool load_edgelist(const char *path, int n, Graph &g) {
    std::FILE *f = std::fopen(path, "r");
    if (!f) { std::perror(path); return false; }
    g.resize(n);
    int u, v;
    while (std::fscanf(f, "%d %d", &u, &v) == 2) {
        if (u < 0 || v < 0 || u >= n || v >= n) {
            std::fprintf(stderr, "Edge (%d,%d) out of range for vertex_N=%d\n", u, v, n);
            std::fclose(f);
            return false;
        }
        if (u == v || g[u][v]) continue;
        g[u][v] = g[v][u] = 1;
        g.nbEdges++;
    }
    std::fclose(f);
    return true;
}

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    if (argc < 9) {
        std::printf("Abnormal parameter count.\n"
                    "usage: %s vertex_N color_num alpha L iter graph.edgelist single.csv "
                    "multi.csv [init=uniform|greedy]\n",
                    argv[0]);
        return -1;
    }
    const int vertex_N = std::atoi(argv[1]);
    const int color_num = std::atoi(argv[2]);
    const double alpha = std::atof(argv[3]);
    const int L = std::atoi(argv[4]);
    const int iter = std::atoi(argv[5]);
    const std::string init = argc > 9 ? argv[9] : "uniform";
    if (vertex_N <= 0 || color_num <= 0 || L <= 0 || iter <= 0 || alpha < 0) {
        std::fprintf(stderr, "vertex_N, color_num, L, iter must be > 0 and alpha >= 0\n");
        return 1;
    }
    if (init != "uniform" && init != "greedy") {
        std::fprintf(stderr, "init must be 'uniform' or 'greedy'\n");
        return 1;
    }

    Graph g;
    if (!load_edgelist(argv[6], vertex_N, g)) return 1;
    int **neighbors = new int *[g.n];
    makeAdjList(neighbors, g);
    int *coloring = new int[g.n];

    std::FILE *single = std::fopen(argv[7], "a");
    std::FILE *multi = std::fopen(argv[8], "a");

    std::printf("gCol TabuCol (-tt): n=%d m=%d k=%d alpha=%.3f L=%d iter=%d init=%s\n", vertex_N,
                g.nbEdges, color_num, alpha, L, iter, init.c_str());

    const std::string t_first = now_str();
    double sec_array[NUM_RUNS];
    double sec_sum = 0, sec_min = 0, sec_max = 0, fs_sum = 0;

    for (int run = 0; run < NUM_RUNS; ++run) {
        std::srand(BASE_SEED + (unsigned)run);

        long end_iter = 0;
        const auto t_start = std::chrono::steady_clock::now();
        const int fs = tabu_dyn(g, coloring, color_num, iter, alpha, L, init == "uniform",
                                neighbors, &end_iter);
        const auto t_end = std::chrono::steady_clock::now();
        const double sec = std::chrono::duration<double>(t_end - t_start).count();

        if (fs == 0) {  // independent check, outside the timed region
            int bad = 0;
            for (int i = 0; i < vertex_N; i++)
                for (int j = 1; j <= neighbors[i][0]; j++)
                    if (coloring[i] == coloring[neighbors[i][j]]) bad++;
            if (bad) std::printf("Error: invalid coloring (%d conflicts)\n", bad / 2);
        }

        std::printf("[run %d] The solved fs: %d - time : %f - iterations: %ld\n", run, fs, sec,
                    end_iter);

        if (run == 0 || sec < sec_min) sec_min = sec;
        if (run == 0 || sec > sec_max) sec_max = sec;
        sec_sum += sec;
        sec_array[run] = sec;
        fs_sum += fs;

        const std::string t_run = run == 0 ? t_first : now_str();
        if (single)  // time,run,alpha,fs,sec,max_iter,L,end_iter
            std::fprintf(single, "%s,%d,%f,%d,%f,%d,%d,%ld\n", t_run.c_str(), run, alpha, fs,
                         sec, iter, L, end_iter);
    }

    const double sec_med = calculate_median(sec_array, NUM_RUNS);
    std::printf("Sec sum : %f\nAvg: %f\nMedian: %f\n", sec_sum, sec_sum / NUM_RUNS, sec_med);
    if (multi)  // time,alpha,fs_avg,sec_avg,sec_min,sec_max,sec_std,max_iter,L,sec_med
        std::fprintf(multi, "%s,%f,%f,%f,%f,%f,%f,%d,%d,%f\n", t_first.c_str(), alpha,
                     fs_sum / NUM_RUNS, sec_sum / NUM_RUNS, sec_min, sec_max,
                     calculate_population_std(sec_array, NUM_RUNS), iter, L, sec_med);

    if (single) std::fclose(single);
    if (multi) std::fclose(multi);

    for (int i = 0; i < g.n; i++) delete[] neighbors[i];
    delete[] neighbors;
    delete[] coloring;
    return 0;
}

/*
 * Benchmark harness for the TabuCol of HEAD (Moalic & Gondran, 2018),
 * class TabouSearch (= "head -t" mode), with the same run scheme and CSV
 * layout as tabucol_hertz.c, but with the dynamic tabu tenure parameters
 * instead of rep / fixed tenure.
 *
 * Usage:
 *   tabucol_head_dyn <vertex_N> <color_num> <alpha> <L> <iter>
 *                    <graph.edgelist> <single.csv> <multi.csv>
 *
 *   alpha : lambda in  tt = rand[0,L) + lambda * F,  F = #conflicting vertices
 *           (HEAD default 0.6)
 *   L     : width of the random part. HEAD draws  (rand_r/RAND_MAX) * L,
 *           i.e. an integer in [0, L-1] (L only when rand_r == RAND_MAX).
 *           (HEAD default 10)
 *   iter  : maximum number of TabuCol iterations per run.
 *
 * Run r uses seed BASE_SEED + r for both rand() (initial coloring) and
 * TabouSearch::randSeed (rand_r: tie-breaking, tenure).
 *
 * Initial solution: uniformly random k-coloring, color = rand() % k (same as
 * tabucol_hertz). HEAD's own Solution::initRandom() uses
 * (rand()/(double)RAND_MAX)*k, which gives color == k when rand()==RAND_MAX
 * (1/32768 per vertex with MinGW's RAND_MAX), an out-of-range color; that is
 * why it is not used here.
 *
 * Timed region: initial coloring + TabouSearch::compute() (which builds the
 * conflict / delta tables), like the random coloring + search in
 * tabucol_hertz. Graph loading and table allocation are outside.
 *
 * Source change needed: tabouSearch.h, lambda and L moved from
 * "private static constexpr" to "public static inline" so they can be set
 * from the command line. The algorithm itself is untouched.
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

#include "graphe.h"
#include "solution.h"
#include "tabouSearch.h"

static const int NUM_RUNS = 35;
static const unsigned BASE_SEED = 1792829547u;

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

/* 0-indexed "u v" edge list -> HEAD Graph (same fields loadGraph() fills:
 * tConnect matrix, nbArretes, and tVoisins in ascending order like
 * buildVoisins()). Duplicate edges and self loops are dropped. */
static bool load_edgelist(const char *path, int n, Graph &g) {
    std::FILE *f = std::fopen(path, "r");
    if (!f) { std::perror(path); return false; }
    g.filename = path;
    g.nbSommets = n;
    g.nbArretes = 0;
    g.tConnect = new char *[n];
    for (int i = 0; i < n; i++) {
        g.tConnect[i] = new char[n];
        std::memset(g.tConnect[i], 0, n);
    }
    int u, v;
    while (std::fscanf(f, "%d %d", &u, &v) == 2) {
        if (u < 0 || v < 0 || u >= n || v >= n) {
            std::fprintf(stderr, "Edge (%d,%d) out of range for vertex_N=%d\n", u, v, n);
            std::fclose(f);
            return false;
        }
        if (u == v || g.tConnect[u][v]) continue;
        g.tConnect[u][v] = g.tConnect[v][u] = 1;
        g.nbArretes++;
    }
    std::fclose(f);
    g.tVoisins = new std::vector<int>[n];
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
            if (g.tConnect[i][j]) g.tVoisins[i].push_back(j);
    return true;
}

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    if (argc < 9) {
        std::printf("Abnormal parameter count.\n"
                    "usage: %s vertex_N color_num alpha L iter graph.edgelist single.csv multi.csv\n",
                    argv[0]);
        return -1;
    }
    const int vertex_N = std::atoi(argv[1]);
    const int color_num = std::atoi(argv[2]);
    const double alpha = std::atof(argv[3]);
    const int L = std::atoi(argv[4]);
    const int iter = std::atoi(argv[5]);
    if (vertex_N <= 0 || color_num <= 0 || L <= 0 || iter <= 0 || alpha < 0) {
        std::fprintf(stderr, "vertex_N, color_num, L, iter must be > 0 and alpha >= 0\n");
        return 1;
    }

    TabouSearch::lambda = alpha;
    TabouSearch::L = L;

    Graph g;
    if (!load_edgelist(argv[6], vertex_N, g)) return 1;

    std::FILE *single = std::fopen(argv[7], "a");
    std::FILE *multi = std::fopen(argv[8], "a");

    // Allocated once (outside the timed region); compute() re-initialises
    // every table from the given solution.
    TabouSearch ts(&g, color_num);
    Solution sol(&g, color_num);

    std::printf("HEAD TabouSearch: n=%d m=%d k=%d alpha=%.3f L=%d iter=%d\n", vertex_N,
                g.nbArretes, color_num, alpha, L, iter);

    const std::string t_first = now_str();
    double sec_array[NUM_RUNS];
    double sec_sum = 0, sec_min = 0, sec_max = 0, fs_sum = 0;

    for (int run = 0; run < NUM_RUNS; ++run) {
        const unsigned seed = BASE_SEED + static_cast<unsigned>(run);
        std::srand(seed);
        ts.randSeed = seed;

        const auto t_start = std::chrono::steady_clock::now();

        for (int i = 0; i < vertex_N; i++) sol.tColor[i] = std::rand() % color_num;
        sol.computeConflicts();

        int fs;
        long end_iter = 0;
        if (sol.nbEdgesConflict == 0) {
            fs = 0;  // compute() would return its "no solution" sentinel here
        } else {
            ts.compute(sol, iter);  // sol <- best solution found
            fs = sol.nbEdgesConflict;
            end_iter = ts.nbIterations;
        }

        const auto t_end = std::chrono::steady_clock::now();
        const double sec = std::chrono::duration<double>(t_end - t_start).count();

        if (fs == 0) {  // independent check, outside the timed region
            int bad = 0;
            for (int i = 0; i < vertex_N; i++)
                for (int j : g.tVoisins[i])
                    if (sol.tColor[i] == sol.tColor[j]) bad++;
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
    return 0;
}

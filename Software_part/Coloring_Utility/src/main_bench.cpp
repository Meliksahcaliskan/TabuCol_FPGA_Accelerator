/*
 * Benchmark harness for the TabuCol of ColoringUtility (Chalupa), class
 * tabu_base, in the mode compute.cpp calls "TabuCol with dynamic tabu tenure"
 * (tabucol(G, k, 6, 10, 1, t_max, stage=0, ...)). Same run scheme and CSV
 * layout as tabucol_hertz.c, but with the dynamic tenure parameters instead
 * of rep / fixed tenure.
 *
 * Usage:
 *   tabucol_coloringutility_dyn <vertex_N> <color_num> <alpha> <L> <iter>
 *                               <graph.edgelist> <single.csv> <multi.csv> [B=1]
 *
 *   tabu_base::insert_tabu():
 *       tenure = alpha_int * conflicts / 10 + random(0, A-1) + B
 *   with conflicts = #conflicting vertices. The harness passes
 *       alpha_int = round(alpha * 10)   (so alpha has 0.1 resolution;
 *                                        0.6 -> 6, as in compute.cpp)
 *       A = L                           (random part in [0, L-1]; default 10)
 *       B = 1 (optional 9th argument; compute.cpp uses 1)
 *   The tenure counts down once per iteration, so a move inserted with
 *   tenure T stays tabu for the next T iterations. With B = 1 this is one
 *   iteration longer than HEAD/gCol for the same draw; pass B = 0 to remove
 *   that offset (a draw giving tenure 0 then makes no move tabu).
 *
 *   iter : maximum number of TabuCol iterations per run.
 *
 * The search loop is the one in tabucol.cpp (stage 0 -> mutate_tabu()),
 * rewritten here only to (a) count iterations, (b) report the best
 * conflict count instead of only found / not found. tabucol.cpp's own loop
 * runs t_max + 1 iterations (it stops when t > t_max); here at most iter.
 *
 * Initial solution: color[v] = rand() % k after srand(BASE_SEED + r), i.e. the
 * SAME initial coloring as tabucol_hertz, HEAD, gCol and gcp_ahead for the same
 * run, loaded with tabu_base::assign_initial_solution() (a small BENCHMARK
 * ADDITION to tabu_base: generate_random() with the colors given; the
 * original generate_random() draws 1 + k*rand()/(RAND_MAX+1), a different
 * coloring for the same seed). Run r: srand(BASE_SEED + r); random_generator
 * (tie-breaking, tenure) also uses rand().
 * Timed region: random coloring + assign_initial_solution() (conflict
 * tables and fitness) + search, like the random coloring + search in tabucol_hertz.
 * tabu_base::init() is only allocation / zeroing and is done before the
 * timer (tabucol_hertz also allocates its matrices outside the timer).
 *   NOTE: init() also allocates CLUSTERS_MAX (2000) "cluster" objects
 *   (~200 KB each on Windows) for the crossover code, never touched here;
 *   another reason to keep init() out of the timed region.
 *   NOTE: tabu_base::deinit() frees only `colors` rows of tabu_matrix and
 *   neighbor_color_matrix (allocated with G->n rows): a small leak per run
 *   in the original code, harmless for 35 runs.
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

#include "graphs_common.h"
#include "tabu_base.h"

static const int NUM_RUNS = 5;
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

/* 0-indexed "u v" edge list -> ColoringUtility graph (n, m, density,
 * V[v].edgecount / V[v].sibl). Duplicate edges and self loops are dropped. */
static graph load_edgelist(const char *path, int n) {
    std::FILE *f = std::fopen(path, "r");
    if (!f) { std::perror(path); return nullptr; }
    std::vector<std::vector<refer>> adj(n);
    std::vector<char> seen((size_t)n * n, 0);
    unsigned long m = 0;
    int u, v;
    while (std::fscanf(f, "%d %d", &u, &v) == 2) {
        if (u < 0 || v < 0 || u >= n || v >= n) {
            std::fprintf(stderr, "Edge (%d,%d) out of range for vertex_N=%d\n", u, v, n);
            std::fclose(f);
            return nullptr;
        }
        if (u == v || seen[(size_t)u * n + v]) continue;
        seen[(size_t)u * n + v] = seen[(size_t)v * n + u] = 1;
        adj[u].push_back(v);
        adj[v].push_back(u);
        m++;
    }
    std::fclose(f);

    graph G = new graph_data;
    G->n = n;
    G->m = m;
    G->density = n > 1 ? 2.0 * m / ((double)n * (n - 1)) : 0.0;
    G->V = new vertex[n];
    for (int i = 0; i < n; i++) {
        std::sort(adj[i].begin(), adj[i].end());
        G->V[i].edgecount = (refer)adj[i].size();
        G->V[i].sibl = new refer[adj[i].size() + 1];
        for (size_t j = 0; j < adj[i].size(); j++) G->V[i].sibl[j] = adj[i][j];
    }
    return G;
}

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    if (argc < 9) {
        std::printf("Abnormal parameter count.\n"
                    "usage: %s vertex_N color_num alpha L iter graph.edgelist single.csv "
                    "multi.csv [B=1]\n",
                    argv[0]);
        return -1;
    }
    const int vertex_N = std::atoi(argv[1]);
    const int color_num = std::atoi(argv[2]);
    const double alpha = std::atof(argv[3]);
    const int L = std::atoi(argv[4]);
    const int iter = std::atoi(argv[5]);
    const int B = argc > 9 ? std::atoi(argv[9]) : 1;
    if (vertex_N <= 0 || color_num <= 0 || L <= 0 || iter <= 0 || alpha < 0 || B < 0) {
        std::fprintf(stderr, "vertex_N, color_num, L, iter must be > 0; alpha, B >= 0\n");
        return 1;
    }
    const int alpha_int = (int)std::lround(alpha * 10.0);
    if (std::fabs(alpha * 10.0 - alpha_int) > 1e-9)
        std::printf("Warning: alpha=%g rounded to %d/10 (tabu_base uses tenths)\n", alpha,
                    alpha_int);

    graph G = load_edgelist(argv[6], vertex_N);
    if (!G) return 1;

    std::FILE *single = std::fopen(argv[7], "a");
    std::FILE *multi = std::fopen(argv[8], "a");
    std::FILE *conflict_track = std::fopen("fs_track.csv", "w");

    long max_iter = 0;
    int max_iter_run = 0;

    std::printf("ColoringUtility tabu_base (mutate_tabu): n=%d m=%lu k=%d alpha=%d/10 A=L=%d "
                "B=%d iter=%d\n",
                vertex_N, G->m, color_num, alpha_int, L, B, iter);

    const long long m = (long long)G->m;
    std::vector<refer> init_col(vertex_N);
    const std::string t_first = now_str();
    double sec_array[NUM_RUNS];
    double sec_sum = 0, sec_min = 0, sec_max = 0, fs_sum = 0;
    
    std::fprintf(conflict_track, "Count,Conflict\n");
    for (int run = 0; run < NUM_RUNS; ++run) {
        std::srand(BASE_SEED + (unsigned)run);

        tabu_base *ts = new tabu_base();
        ts->init(G, (refer)color_num, alpha_int, L, B);

        const auto t_start = std::chrono::steady_clock::now();
        for (int v = 0; v < vertex_N; v++) init_col[v] = (refer)(std::rand() % color_num) + 1;
        ts->assign_initial_solution(init_col.data());

        // fitness = m - #conflicting edges (maximised); solved when fitness >= m
        long long best_fitness = ts->get_fitness();
        long t = 0;
        while (t < iter && ts->get_fitness() < m) {
            ts->mutate_tabu();
            if (ts->get_fitness() > best_fitness) best_fitness = ts->get_fitness();
            t++;
            std::fprintf(conflict_track, "%d,%d\n", run, ts->get_conflicting_vertices_count());
        }
        if (t >= max_iter){
            max_iter = t;
            max_iter_run = run;
            
        }
            

        const auto t_end = std::chrono::steady_clock::now();
        const double sec = std::chrono::duration<double>(t_end - t_start).count();
        const int fs = (int)(m - best_fitness);

        if (fs == 0) {  // independent check, outside the timed region
            const refer *c = ts->get_solution();
            int bad = 0;
            for (int i = 0; i < vertex_N; i++)
                for (refer j = 0; j < G->V[i].edgecount; j++)
                    if (c[i] == c[G->V[i].sibl[j]]) bad++;
            if (bad) std::printf("Error: invalid coloring (%d conflicts)\n", bad / 2);
        }
        ts->deinit();
        delete ts;

        std::printf("[run %d] The solved fs: %d - time : %f - iterations: %ld\n", run, fs, sec, t);

        if (run == 0 || sec < sec_min) sec_min = sec;
        if (run == 0 || sec > sec_max) sec_max = sec;
        sec_sum += sec;
        sec_array[run] = sec;
        fs_sum += fs;

        const std::string t_run = run == 0 ? t_first : now_str();
        if (single)  // time,run,alpha,fs,sec,max_iter,L,end_iter
            std::fprintf(single, "%s,%d,%f,%d,%f,%d,%d,%ld\n", t_run.c_str(), run, alpha, fs,
                         sec, iter, L, t);
    }

    const double sec_med = calculate_median(sec_array, NUM_RUNS);
    std::printf("Sec sum : %f\nAvg: %f\nMedian: %f\n", sec_sum, sec_sum / NUM_RUNS, sec_med);
    if (multi)  // time,alpha,fs_avg,sec_avg,sec_min,sec_max,sec_std,max_iter,L,sec_med
        std::fprintf(multi, "%s,%f,%f,%f,%f,%f,%f,%d,%d,%f\n", t_first.c_str(), alpha,
                     fs_sum / NUM_RUNS, sec_sum / NUM_RUNS, sec_min, sec_max,
                     calculate_population_std(sec_array, NUM_RUNS), iter, L, sec_med);

    std::printf("Max Iter : %d\n", max_iter_run);
    if (single) std::fclose(single);
    if (multi) std::fclose(multi);
    if (conflict_track) std::fclose(conflict_track);
    return 0;
}

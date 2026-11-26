/*
 * Benchmark harness for the original CoCoThink TabuCol (C++), with the same
 * command line and CSV output as tabucol_hertz.c.
 * The original hard-coded entry point is kept in main_original.cpp.
 *
 * Usage:
 *   tabucol_cocothink_cpp <vertex_N> <color_num> <rep> <tabu_tenure> <iter>
 *                         <graph.edgelist> <single.csv> <multi.csv>
 *
 *   - Same 8 arguments as tabucol_hertz.  rep and tabu_tenure are not used
 *     by this TabuCol (full scan, tenure = iter + f + rand()%10); they are
 *     only written to the CSV.  iter -> maxIterationNum.
 *   - The TabuCol / UndiGraph classes are used unchanged.  Each run constructs
 *     a new TabuCol (random initial coloring + adjacent-color table) and calls
 *     tabuSearch(); both are inside the timed region, as the random initial
 *     coloring is in tabucol_hertz.
 *   - tabuSearch() itself prints "Success" + "Number of Iterations: N" or
 *     "Not Found" (original behaviour, outside the inner loop).
 *   - Logged fs = bestF (best number of conflicting edges in the run);
 *     0 when the run succeeds.
 *
 * Graph input: 0-indexed "u v" edge list (the tabucol_hertz format), loaded
 * into UndiGraph exactly as createFromCol() would (both directions pushed).
 */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>

#include "TabuCol.h"
#include "UndiGraph.h"

static double calculate_population_std(const double *data, int n) {
    double sum = 0.0, var = 0.0;
    for (int i = 0; i < n; i++) sum += data[i];
    const double mean = sum / n;
    for (int i = 0; i < n; i++) var += (data[i] - mean) * (data[i] - mean);
    return std::sqrt(var / n);
}

static double calculate_median(const double *data, int n) {
    std::vector<double> tmp(data, data + n);
    std::sort(tmp.begin(), tmp.end());
    return (n % 2) ? tmp[n / 2] : 0.5 * (tmp[n / 2 - 1] + tmp[n / 2]);
}

// Number of independent runs.  Run r uses seed BASE_SEED + r (same scheme as
// tabucol_hertz.c), so a run does not depend on the previous runs / max_iter.
static constexpr int NUM_RUNS = 35;
static constexpr unsigned BASE_SEED = 1792829547u;

static std::string now_str() {
    char buf[64];
    std::time_t raw = std::time(nullptr);
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&raw));
    return buf;
}

static bool load_edgelist(UndiGraph &g, const std::string &path, const int vertex_N) {
    std::ifstream input(path);
    if (!input) {
        std::perror(path.c_str());
        return false;
    }
    g.vertexNum = vertex_N;
    g.edge = new vector<int>[vertex_N];
    int v1, v2;
    while (input >> v1 >> v2) {
        if (v1 < 0 || v2 < 0 || v1 >= vertex_N || v2 >= vertex_N) {
            std::fprintf(stderr, "Edge (%d,%d) out of range for vertex_N=%d\n", v1, v2,
                         vertex_N);
            return false;
        }
        g.edge[v1].push_back(v2);
        g.edge[v2].push_back(v1);
    }
    return true;
}

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    if (argc < 9) {
        std::printf("Abnormal parameter count.\n"
                    "usage: %s vertex_N color_num rep tabu_tenure iter graph single.csv "
                    "multi.csv\n",
                    argv[0]);
        return -1;
    }
    const int vertex_N = std::atoi(argv[1]);
    const int color_num = std::atoi(argv[2]);
    const int rep = std::atoi(argv[3]);          // unused by TabuCol, logged
    const int tabu_tenure = std::atoi(argv[4]);  // unused by TabuCol, logged
    const int iter = std::atoi(argv[5]);

    UndiGraph g;
    if (!load_edgelist(g, argv[6], vertex_N)) return 1;

    std::FILE *single = std::fopen(argv[7], "a");
    std::FILE *multi = std::fopen(argv[8], "a");

    const std::string t_first = now_str();

    double sec_array[NUM_RUNS];
    double sec_sum = 0, sec_min = 0, sec_max = 0, fs_sum = 0;

    for (int run = 0; run < NUM_RUNS; ++run) {
        std::srand(BASE_SEED + static_cast<unsigned>(run));  // TabuCol uses rand()

        const auto t_start = std::chrono::steady_clock::now();

        TabuCol t(g, color_num, iter);  // random init + adjacent color table
        t.tabuSearch();

        const auto t_end = std::chrono::steady_clock::now();
        const double sec = std::chrono::duration<double>(t_end - t_start).count();
        const int fs = t.bestF;
        const int end_iter = t.getIter();  // iterations done by tabuSearch()

        std::printf("[run %d] The solved fs: %d - time : %f - iterations: %d\n", run, fs, sec,
                    end_iter);

        if (run == 0) sec_min = sec_max = sec;
        if (sec < sec_min) sec_min = sec;
        if (sec > sec_max) sec_max = sec;
        sec_sum += sec;
        sec_array[run] = sec;
        fs_sum += fs;

        const std::string t_run = run == 0 ? t_first : now_str();
        if (single)
            // time,run,rep,fs,sec,max_iter,tenure,end_iter (as tabucol_hertz)
            std::fprintf(single, "%s,%d,%d,%d,%f,%d,%d,%d\n", t_run.c_str(), run, rep, fs,
                         sec, iter, tabu_tenure, end_iter);
    }

    const double sec_med = calculate_median(sec_array, NUM_RUNS);
    std::printf("Sec sum : %f\nAvg: %f\nMedian: %f\n", sec_sum, sec_sum / NUM_RUNS, sec_med);
    if (multi)
        // time,rep,fs_avg,sec_avg,sec_min,sec_max,sec_std,max_iter,tenure,Solve_time_med
        std::fprintf(multi, "%s,%d,%f,%f,%f,%f,%f,%d,%d,%f\n", t_first.c_str(), rep,
                     fs_sum / NUM_RUNS, sec_sum / NUM_RUNS, sec_min, sec_max,
                     calculate_population_std(sec_array, NUM_RUNS), iter, tabu_tenure,
                     sec_med);

    if (single) std::fclose(single);
    if (multi) std::fclose(multi);
    return 0;
}

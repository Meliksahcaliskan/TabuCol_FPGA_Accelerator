/*
 * Benchmark harness for gcp_ahead's original tabu_col() (C++), with the same
 * command line and CSV output as tabucol_hertz.c.
 * The original AHEAD program entry point is kept in main_original.cpp.
 *
 * Usage:
 *   tabucol_gcp_ahead_cpp <vertex_N> <color_num> <rep> <tabu_tenure> <iter>
 *                         <graph.edgelist> <single.csv> <multi.csv>
 *                         [alpha=0.6] [random_min=0] [random_max=10]
 *                         [time_limit_s=3600] [verbose=0] [init=uniform]
 *
 *   - First 8 arguments identical to tabucol_hertz.  rep and tabu_tenure are
 *     not used by TabuCol (full scan, dynamic tenure); they are only written
 *     to the CSV.  iter -> ParamLS.max_iterations.
 *   - Optional arguments default to parameters/local_search/tabu_col.json
 *     and the gcp_ahead command-line defaults (-t 3600).
 *   - verbose=1 reproduces the original behaviour of printing a CSV line on
 *     every new best solution (I/O inside the timed loop, off by default for
 *     fair timing, like tabucol_hertz with LOG_MOVES=0).
 *
 * Initial solution (init argument):
 *   uniform (default) - uniformly random k-coloring, every vertex gets a
 *                       color drawn from U[0, k-1], as in tabucol_hertz and
 *                       CoCoThink.  Built with Solution::add_to_color(), so
 *                       the original sources are untouched.  gcp_ahead's
 *                       Solution cannot hold an empty color class, so in the
 *                       rare case that a draw leaves a color unused, the
 *                       draw is repeated (all k colors are always present).
 *   greedy            - original gcp_ahead behaviour for tabu_col.json
 *                       ("initialization": "random" = greedy_random(): a
 *                       legal coloring with > k colors, then tabu_col reduces
 *                       it to k colors with reduce_nb_colors_illegal()).
 * Then tabu_col(solution, param) runs with use_target = true (fixed k).
 * Building the initial solution is inside the timed region, as the random
 * initial coloring is in tabucol_hertz.
 *
 * Graph input: 0-indexed "u v" edge list (the tabucol_hertz format).  It is
 * turned into the same Graph object load_graph() builds from a .col file
 * (duplicate edges removed, adjacency matrix + neighbourhood lists).
 */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Graph.hpp"
#include "GreedyAlgorithm.hpp"
#include "LocalSearchAlgorithm.hpp"
#include "Parameters.hpp"
#include "Solution.hpp"
#include "random_generator.hpp"

using namespace graph_instance;
using namespace parameters_search;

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

static std::string now_str() {
    char buf[64];
    std::time_t raw = std::time(nullptr);
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&raw));
    return buf;
}

static bool load_edgelist(const std::string &path, const int nb_vertices) {
    std::ifstream file(path);
    if (!file) {
        std::perror(path.c_str());
        return false;
    }
    std::vector<std::vector<bool>> adjacency_matrix(
        nb_vertices, std::vector<bool>(nb_vertices, false));
    std::vector<std::vector<int>> neighborhood(nb_vertices);
    std::vector<std::pair<int, int>> edges_list;
    int nb_edges = 0;
    int v1 = 0, v2 = 0;
    while (file >> v1 >> v2) {
        if (v1 < 0 || v2 < 0 || v1 >= nb_vertices || v2 >= nb_vertices) {
            std::fprintf(stderr, "Edge (%d,%d) out of range for vertex_N=%d\n", v1, v2,
                         nb_vertices);
            return false;
        }
        if (v1 > v2) std::swap(v1, v2);
        if (not adjacency_matrix[v1][v2]) {
            adjacency_matrix[v1][v2] = true;
            adjacency_matrix[v2][v1] = true;
            neighborhood[v1].push_back(v2);
            neighborhood[v2].push_back(v1);
            edges_list.emplace_back(v1, v2);
            ++nb_edges;
        }
    }
    std::vector<int> degrees(nb_vertices, 0);
    for (int v = 0; v < nb_vertices; ++v)
        degrees[v] = static_cast<int>(neighborhood[v].size());

    graph = std::make_unique<Graph>(path, nb_vertices, nb_edges, adjacency_matrix,
                                    neighborhood, degrees, edges_list);
    return true;
}

// Uniformly random k-coloring (each vertex: color ~ U[0, k-1], using the
// gcp_ahead RNG).  Colors are created by add_to_color(v, -1) the first time a
// label is drawn, which only renames the labels, so the distribution is the
// same as drawing the color ids directly.  Redraw if a color is unused.
static void uniform_random_coloring(Solution &solution, const int k) {
    const int n = graph->nb_vertices;
    std::uniform_int_distribution<int> distribution(0, k - 1);
    std::vector<int> label(n);
    std::vector<int> used(k);
    int nb_used = 0;
    do {
        std::fill(used.begin(), used.end(), 0);
        nb_used = 0;
        for (int v = 0; v < n; ++v) {
            label[v] = distribution(rd::generator);
            if (used[label[v]]++ == 0) ++nb_used;
        }
    } while (nb_used < k && n >= k);

    std::vector<int> color_id(k, -1);
    for (int v = 0; v < n; ++v) {
        int &id = color_id[label[v]];
        if (id == -1)
            id = solution.add_to_color(v, -1);  // creates the next color
        else
            solution.add_to_color(v, id);
    }
}

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    if (argc < 9) {
        std::printf("Abnormal parameter count.\n"
                    "usage: %s vertex_N color_num rep tabu_tenure iter graph single.csv "
                    "multi.csv [alpha=0.6] [random_min=0] [random_max=10] "
                    "[time_limit_s=3600] [verbose=0] [init=uniform|greedy]\n",
                    argv[0]);
        return -1;
    }
    const int vertex_N = std::atoi(argv[1]);
    const int color_num = std::atoi(argv[2]);
    const int rep = std::atoi(argv[3]);          // unused by TabuCol, logged
    const int tabu_tenure = std::atoi(argv[4]);  // unused by TabuCol, logged
    const int iter = std::atoi(argv[5]);
    const std::string graph_path = argv[6];
    const double alpha = argc > 9 ? std::atof(argv[9]) : 0.6;
    const int random_min = argc > 10 ? std::atoi(argv[10]) : 0;
    const int random_max = argc > 11 ? std::atoi(argv[11]) : 10;
    const int time_limit = argc > 12 ? std::atoi(argv[12]) : 3600;
    const bool verbose = argc > 13 && std::atoi(argv[13]) != 0;
    const std::string init = argc > 14 ? argv[14] : "uniform";
    if (init != "uniform" && init != "greedy") {
        std::fprintf(stderr, "init must be 'uniform' or 'greedy'\n");
        return 1;
    }

    if (!load_edgelist(graph_path, vertex_N)) return 1;

    // Run r uses seed BASE_SEED + r (same scheme as tabucol_hertz.c), so a run
    // does not depend on the previous runs / max_iter.
    constexpr int NUM_RUNS = 35;
    constexpr unsigned BASE_SEED = 1792829547u;

    const std::string parameters_json =
        "{\"method\":\"local_search\",\"name\":\"tabu_col\",\"pseudo\":\"TabuCol\","
        "\"initialization\":\"random\",\"tabu_iter\":{\"alpha\":" +
        std::to_string(alpha) + ",\"random\":{\"min\":" + std::to_string(random_min) +
        ",\"max\":" + std::to_string(random_max) + "}}}";

    const ParamLS param{"tabu_col", "TabuCol", alpha,   random_min,
                        random_max, time_limit, iter,   verbose};

    std::FILE *single = std::fopen(argv[7], "a");
    std::FILE *multi = std::fopen(argv[8], "a");

    const std::string t_first = now_str();

    std::printf("gcp_ahead tabu_col (C++): alpha=%.3f random=[%d,%d] time_limit=%ds "
                "verbose=%d init=%s\n",
                alpha, random_min, random_max, time_limit, verbose ? 1 : 0,
                init.c_str());

    double sec_array[NUM_RUNS];
    double sec_sum = 0, sec_min = 0, sec_max = 0, fs_sum = 0;

    for (int run = 0; run < NUM_RUNS; ++run) {
        const unsigned run_seed = BASE_SEED + static_cast<unsigned>(run);
        rd::generator.seed(run_seed);

        // global search parameters (fixed k, time limit counted from this run).
        // Created before the timer starts: the constructor prints two '#'
        // header lines to stdout, which must not be part of the measured time.
        parameters = std::make_unique<Parameters>(
            graph_path, color_num, /*use_target=*/true, static_cast<int>(run_seed),
            std::chrono::high_resolution_clock::now(), time_limit, iter, "",
            parameters_json);

        const auto t_start = std::chrono::steady_clock::now();

        Solution solution;
        if (init == "uniform")
            uniform_random_coloring(solution, color_num);
        else
            greedy_random(solution);

        int fs;
        long end_iter = 0;  // iterations done by tabu_col (0 if it was not needed)
        if (init == "greedy" && solution.nb_colors() <= color_num) {
            // greedy already found a legal coloring with <= k colors.
            // (Original tabu_col would idle until the time limit here.)
            fs = solution.penalty();
        } else {
            tabu_col(solution, param);  // solution <- best solution found
            fs = solution.penalty();
            end_iter = tabu_col_last_turn;
        }

        const auto t_end = std::chrono::steady_clock::now();
        const double sec = std::chrono::duration<double>(t_end - t_start).count();

        if (fs == 0 && !solution.check_solution())
            std::printf("Error: invalid coloring\n");

        std::printf("[run %d] The solved fs: %d - time : %f - iterations: %ld\n", run, fs,
                    sec, end_iter);

        if (run == 0) sec_min = sec_max = sec;
        if (sec < sec_min) sec_min = sec;
        if (sec > sec_max) sec_max = sec;
        sec_sum += sec;
        sec_array[run] = sec;
        fs_sum += fs;

        const std::string t_run = run == 0 ? t_first : now_str();
        if (single)
            // time,run,rep,fs,sec,max_iter,tenure,end_iter (as tabucol_hertz)
            std::fprintf(single, "%s,%d,%d,%d,%f,%d,%d,%ld\n", t_run.c_str(), run, rep, fs,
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

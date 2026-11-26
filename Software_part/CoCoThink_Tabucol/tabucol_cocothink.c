/*
 * tabucol_cocothink.c
 *
 * C port of CoCoThink_Tabucol/TabuCol.cpp (Guan, 2020), wrapped in the same
 * command line / benchmark harness as tabucol_hertz.c so the results are
 * directly comparable.
 *
 * Usage (identical to tabucol_hertz):
 *   tabucol_cocothink <vertex_N> <color_num> <rep> <tabu_tenure> <iter>
 *                     <graph.edgelist> <single.csv> <multi.csv>
 *
 *   rep and tabu_tenure are NOT used by this algorithm (it scans the whole
 *   neighbourhood and uses the dynamic tenure  iter + f + rand()%10).
 *   They are accepted only so existing scripts keep working, and they are
 *   written to the CSV unchanged.
 *
 * Algorithm (faithful to the original):
 *   - uniformly random initial coloring
 *   - adjColTab[v][c]  = number of neighbours of v with color c
 *   - tabuTenure[v][c] = iteration until which moving v to c is tabu
 *   - each iteration: scan every conflicting vertex and every other color,
 *     keep the best non-tabu and the best tabu moves (ties kept in lists),
 *     aspiration: take a tabu move if  f + tabuMin < bestF  and
 *                 tabuMin < nontabuMin,
 *     pick uniformly at random among the tied best moves
 *   - after the move: tabuTenure[v][old] = iter + f + rand()%10
 *
 * Differences to the C++ original (intentional):
 *   - Graph input is the 0-indexed "u v" edge list used by tabucol_hertz,
 *     not DIMACS .col.
 *   - If there is no admissible move (all moves tabu and aspiration fails),
 *     the original calls rand() % 0 (undefined behaviour / crash).  Here the
 *     best tabu move is taken instead; if there is no move at all the
 *     iteration is skipped.
 *   - In original C++ the returned/logged fs is the BEST f reached in the run (bestF).
 *     (tabucol_hertz and this C version logs the final f; both are 0 when the run succeeds.)
 *   - RNG: rand() with the same srand() seed as tabucol_hertz.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <limits.h>

/* 1 = write every applied move to C_cocothink_log.txt (like tabucol_hertz).
 * Kept 0 by default because file I/O inside the loop distorts the timing. */
#ifndef LOG_MOVES
#define LOG_MOVES 0
#endif

/*------------------ Graph (adjacency lists) ------------------*/
static int  *edge_count;      /* degree of each vertex          */
static int **adj;             /* adj[v][0..edge_count[v]-1]     */

/*------------------ Search state ------------------*/
static int  *sol;             /* color of each vertex           */
static int **adjColTab;       /* [v][c]                         */
static int **tabuTenure;      /* [v][c]                         */

typedef struct { int vertex; int color; } move_t;
static move_t *tabuMoveList, *nontabuMoveList;   /* capacity n*k */

#if LOG_MOVES
static FILE *log_file;
#endif

/* uniform integer in [0, n) also for n > RAND_MAX (MinGW RAND_MAX = 32767) */
static inline int rand_index(int n) {
    if ((long long)n <= (long long)RAND_MAX + 1)
        return rand() % n;
    unsigned long long r = ((unsigned long long)rand() << 30) ^
                           ((unsigned long long)rand() << 15) ^ (unsigned)rand();
    return (int)(r % (unsigned long long)n);
}

static double calculate_population_std(const double *data, int n) {
    double sum = 0.0, var = 0.0;
    for (int i = 0; i < n; i++) sum += data[i];
    double mean = sum / n;
    for (int i = 0; i < n; i++) var += (data[i] - mean) * (data[i] - mean);
    return sqrt(var / n);
}

/* returns best f reached; *sec = wall time; *iters_done = iterations used */
static int solve(int n, int k, int maxIter, double *sec, long *iters_done) {
    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    int f = 0, bestF, iter = 0;

    for (int v = 0; v < n; v++) {
        memset(adjColTab[v], 0, sizeof(int) * k);
        memset(tabuTenure[v], 0, sizeof(int) * k);
    }

    /* select a solution randomly */
    for (int v = 0; v < n; v++)
        sol[v] = rand() % k;

    /* init Adjacent_Color_Table & f */
    for (int v = 0; v < n; v++) {
        int ci = sol[v];
        for (int j = 0; j < edge_count[v]; j++) {
            int cj = sol[adj[v][j]];
            if (ci == cj) ++f;
            ++adjColTab[v][cj];
        }
    }
    f /= 2;
    bestF = f;

    while (f > 0 && iter < maxIter) {
        ++iter;

        /* ------------------------- findMove ------------------------- */
        int nTabu = 0, nNon = 0;
        int tabuMin = INT_MAX, nonMin = INT_MAX;

        for (int v = 0; v < n; v++) {
            int *row = adjColTab[v];
            int cur = sol[v];
            if (row[cur] > 0) {
                for (int c = 0; c < k; c++) {
                    if (c == cur) continue;
                    int d = row[c] - row[cur];
                    if (tabuTenure[v][c] < iter) {
                        if (d <= nonMin) {
                            if (d < nonMin) { nNon = 0; nonMin = d; }
                            nontabuMoveList[nNon].vertex = v;
                            nontabuMoveList[nNon].color = c;
                            nNon++;
                        }
                    } else {
                        if (d <= tabuMin) {
                            if (d < tabuMin) { nTabu = 0; tabuMin = d; }
                            tabuMoveList[nTabu].vertex = v;
                            tabuMoveList[nTabu].color = c;
                            nTabu++;
                        }
                    }
                }
            }
        }

        int mv, mc, md;
        if (nTabu > 0 && (long long)f + tabuMin < bestF && tabuMin < nonMin) {
            int r = rand_index(nTabu);              /* aspiration */
            mv = tabuMoveList[r].vertex; mc = tabuMoveList[r].color; md = tabuMin;
        } else if (nNon > 0) {
            int r = rand_index(nNon);
            mv = nontabuMoveList[r].vertex; mc = nontabuMoveList[r].color; md = nonMin;
        } else if (nTabu > 0) {                     /* original: rand()%0 */
            int r = rand_index(nTabu);
            mv = tabuMoveList[r].vertex; mc = tabuMoveList[r].color; md = tabuMin;
        } else {
            continue;
        }

        /* ------------------------- makeMove ------------------------- */
        int oriCol = sol[mv];
        sol[mv] = mc;
        f += md;
        if (f < bestF) bestF = f;
        tabuTenure[mv][oriCol] = iter + f + rand() % 10;
        for (int j = 0; j < edge_count[mv]; j++) {
            int u = adj[mv][j];
            --adjColTab[u][oriCol];
            ++adjColTab[u][mc];
        }
#if LOG_MOVES
        fprintf(log_file, "x%d->%dx\n", mv, mc);
#endif
    }

    clock_gettime(CLOCK_MONOTONIC, &t_end);
    *sec = (double)(t_end.tv_sec - t_start.tv_sec) +
           (double)(t_end.tv_nsec - t_start.tv_nsec) * 1e-9;
    *iters_done = iter;

    /* verify (outside timing) */
    if (f == 0) {
        for (int v = 0; v < n; v++)
            for (int j = 0; j < edge_count[v]; j++)
                if (sol[v] == sol[adj[v][j]]) { printf("Error: invalid coloring\n"); v = n; break; }
    }
    return bestF;
}

static int read_graph(const char *path, int n) {
    FILE *g = fopen(path, "r");
    if (!g) { perror(path); return -1; }
    int a, b;
    edge_count = calloc(n, sizeof(int));
    while (fscanf(g, "%d %d", &a, &b) == 2) {
        if (a < 0 || b < 0 || a >= n || b >= n) {
            fprintf(stderr, "Edge (%d,%d) out of range for vertex_N=%d\n", a, b, n);
            fclose(g); return -1;
        }
        edge_count[a]++; edge_count[b]++;
    }
    adj = malloc(n * sizeof(int *));
    int *fill = calloc(n, sizeof(int));
    for (int v = 0; v < n; v++) adj[v] = malloc((edge_count[v] ? edge_count[v] : 1) * sizeof(int));
    rewind(g);
    while (fscanf(g, "%d %d", &a, &b) == 2) {
        adj[a][fill[a]++] = b;
        adj[b][fill[b]++] = a;
    }
    free(fill);
    fclose(g);
    return 0;
}

static void now_str(char *buf, size_t len) {
    time_t raw = time(NULL);
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", localtime(&raw));
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);

    if (argc < 9) {
        printf("Abnormal parameter count.\n"
               "usage: %s vertex_N color_num rep tabu_tenure iter graph single.csv multi.csv\n",
               argv[0]);
        return -1;
    }
    int n = atoi(argv[1]);
    int k = atoi(argv[2]);
    int rep = atoi(argv[3]);          /* unused by the algorithm, logged */
    int tabu_tenure = atoi(argv[4]);  /* unused by the algorithm, logged */
    int iter = atoi(argv[5]);
    const char *graph_path = argv[6];

#if LOG_MOVES
    log_file = fopen("C_cocothink_log.txt", "w");
#endif

    if (read_graph(graph_path, n) != 0) return 1;

    sol = malloc(n * sizeof(int));
    adjColTab = malloc(n * sizeof(int *));
    tabuTenure = malloc(n * sizeof(int *));
    for (int v = 0; v < n; v++) {
        adjColTab[v] = malloc(k * sizeof(int));
        tabuTenure[v] = malloc(k * sizeof(int));
    }
    tabuMoveList = malloc((size_t)n * k * sizeof(move_t));
    nontabuMoveList = malloc((size_t)n * k * sizeof(move_t));

    srand(1792829547);   /* same seed as tabucol_hertz */

    FILE *single = fopen(argv[7], "a");
    FILE *multi = fopen(argv[8], "a");

    char t_first[64], t_run[64];
    now_str(t_first, sizeof t_first);

    double sec, sec_sum = 0, sec_min = 0, sec_max = 0, sec_array[5];
    double fs_sum = 0;

    for (int run = 0; run < 5; run++) {
        long used;
        int fs = solve(n, k, iter, &sec, &used);
        printf("The solved fs: %d - time : %f - iterations: %ld\n", fs, sec, used);

        if (run == 0) { sec_min = sec_max = sec; }
        if (sec < sec_min) sec_min = sec;
        if (sec > sec_max) sec_max = sec;
        sec_sum += sec;
        sec_array[run] = sec;
        fs_sum += fs;

        now_str(t_run, sizeof t_run);
        /* time,run,rep,fs,sec,max_iter,tenure,end_iter (as tabucol_hertz) */
        if (single)
            fprintf(single, "%s,%d,%d,%d,%f,%d,%d,%ld\n",
                    run == 0 ? t_first : t_run, run, rep, fs, sec, iter, tabu_tenure, used);
    }

    printf("Sec sum : %f\nAvg: %f\n", sec_sum, sec_sum / 5.0);
    if (multi)
        fprintf(multi, "%s,%d,%f,%f,%f,%f,%f,%d,%d\n", t_first, rep, fs_sum / 5.0,
                sec_sum / 5.0, sec_min, sec_max, calculate_population_std(sec_array, 5),
                iter, tabu_tenure);

    if (single) fclose(single);
    if (multi) fclose(multi);
#if LOG_MOVES
    fclose(log_file);
#endif
    for (int v = 0; v < n; v++) { free(adj[v]); free(adjColTab[v]); free(tabuTenure[v]); }
    free(adj); free(adjColTab); free(tabuTenure); free(edge_count); free(sol);
    free(tabuMoveList); free(nontabuMoveList);
    return 0;
}

/*
 * tabucol_gcp_ahead.c
 *
 * C port of tabu_col() from gcp_ahead (Cyril Grelier), LocalSearchAlgorithm.cpp,
 * together with the parts of the Solution class it uses, wrapped in the same
 * command line / benchmark harness as tabucol_hertz.c.
 *
 * Usage:
 *   tabucol_gcp_ahead <vertex_N> <color_num> <rep> <tabu_tenure> <iter>
 *                     <graph.edgelist> <single.csv> <multi.csv>
 *                     [alpha=0.6] [random_min=0] [random_max=10]
 *                     [time_limit_s=3600] [init=uniform|greedy]
 *
 *   The first 8 arguments are identical to tabucol_hertz.  rep and
 *   tabu_tenure are NOT used (full neighbourhood scan, dynamic tenure);
 *   they are only written to the CSV.  The optional arguments default to
 *   the values of parameters/local_search/tabu_col.json and the gcp_ahead
 *   command-line defaults.
 *
 * Faithful to the original:
 *   - init "greedy" (optional; gcp_ahead's original start for tabu_col.json)
 *     = greedy_random(): vertices in index order,
 *     each gets a random conflict-free existing color or a new color
 *     (legal coloring, usually > k colors), then reduce_nb_colors_illegal(k):
 *     keep the k largest color classes (stable sort), put every other vertex
 *     on a random least-conflicting color.
 *   - Solution state: _conflicts[c][v] and _deltas[c][v] (color-major),
 *     sorted vector of conflicting vertices (insert/erase with memmove),
 *     color sizes, penalty; move_to_color() updates all of them exactly as
 *     the C++ code does (including the O(k) delta loops).
 *   - Scan: all vertices with conflicts x all other colors, prune
 *     d > best_current, tabu if tabu_matrix[v][c] >= turn unless
 *     penalty + d < best_found, ties collected, random choice.
 *   - Tenure: turn + U[random_min, random_max] + (long)(|C| * alpha),
 *     |C| = number of conflicting vertices after the move.
 *   - Full copy of the solution state on every new best (as best_solution =
 *     solution).
 *   - Time limit checked every iteration.
 *
 * Differences (intentional):
 *   - asserts / check_solution() are not ported (= release build, NDEBUG).
 *   - verbose CSV printing on every new best is not ported.
 *   - Only the fixed-k mode (use_target = true, the default) is ported.
 *   - RNG: rand() with the same srand() seed as tabucol_hertz, instead of
 *     std::mt19937 (same distributions: uniform choice / uniform int).
 *   - init "uniform" (DEFAULT) starts from a uniformly random k-coloring,
 *     like Hertz and CoCoThink, for an apples-to-apples comparison.  Same
 *     default as gcp_ahead/src/main.cpp.  (The C++ harness redraws if a color
 *     ends up unused, because gcp_ahead's Solution cannot hold an empty color;
 *     this port, like Hertz and CoCoThink, keeps empty colors as valid targets.)
 *   - Logged fs = best penalty reached in the run (best_found).
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <limits.h>

#ifndef LOG_MOVES
#define LOG_MOVES 0
#endif

/*------------------ Graph ------------------*/
static int   N;
static int  *degree;
static int **nbr;

#if LOG_MOVES
static FILE *log_file;
#endif

static inline int rand_index(int n) {
    if ((long long)n <= (long long)RAND_MAX + 1)
        return rand() % n;
    unsigned long long r = ((unsigned long long)rand() << 30) ^
                           ((unsigned long long)rand() << 15) ^ (unsigned)rand();
    return (int)(r % (unsigned long long)n);
}

static double now_sec(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/*------------------ sorted int vector ------------------*/
typedef struct { int *a; int n; } sorted_vec;

static void insert_sorted(sorted_vec *s, int value) {      /* upper_bound + insert */
    int lo = 0, hi = s->n;
    while (lo < hi) { int mid = (lo + hi) >> 1; if (s->a[mid] <= value) lo = mid + 1; else hi = mid; }
    memmove(&s->a[lo + 1], &s->a[lo], (size_t)(s->n - lo) * sizeof(int));
    s->a[lo] = value;
    s->n++;
}

static void erase_sorted(sorted_vec *s, int value) {       /* lower_bound + erase */
    int lo = 0, hi = s->n;
    while (lo < hi) { int mid = (lo + hi) >> 1; if (s->a[mid] < value) lo = mid + 1; else hi = mid; }
    if (lo < s->n && s->a[lo] == value) {
        memmove(&s->a[lo], &s->a[lo + 1], (size_t)(s->n - lo - 1) * sizeof(int));
        s->n--;
    }
}

/*------------------ Solution ------------------*/
typedef struct {
    int   nb_colors;
    int   cap;            /* allocated color rows                   */
    int  *colors;         /* [v], -1 = uncolored                     */
    int **conflicts;      /* [c][v] number of neighbours of v with c */
    int **deltas;         /* [c][v] (only after init_deltas)         */
    int  *color_size;     /* [c]                                     */
    int   penalty;        /* number of conflicting edges             */
    sorted_vec conflicting;
} Solution;

static void sol_init(Solution *s, int cap) {
    s->nb_colors = 0;
    s->cap = cap;
    s->colors = malloc(N * sizeof(int));
    for (int v = 0; v < N; v++) s->colors[v] = -1;
    s->conflicts = calloc(cap, sizeof(int *));
    s->deltas = calloc(cap, sizeof(int *));
    s->color_size = calloc(cap, sizeof(int));
    s->penalty = 0;
    s->conflicting.a = malloc((N + 1) * sizeof(int));
    s->conflicting.n = 0;
}

static void sol_free(Solution *s) {
    for (int c = 0; c < s->cap; c++) { free(s->conflicts[c]); free(s->deltas[c]); }
    free(s->conflicts); free(s->deltas); free(s->color_size);
    free(s->colors); free(s->conflicting.a);
}

/* Solution::add_to_color; proposed_color == -1 creates a new color */
static int add_to_color(Solution *s, int vertex, int proposed_color) {
    int color = proposed_color;
    if (proposed_color == -1) {
        color = s->nb_colors++;
        s->color_size[color] = 0;
        s->conflicts[color] = calloc(N, sizeof(int));
    }
    s->colors[vertex] = color;
    ++s->color_size[color];
    int nbc = s->conflicts[color][vertex];
    if (nbc != 0) {
        s->penalty += nbc;
        insert_sorted(&s->conflicting, vertex);
    }
    for (int j = 0; j < degree[vertex]; j++) {
        int u = nbr[vertex][j];
        ++s->conflicts[color][u];
        if (s->colors[u] == color && s->conflicts[color][u] == 1)
            insert_sorted(&s->conflicting, u);
    }
    return color;
}

/* greedy_random(): legal coloring, vertices in index order */
static void greedy_random(Solution *s) {
    int *possible = malloc((N + 1) * sizeof(int));
    for (int v = 0; v < N; v++) {
        int np = 0;
        for (int c = 0; c < s->nb_colors; c++)
            if (s->conflicts[c][v] == 0) possible[np++] = c;
        possible[np++] = -1;
        add_to_color(s, v, possible[rand_index(np)]);
    }
    free(possible);
}

static int *g_sizes;
static int cmp_groups(const void *a, const void *b) {     /* size desc, stable */
    int x = *(const int *)a, y = *(const int *)b;
    if (g_sizes[x] != g_sizes[y]) return g_sizes[y] - g_sizes[x];
    return x - y;
}

/* reduce_nb_colors_illegal(k) followed by Solution(color_groups) */
static void reduce_nb_colors_illegal(const Solution *src, Solution *dst, int k) {
    int nc = src->nb_colors;
    int **groups = malloc(nc * sizeof(int *));
    int *sizes = calloc(nc, sizeof(int));
    int *order = malloc(nc * sizeof(int));
    for (int c = 0; c < nc; c++) {
        groups[c] = malloc(N * sizeof(int));
        for (int v = 0; v < N; v++)
            if (src->colors[v] == c) groups[c][sizes[c]++] = v;
        order[c] = c;
    }
    g_sizes = sizes;
    qsort(order, nc, sizeof(int), cmp_groups);

    sol_init(dst, k);
    for (int g = 0; g < k && g < nc; g++) {
        int color = -1, gi = order[g];
        for (int i = 0; i < sizes[gi]; i++)
            color = add_to_color(dst, groups[gi][i], color);
    }
    int *possible = malloc(k * sizeof(int));
    for (int v = 0; v < N; v++) {
        if (dst->colors[v] != -1) continue;
        int np = 0, min_c = INT_MAX;
        for (int c = 0; c < dst->nb_colors; c++) {
            int x = dst->conflicts[c][v];
            if (x > min_c) continue;
            if (x < min_c) { min_c = x; np = 0; }
            possible[np++] = c;
        }
        add_to_color(dst, v, possible[rand_index(np)]);
    }
    free(possible);
    for (int c = 0; c < nc; c++) free(groups[c]);
    free(groups); free(sizes); free(order);
}

/* uniform random k-coloring (default init; not in gcp_ahead) */
static void uniform_init(Solution *s, int k) {
    sol_init(s, k);
    for (int c = 0; c < k; c++) {
        s->conflicts[c] = calloc(N, sizeof(int));
        s->color_size[c] = 0;
    }
    s->nb_colors = k;
    for (int v = 0; v < N; v++) add_to_color(s, v, rand() % k);
}

static void init_deltas(Solution *s) {
    for (int c = 0; c < s->nb_colors; c++) {
        if (!s->deltas[c]) s->deltas[c] = malloc(N * sizeof(int));
    }
    for (int v = 0; v < N; v++) {
        int current = s->colors[v] == -1 ? 0 : s->conflicts[s->colors[v]][v];
        for (int c = 0; c < s->nb_colors; c++)
            s->deltas[c][v] = s->conflicts[c][v] - current;
    }
}

/* Solution::move_to_color (tabu col version) */
static int move_to_color(Solution *s, int vertex, int new_color) {
    const int k = s->nb_colors;
    int old_color = s->colors[vertex];
    s->colors[vertex] = new_color;

    int nb_old = s->conflicts[old_color][vertex];
    int nb_new = s->conflicts[new_color][vertex];
    s->penalty -= nb_old - nb_new;

    if (nb_old != 0 && nb_new == 0)
        erase_sorted(&s->conflicting, vertex);
    else if (nb_old == 0 && nb_new != 0)
        insert_sorted(&s->conflicting, vertex);

    for (int j = 0; j < degree[vertex]; j++) {
        int u = nbr[vertex][j];
        /* old color */
        --s->deltas[old_color][u];
        --s->conflicts[old_color][u];
        if (old_color == s->colors[u]) {
            if (s->conflicts[old_color][u] == 0)
                erase_sorted(&s->conflicting, u);
            for (int c = 0; c < k; c++) { ++s->deltas[c][u]; ++s->deltas[c][vertex]; }
        }
        /* new color */
        ++s->deltas[new_color][u];
        ++s->conflicts[new_color][u];
        if (new_color == s->colors[u]) {
            if (s->conflicts[new_color][u] == 1)
                insert_sorted(&s->conflicting, u);
            for (int c = 0; c < k; c++) { --s->deltas[c][u]; --s->deltas[c][vertex]; }
        }
    }
    --s->color_size[old_color];
    ++s->color_size[new_color];
    return old_color;
}

/* best_solution = solution (full state copy, rows already allocated) */
static void sol_copy(Solution *dst, const Solution *src) {
    dst->nb_colors = src->nb_colors;
    dst->penalty = src->penalty;
    memcpy(dst->colors, src->colors, N * sizeof(int));
    memcpy(dst->color_size, src->color_size, src->nb_colors * sizeof(int));
    for (int c = 0; c < src->nb_colors; c++) {
        memcpy(dst->conflicts[c], src->conflicts[c], N * sizeof(int));
        memcpy(dst->deltas[c], src->deltas[c], N * sizeof(int));
    }
    memcpy(dst->conflicting.a, src->conflicting.a, src->conflicting.n * sizeof(int));
    dst->conflicting.n = src->conflicting.n;
}

typedef struct { int vertex; int color; } coloration;

/* returns best penalty reached; *sec wall time; *turns iterations used */
static int solve(int k, long max_iterations, double alpha, int rmin, int rmax,
                 double time_limit, int uniform, double *sec, long *turns) {
    double t0 = now_sec();
    Solution solution, best;

    if (uniform) {
        uniform_init(&solution, k);
    } else {
        Solution greedy;
        sol_init(&greedy, N + 1);
        greedy_random(&greedy);
        if (greedy.nb_colors > k) {
            reduce_nb_colors_illegal(&greedy, &solution, k);
            sol_free(&greedy);
        } else {
            /* greedy already legal with <= k colors */
            sol_free(&greedy);
            *sec = now_sec() - t0;
            *turns = 0;
            return 0;
        }
    }
    const int nbk = solution.nb_colors;

    init_deltas(&solution);

    /* best_solution: same shape */
    sol_init(&best, nbk);
    for (int c = 0; c < nbk; c++) {
        best.conflicts[c] = malloc(N * sizeof(int));
        best.deltas[c] = malloc(N * sizeof(int));
    }
    sol_copy(&best, &solution);

    int64_t **tabu_matrix = malloc(N * sizeof(int64_t *));
    for (int v = 0; v < N; v++) tabu_matrix[v] = calloc(nbk, sizeof(int64_t));

    coloration *best_col = malloc((size_t)N * nbk * sizeof(coloration));

    int best_found = solution.penalty;
    long turn = 0;

    while ((now_sec() - t0) <= time_limit && turn < max_iterations && best.penalty != 0) {
        ++turn;
        int best_current = INT_MAX;
        int nb = 0;

        for (int v = 0; v < N; v++) {
            int cv = solution.colors[v];
            if (solution.conflicts[cv][v] == 0) continue;
            for (int c = 0; c < nbk; c++) {
                if (c == cv) continue;
                int d = solution.deltas[c][v];
                if (d > best_current) continue;
                int is_tabu = tabu_matrix[v][c] >= turn;
                int is_improving = solution.penalty + d < best_found;
                if (is_tabu && !is_improving) continue;
                if (d < best_current) { best_current = d; nb = 0; }
                best_col[nb].vertex = v;
                best_col[nb].color = c;
                nb++;
            }
        }
        if (nb == 0) continue;

        coloration m = best_col[rand_index(nb)];
        int old_color = move_to_color(&solution, m.vertex, m.color);

        tabu_matrix[m.vertex][old_color] =
            turn + (rmin + rand_index(rmax - rmin + 1)) +
            (long)((double)solution.conflicting.n * alpha);
#if LOG_MOVES
        fprintf(log_file, "x%d->%dx\n", m.vertex, m.color);
#endif
        if (solution.penalty < best_found) {
            best_found = solution.penalty;
            sol_copy(&best, &solution);
        }
    }

    *sec = now_sec() - t0;
    *turns = turn;

    /* verify best (outside timing) */
    if (best.penalty == 0) {
        for (int v = 0; v < N; v++)
            for (int j = 0; j < degree[v]; j++)
                if (best.colors[v] == best.colors[nbr[v][j]]) { printf("Error: invalid coloring\n"); v = N; break; }
    }

    
    for (int v = 0; v < N; v++) free(tabu_matrix[v]);
    free(tabu_matrix); free(best_col);
    sol_free(&solution); sol_free(&best);
    return best.penalty;
}

static int read_graph(const char *path) {
    FILE *g = fopen(path, "r");
    if (!g) { perror(path); return -1; }
    int a, b;
    degree = calloc(N, sizeof(int));
    while (fscanf(g, "%d %d", &a, &b) == 2) {
        if (a < 0 || b < 0 || a >= N || b >= N) {
            fprintf(stderr, "Edge (%d,%d) out of range for vertex_N=%d\n", a, b, N);
            fclose(g); return -1;
        }
        degree[a]++; degree[b]++;
    }
    nbr = malloc(N * sizeof(int *));
    int *fill = calloc(N, sizeof(int));
    for (int v = 0; v < N; v++) nbr[v] = malloc((degree[v] ? degree[v] : 1) * sizeof(int));
    rewind(g);
    while (fscanf(g, "%d %d", &a, &b) == 2) {
        nbr[a][fill[a]++] = b;
        nbr[b][fill[b]++] = a;
    }
    free(fill);
    fclose(g);
    return 0;
}

static double calculate_population_std(const double *data, int n) {
    double sum = 0.0, var = 0.0;
    for (int i = 0; i < n; i++) sum += data[i];
    double mean = sum / n;
    for (int i = 0; i < n; i++) var += (data[i] - mean) * (data[i] - mean);
    return sqrt(var / n);
}

static void now_str(char *buf, size_t len) {
    time_t raw = time(NULL);
    strftime(buf, len, "%Y-%m-%d %H:%M:%S", localtime(&raw));
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);

    if (argc < 9) {
        printf("Abnormal parameter count.\n"
               "usage: %s vertex_N color_num rep tabu_tenure iter graph single.csv multi.csv "
               "[alpha=0.6] [random_min=0] [random_max=10] [time_limit_s=3600] [init=uniform|greedy]\n",
               argv[0]);
        return -1;
    }
    N = atoi(argv[1]);
    int k = atoi(argv[2]);
    int rep = atoi(argv[3]);           /* unused, logged */
    int tabu_tenure = atoi(argv[4]);   /* unused, logged */
    int iter = atoi(argv[5]);
    const char *graph_path = argv[6];
    double alpha = argc > 9 ? atof(argv[9]) : 0.6;
    int rmin = argc > 10 ? atoi(argv[10]) : 0;
    int rmax = argc > 11 ? atoi(argv[11]) : 10;
    double time_limit = argc > 12 ? atof(argv[12]) : 3600.0;
    int uniform = 1;   /* default: uniformly random k-coloring */
    if (argc > 13) {
        if (strcmp(argv[13], "greedy") == 0) uniform = 0;
        else if (strcmp(argv[13], "uniform") != 0) {
            fprintf(stderr, "init must be 'uniform' or 'greedy'\n");
            return 1;
        }
    }

    if (rmax < rmin) { fprintf(stderr, "random_max < random_min\n"); return 1; }

#if LOG_MOVES
    log_file = fopen("C_gcp_ahead_log.txt", "w");
#endif
    if (read_graph(graph_path) != 0) return 1;

    srand(1792829547);   /* same seed as tabucol_hertz */

    FILE *single = fopen(argv[7], "a");
    FILE *multi = fopen(argv[8], "a");

    char t_first[64], t_run[64];
    now_str(t_first, sizeof t_first);

    printf("gcp_ahead tabu_col: alpha=%.3f random=[%d,%d] time_limit=%.0fs init=%s\n",
           alpha, rmin, rmax, time_limit, uniform ? "uniform" : "greedy_random");

    double sec, sec_sum = 0, sec_min = 0, sec_max = 0, sec_array[5];
    double fs_sum = 0;

    for (int run = 0; run < 5; run++) {
        long used;
        int fs = solve(k, iter, alpha, rmin, rmax, time_limit, uniform, &sec, &used);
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
    for (int v = 0; v < N; v++) free(nbr[v]);
    free(nbr); free(degree);
    return 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h> 
#include <time.h>
#include <math.h>
#include <string.h>

/* 1 = write every applied move to C_conflict_log.txt (for conflict_file_check).
 * 0 (default) = no file I/O inside the timed search loop, for fair timing.
 * Enable with: gcc -DLOG_MOVES=1 ... */
#ifndef LOG_MOVES
#define LOG_MOVES 0
#endif

#define MAX_FS(x) ((x) * (x-1) / 2)

/* Number of independent runs per execution.  Run r uses seed BASE_SEED + r,
 * so every run is reproducible on its own and does not depend on how many
 * random numbers the previous runs consumed (i.e. on max_iter). */
#define NUM_RUNS  35
#define BASE_SEED 1792829547u

typedef struct tabu_node
{
    int vertex;
    int color;
    struct tabu_node* next;
}tabu_node;



static inline uint64_t rdtsc(void) {
    uint32_t lo, hi;
    __asm__ __volatile__ (
        "mfence\n\t"      /* serialise: wait for all prior memory ops */
        "rdtsc"
        : "=a"(lo), "=d"(hi)
        :
        : "memory"
    );
    return ((uint64_t)hi << 32) | lo;
}

/*------------------File variables-----------------*/
static FILE* conflict_file;

/*------------------Matrices-----------------------*/
static int **edge_matrix;
static int **conflict_matrix;
static int  *edge_count;

/*------------------Tabu list----------------------*/
static int *vertex_tabu_list;
static int *color_tabu_list;
static int tabu_tenure;

double calculate_population_std(double data[], int n) {
    double sum = 0.0;
    double mean;
    double variance_sum = 0.0;

    // Step 1: Calculate the Mean
    for (int i = 0; i < n; i++) {
        sum += data[i];
    }
    mean = sum / n;

    // Step 2: Sum the squared differences from the mean
    for (int i = 0; i < n; i++) {
        variance_sum += (data[i] - mean) * (data[i] - mean);
    }

    // Step 3: Divide by N and take the square root
    return sqrt(variance_sum / n);
}

static int cmp_double(const void *a, const void *b){
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

/* median of data[0..n-1] (data is not modified) */
double calculate_median(const double data[], int n) {
    double *tmp = (double *)malloc((size_t)n * sizeof(double));
    memcpy(tmp, data, (size_t)n * sizeof(double));
    qsort(tmp, n, sizeof(double), cmp_double);
    double med = (n % 2) ? tmp[n / 2] : 0.5 * (tmp[n / 2 - 1] + tmp[n / 2]);
    free(tmp);
    return med;
}

int scan_tabu_list(int vertex, int color){

    for (int t = 0; t < tabu_tenure; t++){

        if (vertex_tabu_list[t] == vertex && color_tabu_list[t] == color)
            return 1;
        
    }

    return 0;
}

void print_tabu_list(tabu_node *head){
    tabu_node *cur = head;

    do{
        printf("x%d->%dx\n", cur->vertex, cur->color);
        cur = cur->next;
    }while(cur != head);

    return;
}

void print_conflict_matrix(int vertex_N){
    fseek(conflict_file, 0, SEEK_SET);
    for (int i = 0; i < vertex_N; i++){
        for (int j = 0; j < vertex_N; j++)
            fprintf(conflict_file, "%d-", conflict_matrix[i][j]);
        fprintf(conflict_file, "\n");
    }
    fprintf(conflict_file, "\n");

    return ;
}

int is_vertex_conflict(int target_vertex, int *color_array){
    for (int v = 0; v < edge_count[target_vertex]; v++){
        if (color_array[target_vertex] == color_array[edge_matrix[target_vertex][v]])
            return 1;
    }

    return 0;
}

int solve(int vertex_N, int n_edges ,int color_num ,int *iter_res, int rep,int *color_array, int **edge_matrix, int tabu_head, double *sec){
    

    int fs = 0;
    char chr;
    int v,i,j;
    
    int iter = *iter_res;

    
    int rand_vertex, vertex_min;
    int rand_color, color_min;
    int fs_temp;
    int fs_min;
    int rep_temp;
    int best_fs;

    int valid;  /// Tabu list controller
    int asp_valid;
    int debug = 0;

    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    uint64_t cyc_start = rdtsc();
    // rastgele renk atama
    //printf("colors: ");
    for (i = 0; i < vertex_N; i++){
        color_array[i] = rand() % color_num;
        //printf(" %d ", color_array[i]);
    }

    
    //printf("\n");

    // fs sayısını hesaplama ve conflict arrayi ayarlama
    for (v = 0; v < vertex_N; v++){

        for (j = 0; j < edge_count[v]; j++){
            
            conflict_matrix[v][color_array[edge_matrix[v][j]]]++;
        }

        fs += conflict_matrix[v][color_array[v]];
    }
    fs /= 2;
    best_fs = fs;

    if (fs == 0){
        uint64_t cyc_end = rdtsc();
        clock_gettime(CLOCK_MONOTONIC, &t_end);

        *sec = (double)(t_end.tv_sec  - t_start.tv_sec)
            + (double)(t_end.tv_nsec - t_start.tv_nsec) * 1e-9;

        *iter_res = 0;      /* no iteration was needed */
        return 0;
    }
        
    /* Aspiration table A(z), z = 0..n_edges. On the heap: as a stack VLA it is
     * ~1.8 MB for DSJC1000.9, close to the 2 MB default stack of MinGW
     * (1 MB with MSVC), and graphs with > ~520k edges would overflow it. */
    int *aspiration = (int *)malloc((size_t)(n_edges + 1) * sizeof(int));
    if (aspiration == NULL){
        perror("aspiration malloc");
        exit(1);
    }

    for (i = 0; i < n_edges+1; i++){
        aspiration[i] = i-1;
    }

    int n_conflict = 0;
    int conflict_buffer[vertex_N];
    int non_tabu_search;
    int is_tabu;
    //printf("\nfs: %d\n", fs);
    if (!debug){

        while (fs > 0 && iter > 0){

            rep_temp = rep;
            fs_min = vertex_N*vertex_N+1;

            n_conflict = 0;
            for (i = 0; i < vertex_N; i++){
                if (conflict_matrix[i][color_array[i]])
                    conflict_buffer[n_conflict++] = i;
            }

            if (n_conflict == 0) break;

            
            while (rep_temp > 0){
                
                non_tabu_search = n_conflict * color_num;
                valid = 0;
                asp_valid = 0;

                do{
                    
                    rand_vertex = conflict_buffer[rand() % n_conflict];
                    
                    
                    do{
                        rand_color = rand() % color_num;
                        
                    }while (rand_color == color_array[rand_vertex]);
                    
                    /* if (iter < 15){
                        printf("While sonrasi tabu list.\n");
                        printf("Move: %d->%d\n", rand_vertex, rand_color);
                        print_tabu_list(tabu_cur);
                        printf("Is it valid: %d", scan_tabu_list(rand_vertex, rand_color, tabu_cur));
                        scanf("%c", &chr);
                    } */
                    
                    fs_temp = fs + conflict_matrix[rand_vertex][rand_color] - conflict_matrix[rand_vertex][color_array[rand_vertex]];
                    
                    
                    //printf("The vertex candidate: %d\nThe color candidate: %d\nTemp fs: %d\n", rand_vertex, rand_color, fs_temp);

                    //scanf("%c", &chr);
                    
                    
                    if (fs_temp <= aspiration[fs]){
                        aspiration[fs] = fs_temp-1;
                        break;
                    }

                    /* scan once and reuse the result in the loop condition */
                    is_tabu = scan_tabu_list(rand_vertex, rand_color);
                    if (is_tabu)
                        non_tabu_search--;

                    if (non_tabu_search == 0){
                        rand_vertex = vertex_tabu_list[tabu_head%tabu_tenure];
                        rand_color = color_tabu_list[tabu_head%tabu_tenure];
                        fs_temp = fs + conflict_matrix[rand_vertex][rand_color] - conflict_matrix[rand_vertex][color_array[rand_vertex]];
                        rep_temp = 1;
                        break;
                    }
                
                } while (is_tabu);
                /* printf("The random vertex: %d\nfirst color: %d\nrandom color: %d\n", rand_vertex, color_array[rand_vertex], rand_color);
                printf("fmin: %d--fs_temp: %d----rep: %d\n", fs_min, fs_temp, rep_temp); */
                
                
                
                if (fs_temp < fs_min){
                    fs_min = fs_temp;
                    vertex_min = rand_vertex;
                    color_min = rand_color;
                }
                    

                if (fs_temp < fs)
                    rep_temp = 1;
                
                rep_temp--;

            }
            fs = fs_min;
            
            if (fs < best_fs)
                best_fs = fs;
            //printf("The move is applied\n");
            
            /* if (iter < 15){
                printf("The current tabu: %d->%d\n", tabu_cur->vertex, tabu_cur->color);
                printf("The tabu list before move: \n");
                print_tabu_list(tabu_cur);
            } */
            
            vertex_tabu_list[tabu_head%tabu_tenure] = vertex_min;
            color_tabu_list[tabu_head%tabu_tenure] = color_array[vertex_min];
            color_array[vertex_min] = color_min;
            
            
#if LOG_MOVES
            fprintf(conflict_file, "x%d->%dx\n", vertex_min, color_min);
#endif
            /* printf("x%d->%dx\n", vertex_min, color_min);
            scanf("%c", &chr); */
            
            
            //print_tabu_list(tabu_cur);
            /* if (iter < 15){
                printf("The tabu list after move: \n\n");
                print_tabu_list(tabu_cur);
                scanf("%c", &chr);
            } */
            

            

            //printf("Pre first move:\n");
            //print_conflict_matrix(vertex_N);
            //printf("colors: ");
            
            //printf(" %d ", color_array[i]);
            for(v = 0; v < edge_count[vertex_min]; v++){
                conflict_matrix[edge_matrix[vertex_min][v]][color_min]++;
                conflict_matrix[edge_matrix[vertex_min][v]][color_tabu_list[tabu_head%tabu_tenure]]--; 
            }
            
            tabu_head++;
            if (tabu_head > 1000000 && tabu_head%tabu_tenure == 0)
                tabu_head = 0;
            //printf("\n");
            //printf("After first move: \n");
            //print_conflict_matrix(vertex_N);
            /* printf("The conflict: ");
            for (i = 0; i < vertex_N; i++){
                printf(" %d ", conflict_array[i]);
            }
            printf("\n"); */
            iter--;
            
            /* if(iter % 100000 == 0){
                printf("Iter: %d\nfs: %d\n", iter, fs);
                //print_tabu_list(tabu_cur);
                //print_conflict_matrix(vertex_N);
            } */
                
            //printf("Iter: %d--fs: %d\n", iter, fs);
        }
    }
    
    uint64_t cyc_end = rdtsc();
    clock_gettime(CLOCK_MONOTONIC, &t_end);

    *sec = (double)(t_end.tv_sec  - t_start.tv_sec)
         + (double)(t_end.tv_nsec - t_start.tv_nsec) * 1e-9;
    
    free(aspiration);

    *iter_res = *iter_res - iter;
    return best_fs;
}

int main(int argc, char** argv){

    setvbuf(stdout, NULL, _IONBF, 0);   /* stdout tamponsuz */

#if LOG_MOVES
    conflict_file = fopen("C_conflict_log.txt", "w");
#endif

    if (argc < 9){
        printf("Abnormal parameter count.\n");
        return -1;
    }

    int vertex_N = atoi(argv[1]);
    int color_num = atoi(argv[2]);
    int rep = atoi(argv[3]);
    tabu_tenure = atoi(argv[4]);
    int iter = atoi(argv[5]);
    char * testbench_file = argv[6];
    char * testbench_file_single = argv[7];
    char * testbench_file_multi = argv[8];
    int i, j;

    int tabu_head = 0;
    
    vertex_tabu_list = (int *)malloc(tabu_tenure*sizeof(int));
    color_tabu_list = (int *)malloc(tabu_tenure*sizeof(int));

    for (i = 0; i < tabu_tenure; i++){
        vertex_tabu_list[i] = -1;
        color_tabu_list[i] = -1;
    }

    
    /// edge-conflict matrix 
    edge_matrix = (int **)malloc(vertex_N*sizeof(int*));
    conflict_matrix = (int **)malloc(vertex_N*sizeof(int*));
    edge_count = (int*)malloc(vertex_N*sizeof(int));

    memset(edge_count, 0, (size_t)vertex_N*sizeof(int));

    
    for (i = 0; i < vertex_N; i++){
        edge_matrix[i] = (int *)malloc(vertex_N*sizeof(int));
        conflict_matrix[i] = (int *)malloc(color_num*sizeof(int));

        memset(edge_matrix[i], 0, (size_t)vertex_N*sizeof(int));
        memset(conflict_matrix[i], 0, (size_t)color_num*sizeof(int));

        
    }

    int color_array[vertex_N];

    /* seeding is done per run below: srand(BASE_SEED + run) */

    FILE* graph_file;

    graph_file = fopen(testbench_file, "r");

    int vertex1, vertex2;

    int n_edges = 0;
    while(!feof (graph_file)){
        fscanf(graph_file, "%d %d\n", &vertex1, &vertex2);
        //printf("The edge between %d <--> %d\n", vertex1, vertex2);
        edge_matrix[vertex1][edge_count[vertex1]++] = vertex2;
        edge_matrix[vertex2][edge_count[vertex2]++] = vertex1;
        n_edges++;
    }
    fclose(graph_file);

    
    FILE* single_bench_file;
    FILE* multi_bench_file;

    single_bench_file = fopen(testbench_file_single, "a");
    multi_bench_file = fopen(testbench_file_multi, "a");


    time_t raw_time = time(NULL);
    if (raw_time == -1) {
        perror("Failed to get current time");
        return 1;
    }

    // 2. Convert the time to local time structure
    struct tm *local_time = localtime(&raw_time);
    if (local_time == NULL) {
        perror("Failed to convert to local time");
        return 1;
    }

    // 3. Format the time into a readable string
    char time_buffer[64];
    char time_buffer_single[64];
    // Formats like: YYYY-MM-DD HH:MM:SS (e.g., 2026-09-12 13:05:22)
    strftime(time_buffer, sizeof(time_buffer), "%Y-%m-%d %H:%M:%S", local_time);


    // Solving the graph  ////////////
    double sec, sec_sum = 0.0, sec_min = 0.0, sec_max = 0.0;
    double sec_array[NUM_RUNS];
    int final_fs = 0;
    int fs_solved;
    int start_iter = iter;

    printf("Bankaiiii\n");

    for (i = 0; i < NUM_RUNS; i++){

        // Resetting tabu list and conflict matrix before every run
        for (j = 0; j < tabu_tenure; j++){
            vertex_tabu_list[j] = -1;
            color_tabu_list[j] = -1;
        }
        for (j = 0; j < vertex_N; j++){
            memset(conflict_matrix[j], 0, (size_t)color_num*sizeof(int));
        }

        srand(BASE_SEED + (unsigned)i);     /* independent seed per run */

        iter = start_iter;
        fs_solved = solve(vertex_N, n_edges ,color_num, &iter, rep,color_array, edge_matrix, tabu_head, &sec);
        final_fs += fs_solved;
        printf("[run %d] The solved fs: %d - time : %f - iterations: %d\n", i, fs_solved, sec, iter);
        sec_sum += sec;

        if (i == 0 || sec < sec_min)
            sec_min = sec;

        if (i == 0 || sec > sec_max)
            sec_max = sec;

        sec_array[i] = sec;

        if (i == 0){
            strcpy(time_buffer_single, time_buffer);
        } else {
            raw_time = time(NULL);
            if (raw_time == -1) {
                perror("Failed to get current time");
                return 1;
            }

            local_time = localtime(&raw_time);
            if (local_time == NULL) {
                perror("Failed to convert to local time");
                return 1;
            }

            strftime(time_buffer_single, sizeof(time_buffer_single), "%Y-%m-%d %H:%M:%S", local_time);
        }

        /* time,run,rep,fs,sec,max_iter,tenure,end_iter */
        fprintf(single_bench_file, "%s,%d,%d,%d,%f,%d,%d,%d\n",
                                                            time_buffer_single,
                                                            i,
                                                            rep,
                                                            fs_solved,
                                                            sec,
                                                            start_iter,
                                                            tabu_tenure,
                                                            iter
        );
    }

    double sec_med = calculate_median(sec_array, NUM_RUNS);

    printf("Sec sum : %f\nAvg: %f\nMedian: %f\n", sec_sum, sec_sum/NUM_RUNS, sec_med);
    /* time,rep,fs_avg,sec_avg,sec_min,sec_max,sec_std,max_iter,tenure,Solve_time_med */
    fprintf(multi_bench_file, "%s,%d,%f,%f,%f,%f,%f,%d,%d,%f\n",
                                                                    time_buffer,
                                                                    rep,
                                                                    (double)final_fs/NUM_RUNS,
                                                                    sec_sum/NUM_RUNS,
                                                                    sec_min,
                                                                    sec_max,
                                                                    calculate_population_std(sec_array, NUM_RUNS),
                                                                    start_iter,
                                                                    tabu_tenure,
                                                                    sec_med
    );


    fclose(single_bench_file);
    fclose(multi_bench_file);

    free(vertex_tabu_list);
    free(color_tabu_list);

    for (i = 0; i < vertex_N; i++){
        free(edge_matrix[i]);
        free(conflict_matrix[i]);
    }
    free(edge_matrix);
    free(conflict_matrix);


return 0;
    
}

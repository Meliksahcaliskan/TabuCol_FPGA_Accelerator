#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h> 
#include <time.h>
#include <math.h>

#define MAX_FS(x) ((x) * (x-1) / 2)


/*---------------Bit yardımcıları--------------------*/
static inline void set_bit (uint64_t* bit_set, int v) { bit_set[v >> 6] |= (1ULL << (v & 63)); }
static inline void clr_bit (uint64_t* bit_set, int v) { bit_set[v >> 6] &= ~(1ULL << (v & 63)); }
static inline int get_bit  (const uint64_t* bit_set, int v) { return (int)((bit_set[v >> 6] >> (v & 63)) & 1ULL) ;}




static void move_vertex (uint64_t** color_array, int v, int old_c, int new_c){
    clr_bit(color_array[old_c], v);
    set_bit(color_array[new_c], v);
}


/*-------------------timer-------------------*/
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



/*------------------Tabu list node-----------------*/
typedef struct tabu_node
{
    int vertex;
    int color;
    struct tabu_node* next;
}tabu_node;

/*------------------File variables-----------------*/
static FILE* conflict_file;


/*------------------matrices and color arrays-------------*/
static uint64_t **edge_matrix;
static uint64_t **conflict_matrix;
static uint64_t **color_array;
static int *vertex_color;
static int **tabu_matrix;
static int **vertex_color_conflicts;




/*------------------Renklendirme---------------------*/
static void init_random_colors (uint64_t** color_array, int vertex_N, int color_num, int word_num){
    for (int c = 0; c < color_num; c++)
        memset(color_array[c], 0, (size_t)word_num * sizeof(uint64_t));
    printf("memset worked\n");
    
    for (int v = 0; v < vertex_N; v++) {
        int random_color = rand() % color_num;
        vertex_color[v] = random_color;
        set_bit(color_array[random_color], v);
    }
}


/*------------------çözüm sürelerinin std hesaplaması---------------*/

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

int scan_tabu_list(int vertex, int color, tabu_node* tabu_head){
    tabu_node *cur = tabu_head;

    do{
        if (cur->vertex == vertex && cur->color == color)
            return 1;
        cur = cur->next;
    }while(cur != tabu_head);

    return 0;
}

int is_move_tabu(int vertex, int color, int iter){
    return tabu_matrix[vertex][color] <= iter;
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
    for (int i = 0; i < vertex_N; i++){
        for (int j = 0; j < vertex_N; j++)
            printf("%d-", conflict_matrix[i][j]);
        printf("\n");
    }
    printf("\n");

    return ;
}

int is_vertex_conflict(int target_vertex, int word_num){

    for (int w = 0; w < word_num; w++){
        if (conflict_matrix[target_vertex][w] > 0)
            return 1;    
    }

    return 0;
}

int solve(int vertex_N, int color_num, int word_num, int iter, int rep, tabu_node* tabu_cur, double *sec, int tabu_tenure){
    

    int fs = 0;
    char chr;
    int i,j, w, v;
    int aspiration[MAX_FS(vertex_N)];

    
    int rand_vertex, vertex_min;
    int rand_color, color_min;
    int fs_temp, fs_minus, fs_plus;
    int fs_min;
    int rep_temp;

    int valid;  /// Tabu list controller
    int asp_valid;
    int debug = 0;

    int edge_pos;


    struct timespec t_start, t_end;
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    uint64_t cyc_start = rdtsc();

    // rastgele renk atama
    init_random_colors(color_array, vertex_N, color_num, word_num);

    /* printf("Rastgele renkler atandi\n");
    for(int c = 0; c < color_num; c++){
        printf("The vertex bit array of color %d:\n", c);
        for (int v= 0; v < vertex_N; v++){
            printf("%d", get_bit(color_array[c], v));
        }
        printf("\n");
    } */


    fs = 0;
    int conflict_sum = 0;
    // fs sayısını hesaplama ve conflict arrayi ayarlama
    
    //printf("Conflict matrix olusturuluyor\n");
    for (i = 0; i < vertex_N; i++){

        for (int c = 0; c < color_num; c++){
            conflict_sum = 0;
            for (int w = 0; w < word_num; w++){
                //fs = fs + (edge_matrix[i][j]*(color_array[i] == color_array[j]));
                conflict_sum += __builtin_popcountll(edge_matrix[i][w] & color_array[c][w]);
                
                if (c == vertex_color[i])
                    conflict_matrix[i][w] = edge_matrix[i][w] & color_array[c][w];
            }
            vertex_color_conflicts[i][c] = conflict_sum;
        }
        fs += vertex_color_conflicts[i][vertex_color[i]];
        
    }

    fs /= 2;

    //printf("The initial fs: %d\n" ,fs);
    
    /*printf("Conflict matrix olusturuldu\n");
    for(int c = 0; c < vertex_N; c++){
        for (int v= 0; v < vertex_N; v++){
            printf(" %d ", get_bit(conflict_matrix[c], v));
        }
        printf("\n");
    } */
    
    if (fs == 0)
        return 0;
    

    for (i = 0; i < MAX_FS(vertex_N); i++){
        aspiration[i] = i-1;
    }

    
    int n_conflict = 0;
    int conf_buf[vertex_N];
    if (!debug){

        while (fs > 0 && iter > 0){

            rep_temp = rep;
            fs_min = vertex_N*vertex_N+1;

            n_conflict = 0;
            for (v = 0; v < vertex_N; v++)
                if (vertex_color_conflicts[v][vertex_color[v]] > 0)
                    conf_buf[n_conflict++] = v;

            while (rep_temp > 0){
                
                
                valid = 0;
                asp_valid = 0;
                
                

                do{
                    
                        
                    rand_vertex = conf_buf[rand() % n_conflict];
                    
                    
                    

                    do{
                        rand_color = rand() % color_num;
                        
                    }while (rand_color == vertex_color[rand_vertex]);
                

                    edge_pos = 0;
                    fs_minus = 0; 
                    fs_plus = 0;
                    
                    fs_temp = fs + vertex_color_conflicts[rand_vertex][rand_color] - vertex_color_conflicts[rand_vertex][vertex_color[rand_vertex]];

                    //printf("The vertex candidate: %d\nThe color candidate: %d\nTemp fs: %d\n", rand_vertex, rand_color, fs_temp);

                    //scanf("%c", &chr);
                    
                    /* printf("fs temp: %d\n", fs_temp);
                    scanf("%c", &chr); */
                    if (fs_temp <= aspiration[fs]){
                        aspiration[fs] = fs_temp-1;
                        break;
                    }
                    
                    
                    
                } while (scan_tabu_list(rand_vertex, rand_color, tabu_cur));
                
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
            
            int old_c = vertex_color[vertex_min];

            tabu_cur->vertex = vertex_min;
            tabu_cur->color  = old_c;
            tabu_cur = tabu_cur->next;

            move_vertex(color_array, vertex_min, old_c, color_min);
            vertex_color[vertex_min] = color_min;

            fprintf(conflict_file, "x%d->%dx\n", vertex_min, color_min);
            
            
            
            for (w = 0; w < word_num; w++) {
                uint64_t bits = edge_matrix[vertex_min][w];
                while (bits) {
                    int u = (w << 6) + __builtin_ctzll(bits);   /* lowest set bit */

                    /* count table: u now has one more neighbor colored color_min,
                       one fewer colored old_c */
                    vertex_color_conflicts[u][color_min]++;
                    vertex_color_conflicts[u][old_c]--;

                    /* conflict bit rows: bit vertex_min in u's row means
                       "neighbor vertex_min has the same color as u" */
                    if (vertex_color[u] == old_c)
                        clr_bit(conflict_matrix[u], vertex_min);
                    else if (vertex_color[u] == color_min)
                        set_bit(conflict_matrix[u], vertex_min);

                    bits &= bits - 1;                           /* clear lowest set bit */
                }
            }

            /* ── Recompute the moved vertex's own conflict row: O(W) ─────── */
            for (w = 0; w < word_num; w++)
                conflict_matrix[vertex_min][w] =
                    edge_matrix[vertex_min][w] & color_array[color_min][w];

            
            iter--;
            //printf("The current fs: %d\n", fs);       
            
            
            /* fseek(conflict_file, 0, SEEK_SET);
            for(int c = 0; c < vertex_N; c++){
                for (int v= 0; v < vertex_N; v++){
                    fprintf(conflict_file, "%d-", get_bit(conflict_matrix[c], v));
                }
                fprintf(conflict_file, "\n");
            }
            fprintf(conflict_file, "\n"); */
            
        }
    }
    
    uint64_t cyc_end = rdtsc();
    clock_gettime(CLOCK_MONOTONIC, &t_end);

    *sec = (double)(t_end.tv_sec  - t_start.tv_sec)
         + (double)(t_end.tv_nsec - t_start.tv_nsec) * 1e-9;
    
    return fs;
}

int main(int argc, char** argv){

    setvbuf(stdout, NULL, _IONBF, 0);   /* stdout tamponsuz */

    conflict_file = fopen("C_bit_conflict_log.txt", "w");

    if (argc < 9){
        printf("Abnormal parameter count.\n");
        return -1;
    }

    int vertex_N = atoi(argv[1]);
    int color_num = atoi(argv[2]);
    int word_num = ((vertex_N + 63) / 64);
    int rep = atoi(argv[3]);
    int tabu_tenure = atoi(argv[4]);
    int iter = atoi(argv[5]);
    char * testbench_file = argv[6];
    char * testbench_file_single = argv[7];
    char * testbench_file_multi = argv[8];
    int i, j;

    

    /// tabu list 
    tabu_node* tabu_cur;
    tabu_node* head;
    tabu_cur = (tabu_node*)malloc(sizeof(tabu_node));
    head = tabu_cur;
    tabu_cur->color = -1;
    tabu_cur->vertex = -1;
    tabu_cur->next = NULL;
    for (i= 0; i < tabu_tenure-1; i++){
        tabu_cur->next = (tabu_node*)malloc(sizeof(tabu_node));
        tabu_cur = tabu_cur->next;
        tabu_cur->color = -1;
        tabu_cur->vertex = -1;
    }
    tabu_cur->next = head;
    tabu_cur = head;
    ////

    ////  tabu matrix /////
    tabu_matrix = (int **)malloc(vertex_N*sizeof(int *));

    for (i = 0; i < vertex_N; i++){
        tabu_matrix[i] = (int *)malloc(color_num*sizeof(int));
        for (j = 0; j < color_num; j++){
            tabu_matrix[i][j] = iter;
        }
        //memset(tabu_matrix[i], iter, (size_t)color_num*(sizeof(int)));
    }

    /*------------------Dynamically initating edge and conflict matrix and color array--------------------*/
    edge_matrix = (uint64_t **)malloc(vertex_N*sizeof(uint64_t*));
    conflict_matrix = (uint64_t **)malloc(vertex_N*sizeof(uint64_t*));
    color_array = (uint64_t**)malloc(color_num*sizeof(uint64_t*));
    vertex_color = (int *)malloc(vertex_N*sizeof(int));
    vertex_color_conflicts = (int **)malloc(vertex_N*sizeof(int *));

    for (i = 0; i < vertex_N; i++){
        edge_matrix[i] = (uint64_t *)malloc(word_num*sizeof(uint64_t));
        conflict_matrix[i] = (uint64_t *)malloc(word_num*sizeof(uint64_t));
        vertex_color_conflicts[i] = (int *)malloc(color_num*sizeof(int));

        memset(edge_matrix[i], 0, (size_t)word_num * sizeof(uint64_t));
        memset(conflict_matrix[i], 0, (size_t)word_num * sizeof(uint64_t));
        memset(vertex_color_conflicts[i], 0, (size_t)color_num * sizeof(int));

    }

    memset(vertex_color, 0, (size_t)vertex_N*sizeof(int));

    for (i = 0; i < color_num; i++){
        color_array[i] = (uint64_t*)malloc(word_num*sizeof(uint64_t));
    }
    
    srand(1792829547);

    
    

    FILE* graph_file;

    graph_file = fopen(testbench_file, "r");

    int vertex1, vertex2;
    while(!feof (graph_file)){
        fscanf(graph_file, "%d %d\n", &vertex1, &vertex2);
        //printf("The edge between %d <--> %d\n", vertex1, vertex2);
        set_bit(edge_matrix[vertex1], vertex2);
        set_bit(edge_matrix[vertex2], vertex1);
    }
    
    /* for (i = 0; i < vertex_N; i++){
        for (j = 0; j < vertex_N; j++){
            printf(" %d ", get_bit(edge_matrix[i], j));
        }
        printf("\n");
    } */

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
    double sec, sec_sum, sec_min, sec_max;
    double sec_array[10];
    int final_fs = 0;
    int fs_solved;

    printf("Bankaiiii\n");
    
    fs_solved = solve(vertex_N, color_num, word_num, iter, rep, tabu_cur, &sec, tabu_tenure);
    
    
    sec_sum = sec;
    sec_min = sec;
    sec_max = sec;
    sec_array[0] = sec;
    final_fs = fs_solved;

    printf("The solved fs: %d - time : %f\n", fs_solved, sec);

    

    fprintf(single_bench_file, "%s,%d,%d,%d,%f,%d,%d\n", 
                                                        time_buffer, 
                                                        0,
                                                        rep, 
                                                        final_fs, 
                                                        sec, 
                                                        iter, 
                                                        tabu_tenure
    );

    for (i = 0; i < 4; i++){

        // Resetting tabu list before run
        for (j = 0; j < tabu_tenure; j++){
            head->vertex = -1;
            head->color = -1;
            head = head->next;
            
        }

        //fseek(conflict_file, 0, SEEK_SET);

        fs_solved = solve(vertex_N, color_num, word_num, iter, rep, tabu_cur, &sec, tabu_tenure);
        final_fs += fs_solved;
        printf("The solved fs: %d - time : %f\n", fs_solved, sec);
        sec_sum += sec;

        if (sec < sec_min)
            sec_min = sec;
        
        if (sec > sec_max)
            sec_max = sec;

        sec_array[i+1] = sec;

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

        strftime(time_buffer_single, sizeof(time_buffer), "%Y-%m-%d %H:%M:%S", local_time);

        fprintf(single_bench_file, "%s,%d,%d,%d,%f,%d,%d\n", 
                                                            time_buffer_single,
                                                            i+1, 
                                                            rep, 
                                                            fs_solved, 
                                                            sec, 
                                                            iter, 
                                                            tabu_tenure
        );
    }

    printf("Sec sum : %f\nAvg: %f\n", sec_sum, sec_sum/5.0); 
    fprintf(multi_bench_file, "%s,%d,%f,%f,%f,%f,%f,%d,%d\n", 
                                                                    time_buffer, 
                                                                    rep, 
                                                                    final_fs/5.0, 
                                                                    sec_sum/5.0,
                                                                    sec_min, 
                                                                    sec_max, 
                                                                    calculate_population_std(sec_array, 5),
                                                                    iter, 
                                                                    tabu_tenure
    );


    fclose(single_bench_file);
    fclose(multi_bench_file);

    for (i = 0; i < tabu_tenure; i++){
        head = tabu_cur;
        tabu_cur = tabu_cur->next;
        free(head);
        
    }

    /*-------------Freeing dynamic memory------------------*/

    for (i = 0; i < color_num; ++i){
        free(color_array[i]);
    }
    for (i = 0; i < vertex_N; i++){
        free(edge_matrix[i]);
        free(conflict_matrix[i]);
        free(tabu_matrix[i]);
        free(vertex_color_conflicts[i]);
    }
    free(vertex_color_conflicts);
    free(tabu_matrix);
    free(edge_matrix);
    free(conflict_matrix);
    free(color_array);
    free(vertex_color);



return 0;
    
}

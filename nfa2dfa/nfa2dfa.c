// nfa2dfa.c
// Convertir un AFND (con o sin epsilon) descrito en CSV al AFD equivalente (construcción por subconjuntos).
// Uso:
//   gcc -O2 -o nfa2dfa nfa2dfa.c
//   ./nfa2dfa nfa.csv --start q0 --final q2|q3 -o dfa.csv --dot dfa.dot
//
// Formato CSV (sin comillas):
//   Primera fila: state,<sym1>,<sym2>,...,<symK>[,epsilon]
//   Luego una fila por estado. Cada celda puede listar varios destinos con '|' o ';' o espacio.
//   Celda vacía o '-' => sin transición. Los nombres de estados no deben contener comas.
//   La columna de epsilon es opcional; puede llamarse: epsilon, eps, e, ε o λ.
//
// Salida:
//   - CSV del AFD (estados como conjuntos: {q0,q1})
//   - DOT opcional si se pasa --dot
//
// Límite: hasta 64 estados de AFND (usa bitset de 64 bits para didáctica).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_STATES 256
#define MAX_SYMBOLS 64
#define MAX_LINE 8192
#define MAX_NAME 128

// ---------- Utilidades ----------
static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    if (*s == 0) return s;
    char *e = s + strlen(s) - 1;
    while (e > s && isspace((unsigned char)*e)) *e-- = 0;
    return s;
}
static int str_eq_ci(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    }
    return *a == *b;
}
static int contains_delim(char c){ return c=='|'||c==';'||isspace((unsigned char)c); }

// ---------- Estructuras ----------
typedef struct {
    int n_states;
    int n_symbols;
    char symbols[MAX_SYMBOLS][MAX_NAME]; // excluye epsilon
    int has_eps;
    int eps_col; // índice de columna CSV si existe epsilon
    char state_names[MAX_STATES][MAX_NAME];
    // transiciones: desde x símbolo -> bitset de destinos
    unsigned long long trans[MAX_STATES][MAX_SYMBOLS];
    unsigned long long eps[MAX_STATES]; // aristas epsilon como bitset
    int start_index;
    unsigned long long finals_bitset;
} NFA;

typedef struct {
    int n_states;
    unsigned long long nfa_sets[MAX_STATES * 8];
    char names[MAX_STATES * 8][MAX_LINE];
    int is_final[MAX_STATES * 8];
    int n_symbols;
    char symbols[MAX_SYMBOLS][MAX_NAME];
    int start_index;
    int trans[ MAX_STATES * 8 ][ MAX_SYMBOLS ];
} DFA;

// ---------- Bitset helpers ----------
static int bitcount64(unsigned long long x){ return __builtin_popcountll(x); }
static int bit_index_of_first(unsigned long long x){ return x? __builtin_ctzll(x) : -1; }

// ---------- CSV ----------
static int parse_header(char *line, char headers[][MAX_NAME], int *n_cols){
    *n_cols = 0;
    char *p = line;
    while (p && *p){
        char *q = strchr(p, ',');
        if (q) *q = 0;
        strncpy(headers[*n_cols], trim(p), MAX_NAME-1);
        headers[*n_cols][MAX_NAME-1] = 0;
        (*n_cols)++;
        if (q) p = q+1; else break;
    }
    return 0;
}

static void add_target_bitset(unsigned long long *bitset, char *cell, char state_names[][MAX_NAME], int n_states){
    if (!cell) return;
    char *s = trim(cell);
    if (*s == 0 || strcmp(s,"-")==0) return;
    char buf[MAX_LINE]; strncpy(buf, s, sizeof(buf)-1); buf[sizeof(buf)-1]=0;
    char *tok = buf;
    while (*tok){
        while (*tok && contains_delim(*tok)) tok++;
        if (!*tok) break;
        char *end = tok;
        while (*end && !contains_delim(*end)) end++;
        char saved = *end; *end = 0;
        char name[MAX_NAME]; strncpy(name, tok, MAX_NAME-1); name[MAX_NAME-1]=0;
        for (int i=0;i<n_states;i++){
            if (strcmp(state_names[i], name)==0){
                *bitset |= (1ULL<<i);
                break;
            }
        }
        *end = saved;
        tok = end;
    }
}

static int load_nfa_csv(const char *path, NFA *A, const char *start_name, const char *final_list){
    memset(A, 0, sizeof(*A));
    FILE *f = fopen(path, "r");
    if (!f){ perror("open input"); return -1; }
    char line[MAX_LINE];
    if (!fgets(line, sizeof(line), f)){ fprintf(stderr, "Empty CSV\n"); fclose(f); return -1; }
    // limpia CR/LF
    {
        char *L = line; size_t ln = strlen(L);
        if (ln && L[ln-1]=='\n') L[--ln]=0;
        if (ln && L[ln-1]=='\r') L[--ln]=0;
    }

    int n_cols = 0;
    char headers[1+MAX_SYMBOLS][MAX_NAME]; // la primera debe ser 'state'
    parse_header(line, headers, &n_cols);
    if (n_cols < 2 || !str_eq_ci(headers[0],"state")){
        fprintf(stderr, "Header must start with 'state'\n");
        fclose(f); return -1;
    }
    // detectar epsilon y cargar símbolos
    A->has_eps = 0; A->eps_col = -1;
    A->n_symbols = 0;
    for (int c=1;c<n_cols;c++){
        const char *h = headers[c];
        if (str_eq_ci(h,"epsilon") || str_eq_ci(h,"eps") || str_eq_ci(h,"e") || strcmp(h,"ε")==0 || strcmp(h,"λ")==0){
            A->has_eps = 1; A->eps_col = c;
        } else {
            strncpy(A->symbols[A->n_symbols++], h, MAX_NAME-1);
        }
    }

    // Primera pasada: nombres de estados
    long pos_after_header = ftell(f);
    while (fgets(line, sizeof(line), f)){
        char *L = trim(line);
        if (*L == 0) continue;
        size_t ln = strlen(L);
        if (ln && L[ln-1]=='\n') L[--ln]=0;
        if (ln && L[ln-1]=='\r') L[--ln]=0;

        char *q = strchr(L, ',');
        if (!q){ fprintf(stderr, "[warn] Row without comma ignored: \"%s\"\n", L); continue; }
        *q = 0;
        char *sname = trim(L);
        if (*sname == 0) { fprintf(stderr, "[warn] Empty state name ignored.\n"); continue; }
        strncpy(A->state_names[A->n_states++], sname, MAX_NAME-1);
        if (A->n_states > 64){ fprintf(stderr, "Max 64 NFA states supported.\n"); fclose(f); return -1; }
    }

    // --- Segunda pasada: parseo robusto de transiciones (HOTFIX) ---
    fseek(f, pos_after_header, SEEK_SET);
    int row = 0;
    while (fgets(line, sizeof(line), f)) {
        char *L = trim(line);
        if (*L == 0) continue;
        size_t ln = strlen(L);
        if (ln && L[ln-1]=='\n') L[--ln]=0;
        if (ln && L[ln-1]=='\r') L[--ln]=0;

        char *q = strchr(L, ',');
        if (!q) {
            fprintf(stderr, "[warn] Row without columns ignored: \"%s\"\n", L);
            continue;
        }
        *q = 0;          // nombre del estado (ya registrado)
        char *p = q + 1; // primera celda de símbolo

        int col_index = 1; // contando desde 1 después de 'state'
        int sym_idx   = 0; // índice de símbolo (salta epsilon)

        while (1) {
            char *cell_end = strchr(p, ',');
            if (cell_end) *cell_end = 0;

            if (A->has_eps && col_index == A->eps_col) {
                add_target_bitset(&A->eps[row], p, A->state_names, A->n_states);
            } else {
                if (sym_idx < A->n_symbols) {
                    add_target_bitset(&A->trans[row][sym_idx], p, A->state_names, A->n_states);
                }
                sym_idx++;
            }

            if (!cell_end) break;
            p = cell_end + 1;
            col_index++;
        }

        // completa celdas faltantes con vacío (sin transición)
        while (sym_idx < A->n_symbols) {
            sym_idx++;
        }
        row++;
        if (row >= A->n_states) break; // por si hay líneas extra
    }
    fclose(f);

    // estado inicial
    A->start_index = -1;
    for (int i=0;i<A->n_states;i++){
        if (strcmp(A->state_names[i], start_name)==0){ A->start_index = i; break; }
    }
    if (A->start_index < 0){
        fprintf(stderr, "Start state '%s' not found in CSV.\n", start_name);
        return -1;
    }
    // estados finales
    unsigned long long finals = 0ULL;
    char finals_buf[MAX_LINE]; strncpy(finals_buf, final_list, sizeof(finals_buf)-1); finals_buf[sizeof(finals_buf)-1]=0;
    char *tok = finals_buf;
    while (*tok){
        while (*tok && contains_delim(*tok)) tok++;
        if (!*tok) break;
        char *end = tok;
        while (*end && !contains_delim(*end)) end++;
        char saved = *end; *end = 0;
        for (int i=0;i<A->n_states;i++){
            if (strcmp(A->state_names[i], tok)==0){ finals |= (1ULL<<i); break; }
        }
        *end = saved;
        tok = end;
    }
    A->finals_bitset = finals;
    return 0;
}

// ---------- Clausura-ε y move ----------
static unsigned long long eps_closure(const NFA *A, unsigned long long S){
    unsigned long long closure = S;
    unsigned long long stack = S;
    while (stack){
        int i = bit_index_of_first(stack);
        stack &= ~(1ULL<<i);
        unsigned long long nxt = A->eps[i] & ~closure;
        closure |= nxt;
        stack |= nxt;
    }
    return closure;
}
static unsigned long long move_on_symbol(const NFA *A, unsigned long long S, int sym){
    unsigned long long out = 0ULL;
    unsigned long long tmp = S;
    while (tmp){
        int i = bit_index_of_first(tmp);
        tmp &= ~(1ULL<<i);
        out |= A->trans[i][sym];
    }
    return out;
}

static void make_set_name(const NFA *A, unsigned long long set, char *out, size_t outsz){
    if (set == 0){ snprintf(out, outsz, "∅"); return; }
    char buf[MAX_LINE]; buf[0]=0;
    strcat(buf, "{");
    int first=1;
    for (int i=0;i<A->n_states;i++){
        if (set & (1ULL<<i)){
            if (!first) strcat(buf, ",");
            strcat(buf, A->state_names[i]);
            first=0;
        }
    }
    strcat(buf, "}");
    strncpy(out, buf, outsz-1); out[outsz-1]=0;
}

static int find_set_index(const DFA *D, unsigned long long set){
    for (int i=0;i<D->n_states;i++) if (D->nfa_sets[i]==set) return i;
    return -1;
}

static void subset_construction(const NFA *A, DFA *D){
    memset(D, 0, sizeof(*D));
    D->n_symbols = A->n_symbols;
    for (int i=0;i<D->n_symbols;i++) strncpy(D->symbols[i], A->symbols[i], MAX_NAME-1);
    // inicio = clausura-ε({q0})
    unsigned long long start = eps_closure(A, 1ULL << A->start_index);
    D->nfa_sets[0] = start;
    make_set_name(A, start, D->names[0], sizeof(D->names[0]));
    D->is_final[0] = (start & A->finals_bitset) != 0;
    D->start_index = 0;
    D->n_states = 1;

    // BFS sobre nuevos estados
    for (int i=0;i<D->n_states;i++){
        for (int s=0;s<D->n_symbols;s++){
            unsigned long long U = eps_closure(A, move_on_symbol(A, D->nfa_sets[i], s));
            int j = find_set_index(D, U);
            if (j < 0){
                j = D->n_states++;
                D->nfa_sets[j] = U;
                make_set_name(A, U, D->names[j], sizeof(D->names[j]));
                D->is_final[j] = (U & A->finals_bitset) != 0;
            }
            D->trans[i][s] = j;
        }
    }
}

// ---------- Writers ----------
static int write_dfa_csv(const char *path, const DFA *D){
    FILE *f = fopen(path, "w"); if (!f){ perror("open out csv"); return -1; }
    fprintf(f, "state");
    for (int s=0;s<D->n_symbols;s++) fprintf(f, ",%s", D->symbols[s]);
    fprintf(f, "\n");
    for (int i=0;i<D->n_states;i++){
        fprintf(f, "%s", D->names[i]);
        for (int s=0;s<D->n_symbols;s++){
            int j = D->trans[i][s];
            fprintf(f, ",%s", D->names[j]);
        }
        fprintf(f, "\n");
    }
    fclose(f);
    return 0;
}
static int write_dfa_dot(const char *path, const DFA *D){
    FILE *f = fopen(path, "w"); if (!f){ perror("open out dot"); return -1; }
    fprintf(f, "digraph DFA {\n  rankdir=LR;\n  node [shape=circle];\n");
    fprintf(f, "  _start [shape=point];\n");
    fprintf(f, "  _start -> \"%s\";\n", D->names[D->start_index]);
    for (int i=0;i<D->n_states;i++){
        if (D->is_final[i]){
            fprintf(f, "  \"%s\" [shape=doublecircle];\n", D->names[i]);
        } else {
            fprintf(f, "  \"%s\" [shape=circle];\n", D->names[i]);
        }
    }
    for (int i=0;i<D->n_states;i++){
        for (int s=0;s<D->n_symbols;s++){
            int j = D->trans[i][s];
            fprintf(f, "  \"%s\" -> \"%s\" [label=\"%s\"];\n", D->names[i], D->names[j], D->symbols[s]);
        }
    }
    fprintf(f, "}\n");
    fclose(f);
    return 0;
}

// ----- Helpers para llamar a Graphviz 'dot' -----
static int render_with_dot(const char *dot_path, const char *fmt, const char *out_path){
    char cmd[2048];
    // comillas por si hay espacios en la ruta
    snprintf(cmd, sizeof(cmd), "dot -T%s \"%s\" -o \"%s\"", fmt, dot_path, out_path);
    int rc = system(cmd);
    if (rc != 0){
        fprintf(stderr, "[warn] Falló Graphviz: %s (rc=%d). ¿Está instalado 'dot'?\n", cmd, rc);
        return -1;
    }
    return 0;
}

// ----- Ayuda / Uso -----
static void print_help(const char *prog){
    fprintf(stderr,
            "nfa2dfa — Convertir un AFND (CSV) en su AFD (CSV + DOT)\n"
            "\n"
            "USO:\n"
            "  %s <nfa.csv> --start <estado> --final <s1|s2|...>\n"
            "     [-o <dfa.csv>] [--dot <dfa.dot>] [--svg <dfa.svg>] [--png <dfa.png>]\n"
            "\n"
            "CSV de entrada (sin comillas):\n"
            "  Encabezado:  state,<sym1>,<sym2>,...,<symK>[,epsilon]\n"
            "  Una fila por estado. Celdas con múltiples destinos separados por '|', ';' o espacio.\n"
            "  Vacío o '-' => sin transición. La columna de épsilon es opcional y puede llamarse\n"
            "  epsilon/eps/e/ε/λ.\n"
            "\n"
            "EJEMPLO:\n"
            "  # AFND que acepta cadenas que terminan en 01\n"
            "  state,0,1\n"
            "  q0,q0|q1,q0\n"
            "  q1,-,q2\n"
            "  q2,-,-\n"
            "\n"
            "  %s nfa.csv --start q0 --final 'q2' -o dfa.csv --dot dfa.dot --svg dfa.svg\n"
            "\n"
            "NOTAS:\n"
            "  • Si pasás varios finales, citá/escapá el separador en el shell:\n"
            "      --final 'q|s'    (o  q\\|s  o  'q s')\n"
            "  • Para render a PNG/SVG se necesita Graphviz (comando 'dot').\n",
            prog, prog);
}


// ---------- Main ----------
int main(int argc, char **argv){
    // --help / -h
    if (argc >= 2 && (strcmp(argv[1], "--help")==0 || strcmp(argv[1], "-h")==0)){
        print_help(argv[0]);
        return 0;
    }
    if (argc < 2){
        fprintf(stderr, "Error: faltan argumentos. Probá con --help.\n");
        return 1;
    }

    const char *in = NULL, *start = NULL, *finals = NULL, *out = "dfa.csv", *dot = NULL;
    const char *png = NULL, *svg = NULL; // si ya tenés esto, dejalo como está
    in = argv[1];
    for (int i=2;i<argc;i++){
        if (strcmp(argv[i], "--start")==0 && i+1<argc){ start = argv[++i]; }
        else if (strcmp(argv[i], "--final")==0 && i+1<argc){ finals = argv[++i]; }
        else if ((strcmp(argv[i], "-o")==0 || strcmp(argv[i],"--out")==0) && i+1<argc){ out = argv[++i]; }
        else if (strcmp(argv[i], "--dot")==0 && i+1<argc){ dot = argv[++i]; }
        else if (strcmp(argv[i], "--png")==0 && i+1<argc){ png = argv[++i]; }   // opcional
        else if (strcmp(argv[i], "--svg")==0 && i+1<argc){ svg = argv[++i]; }   // opcional
        else if (strcmp(argv[i], "--help")==0 || strcmp(argv[i], "-h")==0){
            print_help(argv[0]); return 0;
        }
    }
    if (!in || !start || !finals){
        fprintf(stderr, "Error: faltan argumentos requeridos (--start/--final o <nfa.csv>). Probá con --help.\n");
        return 1;
    }
    NFA A;
    if (load_nfa_csv(in, &A, start, finals) != 0) return 2;
    static DFA D;
    subset_construction(&A, &D);
    if (write_dfa_csv(out, &D) != 0) return 3;
    if (dot){
        if (write_dfa_dot(dot, &D) != 0) return 4;
        if (png) render_with_dot(dot, "png", png);
        if (svg) render_with_dot(dot, "svg", svg);
    }

    fprintf(stderr, "DFA written to %s (%d states).", out, D.n_states);
    if (dot)  fprintf(stderr, " DOT: %s", dot);
    if (png)  fprintf(stderr, " PNG: %s", png);
    if (svg)  fprintf(stderr, " SVG: %s", svg);
    fprintf(stderr, "\n");

    return 0;
}

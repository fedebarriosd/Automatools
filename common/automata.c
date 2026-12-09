// SPDX-License-Identifier: AGPL-3.0-only
//
// automata.c - shared code for the Automatools programs (see automata.h).

#define _POSIX_C_SOURCE 200809L

#include "automata.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

// ============================================================================
// Small utilities
// ============================================================================

void *at_xrealloc(void *p, size_t n){
    void *q = realloc(p, n ? n : 1);
    if (!q){
        fprintf(stderr, "error: out of memory\n");
        exit(1);
    }
    return q;
}

char *at_xstrdup(const char *s){
    size_t n = strlen(s) + 1;
    char *p = at_xrealloc(NULL, n);
    memcpy(p, s, n);
    return p;
}

char *at_with_ext(const char *base, const char *ext){
    size_t nb = strlen(base), ne = strlen(ext);
    char *p = at_xrealloc(NULL, nb + ne + 1);
    memcpy(p, base, nb);
    memcpy(p + nb, ext, ne + 1);
    return p;
}

char *at_trim(char *s){
    while (isspace((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n-1])) s[--n] = '\0';
    return s;
}

bool at_ieq(const char *a, const char *b){
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return *a == *b;
}

// Splits `s` in place. The write pointer `w` never gets ahead of the read
// pointer `r`, so unquoting can be done without a second buffer.
int at_split_csv(char *s, char **out, int max){
    int n = 0;
    char *r = s;
    for (;;){
        char *fs = r;        // start of this field (also where output goes)
        char *w  = fs;
        while (*r == ' ' || *r == '\t') r++;   // drop leading blanks
        char *keep = fs;     // output before this point is quoted content
        bool in_q = false;
        while (*r){
            if (in_q){
                if (*r == '"'){
                    if (r[1] == '"'){ *w++ = '"'; r += 2; }
                    else { in_q = false; r++; keep = w; }
                } else {
                    *w++ = *r++;
                }
            } else {
                if (*r == ',') break;
                if (*r == '"'){ in_q = true; r++; }
                else *w++ = *r++;
            }
        }
        if (in_q) keep = w;  // unterminated quote: keep everything
        while (w > keep && (w[-1] == ' ' || w[-1] == '\t')) w--;
        bool more = (*r == ',');
        *w = '\0';
        if (n < max) out[n] = fs;
        n++;
        if (!more) break;
        r++;  // skip the comma
    }
    return n;
}

// ============================================================================
// Automaton
// ============================================================================

void at_init(Automaton *A){
    memset(A, 0, sizeof *A);
    A->start = -1;
    A->sink  = -1;
}

void at_free(Automaton *A){
    for (int i = 0; i < A->n_states; i++) free(A->states[i].name);
    for (int i = 0; i < A->n_symbols; i++) free(A->symbols[i]);
    free(A->states);
    free(A->symbols);
    free(A->edges);
    at_init(A);
}

int at_find_state(const Automaton *A, const char *name){
    for (int i = 0; i < A->n_states; i++)
        if (strcmp(A->states[i].name, name) == 0) return i;
    return -1;
}

int at_add_state(Automaton *A, const char *name, bool is_start, bool is_final){
    if (A->n_states == A->cap_states){
        A->cap_states = A->cap_states ? A->cap_states * 2 : 16;
        A->states = at_xrealloc(A->states, (size_t)A->cap_states * sizeof *A->states);
    }
    AtState *st = &A->states[A->n_states];
    st->name     = at_xstrdup(name);
    st->is_start = is_start;
    st->is_final = is_final;
    return A->n_states++;
}

int at_add_symbol(Automaton *A, const char *sym){
    for (int i = 0; i < A->n_symbols; i++)
        if (strcmp(A->symbols[i], sym) == 0) return i;
    if (A->n_symbols == A->cap_symbols){
        A->cap_symbols = A->cap_symbols ? A->cap_symbols * 2 : 8;
        A->symbols = at_xrealloc(A->symbols, (size_t)A->cap_symbols * sizeof *A->symbols);
    }
    A->symbols[A->n_symbols] = at_xstrdup(sym);
    return A->n_symbols++;
}

void at_add_edge(Automaton *A, int from, int sym, int to, int line){
    if (A->n_edges == A->cap_edges){
        A->cap_edges = A->cap_edges ? A->cap_edges * 2 : 32;
        A->edges = at_xrealloc(A->edges, (size_t)A->cap_edges * sizeof *A->edges);
    }
    AtEdge *e = &A->edges[A->n_edges++];
    e->from = from;
    e->sym  = sym;
    e->to   = to;
    e->line = line;
}

// ============================================================================
// Parser
// ============================================================================

typedef struct {
    char *text;
    int   no;   // 1-based line number in the file
} Line;

static void diag(const char *path, int line, const char *kind, const char *fmt, ...){
    fprintf(stderr, "%s:", path);
    if (line > 0) fprintf(stderr, "%d:", line);
    fprintf(stderr, " %s: ", kind);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

static int load_lines(const char *path, Line **out, int *count){
    FILE *f = fopen(path, "r");
    if (!f){
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return -1;
    }
    Line *v = NULL;
    int n = 0, cap = 0, no = 0;
    char *buf = NULL;
    size_t bcap = 0;
    ssize_t len;
    while ((len = getline(&buf, &bcap, f)) != -1){
        no++;
        char *s = buf;
        // UTF-8 byte order mark at the very start of the file
        if (no == 1 && len >= 3 && (unsigned char)s[0] == 0xEF
                    && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
            s += 3;
        size_t l = strlen(s);
        while (l > 0 && (s[l-1] == '\n' || s[l-1] == '\r')) s[--l] = '\0';
        if (n == cap){
            cap = cap ? cap * 2 : 64;
            v = at_xrealloc(v, (size_t)cap * sizeof *v);
        }
        v[n].text = at_xstrdup(s);
        v[n].no   = no;
        n++;
    }
    free(buf);
    if (ferror(f)){
        fprintf(stderr, "%s: read error: %s\n", path, strerror(errno));
        fclose(f);
        return -1;
    }
    fclose(f);
    *out = v;
    *count = n;
    return 0;
}

// Epsilon spellings accepted in the symbol column. A bare "e" is NOT one of
// them: it is a perfectly good alphabet symbol.
static bool is_eps_token(const char *s){
    return at_ieq(s, "eps") || at_ieq(s, "epsilon")
        || strcmp(s, "ε") == 0 || strcmp(s, "λ") == 0;
}

// Tokens that mean "no destination" in a DFA (implicit sink).
static bool is_sink_token(const char *s){
    return s[0] == '\0' || at_ieq(s, "sink") || at_ieq(s, "dead")
        || at_ieq(s, "null") || at_ieq(s, "phi")
        || strcmp(s, "∅") == 0 || strcmp(s, "-") == 0 || strcmp(s, "_") == 0;
}

static bool is_list_delim(char c){
    return c == '|' || c == ';' || isspace((unsigned char)c);
}

// Returns the flag value; sets *known to false for unrecognized text.
static bool parse_flag(const char *t, bool *known){
    *known = true;
    if (at_ieq(t, "true") || at_ieq(t, "1") || at_ieq(t, "yes") || at_ieq(t, "y"))
        return true;
    if (t[0] == '\0' || at_ieq(t, "false") || at_ieq(t, "0")
                     || at_ieq(t, "no")    || at_ieq(t, "n"))
        return false;
    *known = false;
    return false;
}

#define MAX_COLS 16

static bool all_empty(char **f, int n){
    for (int i = 0; i < n && i < MAX_COLS; i++) if (f[i][0]) return false;
    return true;
}

// True if some column after the first `used` ones holds text.
static bool has_extra(char **f, int n, int used){
    for (int i = used; i < n && i < MAX_COLS; i++) if (f[i][0]) return true;
    return false;
}

// Returns the number of errors found in this row (0 or 1).
static int parse_state_row(const char *path, const Line *ln, char *row,
                           Automaton *A, bool *header_pending){
    char *f[MAX_COLS] = {0};
    int nf = at_split_csv(row, f, MAX_COLS);
    if (all_empty(f, nf)) return 0;

    if (*header_pending){
        *header_pending = false;
        if (nf >= 2 && at_ieq(f[0], "state") && at_ieq(f[1], "isStart")) return 0;
    }
    if (!f[0][0]) return 0;  // empty name

    bool is_start = false, is_final = false, known;
    if (nf < 3)
        diag(path, ln->no, "warning", "row has fewer than 3 columns; missing ones count as 'no'");
    if (nf >= 2){
        is_start = parse_flag(f[1], &known);
        if (!known) diag(path, ln->no, "warning", "unrecognized isStart value '%s' (treated as no)", f[1]);
    }
    if (nf >= 3){
        is_final = parse_flag(f[2], &known);
        if (!known) diag(path, ln->no, "warning", "unrecognized isFinal value '%s' (treated as no)", f[2]);
    }
    if (has_extra(f, nf, 3)) diag(path, ln->no, "warning", "extra columns ignored");

    if (at_find_state(A, f[0]) >= 0){
        diag(path, ln->no, "error", "duplicate state '%s'", f[0]);
        return 1;
    }
    at_add_state(A, f[0], is_start, is_final);
    return 0;
}

static int ensure_sink(Automaton *A){
    if (A->sink >= 0) return A->sink;
    int i = at_find_state(A, "sink");
    if (i < 0) i = at_add_state(A, "sink", false, false);
    A->sink = i;
    return i;
}

// NFA destination list: "q", "q|s", "q;s", "q s", optionally wrapped in single
// quotes. "-" and "∅" mean "nothing". Returns the number of errors.
static int add_nfa_targets(const char *path, int line, Automaton *A,
                           int from, int sym, char *to){
    int errs = 0;
    size_t l = strlen(to);
    if (l >= 2 && to[0] == '\'' && to[l-1] == '\''){
        to[l-1] = '\0';
        to++;
    }
    char *p = to;
    while (*p){
        while (*p && is_list_delim(*p)) p++;
        if (!*p) break;
        char *e = p;
        while (*e && !is_list_delim(*e)) e++;
        char saved = *e;
        *e = '\0';
        if (strcmp(p, "-") != 0 && strcmp(p, "∅") != 0){
            int q = at_find_state(A, p);
            if (q < 0){
                diag(path, line, "error", "unknown state '%s'", p);
                errs++;
            } else {
                at_add_edge(A, from, sym, q, line);
            }
        }
        *e = saved;
        p = e;
    }
    return errs;
}

// Returns the number of errors found in this row.
static int parse_trans_row(const char *path, const Line *ln, char *row,
                           AtKind kind, Automaton *A, bool *header_pending){
    char *f[MAX_COLS] = {0};
    int nf = at_split_csv(row, f, MAX_COLS);
    if (all_empty(f, nf)) return 0;

    if (*header_pending){
        *header_pending = false;
        if (nf >= 2 && at_ieq(f[0], "from") && at_ieq(f[1], "symbol")) return 0;
    }
    if (!f[0][0]) return 0;  // empty 'from'

    if (nf < 2 || !f[1][0]){
        diag(path, ln->no, "error", "transition from '%s' has no symbol", f[0]);
        return 1;
    }
    if (has_extra(f, nf, 3)) diag(path, ln->no, "warning", "extra columns ignored");
    char *to = nf >= 3 ? f[2] : (char *)"";

    int errs = 0;
    int from = at_find_state(A, f[0]);
    if (from < 0){
        diag(path, ln->no, "error", "unknown state '%s'", f[0]);
        errs++;
    }

    int sym;
    if (is_eps_token(f[1])){
        if (kind == AT_DFA){
            diag(path, ln->no, "error", "epsilon transitions are not allowed in a DFA");
            return errs + 1;
        }
        sym = AT_EPS;
    } else {
        sym = at_add_symbol(A, f[1]);
    }
    if (from < 0) return errs;

    if (kind == AT_NFA)
        return errs + add_nfa_targets(path, ln->no, A, from, sym, to);

    // DFA: exactly one destination. A declared state always wins over a sink
    // token, so a state literally named "∅" or "sink" keeps working.
    if (strpbrk(to, "|;")){
        diag(path, ln->no, "error", "multiple destinations ('%s') are not allowed in a DFA", to);
        return errs + 1;
    }
    int q = to[0] ? at_find_state(A, to) : -1;
    if (q < 0){
        if (is_sink_token(to)){
            q = ensure_sink(A);
        } else {
            diag(path, ln->no, "error", "unknown state '%s'", to);
            return errs + 1;
        }
    }
    at_add_edge(A, from, sym, q, ln->no);
    return errs;
}

int at_parse(const char *path, AtKind kind, Automaton *A){
    at_init(A);
    Line *lines = NULL;
    int nl = 0;
    if (load_lines(path, &lines, &nl) != 0) return -1;

    enum { SEC_NONE, SEC_STATES, SEC_TRANS };
    int errors = 0;

    // Two passes, so that #transitions may even appear before #states.
    for (int pass = 1; pass <= 2; pass++){
        int sec = SEC_NONE;
        bool header_pending = false;
        for (int i = 0; i < nl; i++){
            char *t = lines[i].text;
            while (isspace((unsigned char)*t)) t++;
            if (!*t) continue;

            if (*t == '#'){
                // Section marker is the first cell: spreadsheets like to
                // export "#states,," so look only up to the first comma.
                char name[32];
                size_t k = 0;
                while (t[k] && t[k] != ',' && k < sizeof name - 1){ name[k] = t[k]; k++; }
                name[k] = '\0';
                char *nm = at_trim(name);
                if (at_ieq(nm, "#states"))           { sec = SEC_STATES; header_pending = true; }
                else if (at_ieq(nm, "#transitions")) { sec = SEC_TRANS;  header_pending = true; }
                continue;  // any other '#' line is a comment
            }
            if (sec == SEC_STATES && pass == 1)
                errors += parse_state_row(path, &lines[i], t, A, &header_pending);
            else if (sec == SEC_TRANS && pass == 2)
                errors += parse_trans_row(path, &lines[i], t, kind, A, &header_pending);
        }
    }

    for (int i = 0; i < nl; i++) free(lines[i].text);
    free(lines);

    int starts = 0;
    for (int i = 0; i < A->n_states; i++)
        if (A->states[i].is_start){ A->start = i; starts++; }
    if (A->n_states == 0){
        diag(path, 0, "error", "no states found (is the '#states' section missing?)");
        errors++;
    } else if (starts != 1){
        diag(path, 0, "error", "there must be exactly one initial state (found %d)", starts);
        errors++;
    }

    if (errors){
        at_free(A);
        return -1;
    }
    return 0;
}

// ============================================================================
// Writers
// ============================================================================

static void csv_field(FILE *f, const char *s){
    size_t n = strlen(s);
    bool quote = n > 0 && (s[0] == '#' || isspace((unsigned char)s[0])
                                       || isspace((unsigned char)s[n-1]));
    if (strpbrk(s, ",\"\r\n")) quote = true;
    if (!quote){ fputs(s, f); return; }
    fputc('"', f);
    for (; *s; s++){
        if (*s == '"') fputc('"', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

static int close_checked(FILE *f, const char *path){
    int bad = ferror(f);
    if (fclose(f) != 0) bad = 1;
    if (bad){
        fprintf(stderr, "%s: write error\n", path);
        return -1;
    }
    return 0;
}

int at_write_csv(const char *path, const Automaton *A){
    FILE *f = fopen(path, "w");
    if (!f){
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return -1;
    }
    fputs("#states\nstate,isStart,isFinal\n", f);
    for (int i = 0; i < A->n_states; i++){
        csv_field(f, A->states[i].name);
        fprintf(f, ",%s,%s\n", A->states[i].is_start ? "yes" : "no",
                               A->states[i].is_final ? "yes" : "no");
    }
    fputs("\n#transitions\nfrom,symbol,to\n", f);
    for (int i = 0; i < A->n_edges; i++){
        const AtEdge *e = &A->edges[i];
        csv_field(f, A->states[e->from].name);
        fputc(',', f);
        csv_field(f, e->sym == AT_EPS ? "eps" : A->symbols[e->sym]);
        fputc(',', f);
        csv_field(f, A->states[e->to].name);
        fputc('\n', f);
    }
    return close_checked(f, path);
}

// Writes s as the body of a DOT double-quoted string.
static void dot_escaped(FILE *f, const char *s){
    for (; *s; s++){
        switch (*s){
            case '"':  fputs("\\\"", f); break;
            case '\\': fputs("\\\\", f); break;
            case '\n': fputs("\\n", f);  break;
            case '\r': break;
            default:   fputc(*s, f);
        }
    }
}
static void dot_quoted(FILE *f, const char *s){
    fputc('"', f);
    dot_escaped(f, s);
    fputc('"', f);
}

static int edge_cmp(const void *a, const void *b){
    const AtEdge *x = a, *y = b;
    if (x->from != y->from) return x->from < y->from ? -1 : 1;
    if (x->to   != y->to)   return x->to   < y->to   ? -1 : 1;
    int sx = x->sym < 0 ? INT_MAX : x->sym;  // epsilon last
    int sy = y->sym < 0 ? INT_MAX : y->sym;
    return (sx > sy) - (sx < sy);
}

int at_write_dot(const char *path, const char *graph_name, const Automaton *A){
    FILE *f = fopen(path, "w");
    if (!f){
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return -1;
    }
    fputs("digraph ", f);
    dot_quoted(f, graph_name);
    fputs(" {\n  rankdir=LR;\n  node [shape=circle];\n"
          "  __automatools_start [shape=point];\n", f);

    for (int i = 0; i < A->n_states; i++){
        fputs("  ", f);
        dot_quoted(f, A->states[i].name);
        fprintf(f, " [shape=%s];\n", A->states[i].is_final ? "doublecircle" : "circle");
    }
    if (A->start >= 0){
        fputs("  __automatools_start -> ", f);
        dot_quoted(f, A->states[A->start].name);
        fputs(";\n", f);
    }

    // One DOT edge per (from,to) pair, labels merged: "a,b,eps"
    AtEdge *e = NULL;
    if (A->n_edges > 0){
        e = at_xrealloc(NULL, (size_t)A->n_edges * sizeof *e);
        memcpy(e, A->edges, (size_t)A->n_edges * sizeof *e);
        qsort(e, (size_t)A->n_edges, sizeof *e, edge_cmp);
    }
    for (int i = 0; i < A->n_edges; ){
        fputs("  ", f);
        dot_quoted(f, A->states[e[i].from].name);
        fputs(" -> ", f);
        dot_quoted(f, A->states[e[i].to].name);
        fputs(" [label=\"", f);
        bool first = true;
        int last_sym = INT_MIN;
        int j = i;
        while (j < A->n_edges && e[j].from == e[i].from && e[j].to == e[i].to){
            if (e[j].sym != last_sym){  // skip repeated (from,sym,to)
                if (!first) fputc(',', f);
                dot_escaped(f, e[j].sym == AT_EPS ? "eps" : A->symbols[e[j].sym]);
                first = false;
                last_sym = e[j].sym;
            }
            j++;
        }
        fputs("\"];\n", f);
        i = j;
    }
    free(e);

    fputs("}\n", f);
    return close_checked(f, path);
}

// ============================================================================
// Graphviz
// ============================================================================

// A path starting with '-' would be read by dot as an option.
static char *safe_path(const char *p){
    return p[0] == '-' ? at_with_ext("./", p) : at_xstrdup(p);
}

int at_render(const char *fmt, const char *dot_path, const char *out_path){
    char *targ = at_with_ext("-T", fmt);
    char *in   = safe_path(dot_path);
    char *out  = safe_path(out_path);
    char *argv[] = { "dot", targ, in, "-o", out, NULL };

    int rc;
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0){
        perror("fork");
        rc = -1;
    } else if (pid == 0){
        execvp("dot", argv);
        _exit(127);
    } else {
        int st = 0;
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
        if (WIFEXITED(st) && WEXITSTATUS(st) == 0) rc = 0;
        else if (WIFEXITED(st) && WEXITSTATUS(st) == 127) rc = 127;
        else rc = 1;
    }

    if (rc == 127)
        fprintf(stderr, "warning: Graphviz ('dot') not found; %s was not generated "
                        "(the .dot file was kept)\n", out_path);
    else if (rc != 0)
        fprintf(stderr, "warning: Graphviz failed to render %s "
                        "(the .dot file was kept)\n", out_path);
    free(targ);
    free(in);
    free(out);
    return rc;
}

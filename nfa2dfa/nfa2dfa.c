// SPDX-License-Identifier: AGPL-3.0-only
//
// nfa2dfa - NFA (sectioned CSV) -> DFA by subset construction.
// Writes the DFA as a sectioned CSV (readable by dfa2dot), a .dot and, if
// Graphviz is installed, an .svg.
//
// Build: make   (or: gcc -O2 -Icommon nfa2dfa/nfa2dfa.c common/automata.c -o nfa2dfa)

#define _POSIX_C_SOURCE 200809L

#include "automata.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NFA_MAX_STATES 64         // an NFA state set is one 64-bit word
#define DFA_MAX_STATES 100000     // safety net against exponential blowup
#define TABLE_SIZE     (1u << 18) // hash table slots, > 2 * DFA_MAX_STATES

typedef uint64_t u64;

static void print_help(const char *prog){
    printf(
        "nfa2dfa - NFA (sectioned CSV) -> DFA (CSV + DOT + SVG)\n"
        "\n"
        "USAGE:\n"
        "  %s <nfa.csv> <output_base>\n"
        "  %s --help | -h\n"
        "\n"
        "Ex.: %s exerciseA.csv dfa_exA   # generates dfa_exA.csv / .dot / .svg\n"
        "\n"
        "INPUT FORMAT:\n"
        "  #states\n"
        "  state,isStart,isFinal\n"
        "  q0,yes,no\n"
        "  q1,no,yes\n"
        "\n"
        "  #transitions\n"
        "  from,symbol,to\n"
        "  q0,a,q0|q1\n"
        "  q0,eps,q1\n"
        "  q1,a,-\n"
        "\n"
        "  Several destinations: q0|q1, q0;q1 or 'q0 q1'. '-' or an empty cell: none.\n"
        "  Epsilon is written eps, epsilon, ε or λ.\n"
        "  Whole lines starting with '#' (other than the section names) are comments.\n"
        "\n"
        "OUTPUT:\n"
        "  <base>.csv  the DFA in the same format (dfa2dot can read it)\n"
        "  <base>.dot  Graphviz source\n"
        "  <base>.svg  rendered graph (only if Graphviz is installed)\n"
        "  DFA states are named after the NFA state sets: {q0,q1}, and ∅ for the\n"
        "  empty set.\n"
        "\n"
        "LIMITS:\n"
        "  At most %d NFA states and %d DFA states.\n"
        "  Exit codes: 0 ok, 1 usage error, invalid input or limit exceeded.\n",
        prog, prog, prog, NFA_MAX_STATES, DFA_MAX_STATES);
}

// ---------- bit helpers ----------

static int lowest_bit(u64 x){
#if defined(__GNUC__)
    return __builtin_ctzll(x);
#else
    int i = 0;
    while (!(x & 1)) { x >>= 1; i++; }
    return i;
#endif
}

static u64 eps_closure(const u64 *eps, u64 S){
    u64 closure = S, stack = S;
    while (stack){
        int i = lowest_bit(stack);
        stack &= stack - 1;
        u64 nxt = eps[i] & ~closure;
        closure |= nxt;
        stack   |= nxt;
    }
    return closure;
}

static u64 move_on(const u64 *trans, int m, u64 S, int s){
    u64 out = 0;
    while (S){
        int i = lowest_bit(S);
        S &= S - 1;
        out |= trans[(size_t)i * (size_t)m + (size_t)s];
    }
    return out;
}

// ---------- set -> DFA state name ----------

static char *set_name(const Automaton *N, u64 set){
    if (!set) return at_xstrdup("∅");
    size_t len = 3;  // "{" "}" NUL
    for (int i = 0; i < N->n_states; i++)
        if (set & (1ULL << i)) len += strlen(N->states[i].name) + 1;
    char *out = at_xrealloc(NULL, len);
    char *p = out;
    *p++ = '{';
    bool first = true;
    for (int i = 0; i < N->n_states; i++){
        if (!(set & (1ULL << i))) continue;
        if (!first) *p++ = ',';
        size_t l = strlen(N->states[i].name);
        memcpy(p, N->states[i].name, l);
        p += l;
        first = false;
    }
    *p++ = '}';
    *p = '\0';
    return out;
}

// ---------- subset -> index hash table (open addressing) ----------

static size_t hash64(u64 x){
    x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27; x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return (size_t)x;
}

typedef struct {
    u64 *sets;     // sets[i] = NFA state set of DFA state i
    int *trans;    // trans[i*m + s] = DFA state reached from i on symbol s
    int  n, cap;
    int *table;    // slot = DFA index + 1, 0 = empty
} Subsets;

static int subsets_find_or_add(Subsets *D, int m, u64 set, bool *added){
    size_t h = hash64(set) & (TABLE_SIZE - 1);
    while (D->table[h]){
        if (D->sets[D->table[h] - 1] == set){ *added = false; return D->table[h] - 1; }
        h = (h + 1) & (TABLE_SIZE - 1);
    }
    if (D->n >= DFA_MAX_STATES) return -1;
    if (D->n == D->cap){
        D->cap = D->cap ? D->cap * 2 : 64;
        D->sets  = at_xrealloc(D->sets,  (size_t)D->cap * sizeof *D->sets);
        D->trans = at_xrealloc(D->trans, (size_t)D->cap * (size_t)(m ? m : 1) * sizeof *D->trans);
    }
    D->sets[D->n] = set;
    D->table[h]   = D->n + 1;
    *added = true;
    return D->n++;
}

int main(int argc, char **argv){
    for (int i = 1; i < argc; i++){
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")){
            print_help(argv[0]);
            return 0;
        }
    }
    if (argc != 3){
        fprintf(stderr, "Error: expected 2 arguments. Usage: %s <nfa.csv> <output_base>\n", argv[0]);
        fprintf(stderr, "Hint: %s --help\n", argv[0]);
        return 1;
    }
    const char *in_csv   = argv[1];
    const char *out_base = argv[2];

    Automaton N;
    if (at_parse(in_csv, AT_NFA, &N) != 0) return 1;
    if (N.n_states > NFA_MAX_STATES){
        fprintf(stderr, "%s: error: nfa2dfa supports at most %d NFA states (found %d)\n",
                in_csv, NFA_MAX_STATES, N.n_states);
        at_free(&N);
        return 1;
    }

    // NFA as bitsets
    int n = N.n_states, m = N.n_symbols;
    u64 *eps   = calloc((size_t)n, sizeof *eps);
    u64 *trans = calloc((size_t)n * (size_t)(m ? m : 1), sizeof *trans);
    if (!eps || !trans){ fprintf(stderr, "error: out of memory\n"); return 1; }
    u64 finals = 0;
    for (int i = 0; i < n; i++) if (N.states[i].is_final) finals |= 1ULL << i;
    for (int i = 0; i < N.n_edges; i++){
        const AtEdge *e = &N.edges[i];
        u64 bit = 1ULL << e->to;
        if (e->sym == AT_EPS) eps[e->from] |= bit;
        else trans[(size_t)e->from * (size_t)m + (size_t)e->sym] |= bit;
    }

    // Subset construction
    Subsets D = {0};
    D.table = calloc(TABLE_SIZE, sizeof *D.table);
    if (!D.table){ fprintf(stderr, "error: out of memory\n"); return 1; }
    bool added;
    subsets_find_or_add(&D, m, eps_closure(eps, 1ULL << N.start), &added);
    for (int i = 0; i < D.n; i++){
        for (int s = 0; s < m; s++){
            u64 U = eps_closure(eps, move_on(trans, m, D.sets[i], s));
            int j = subsets_find_or_add(&D, m, U, &added);
            if (j < 0){
                fprintf(stderr, "%s: error: the DFA would exceed %d states\n", in_csv, DFA_MAX_STATES);
                return 1;
            }
            D.trans[(size_t)i * (size_t)m + (size_t)s] = j;
        }
    }

    // Build the DFA as an Automaton so the shared writers can be used
    Automaton R;
    at_init(&R);
    for (int s = 0; s < m; s++) at_add_symbol(&R, N.symbols[s]);
    for (int i = 0; i < D.n; i++){
        char *name = set_name(&N, D.sets[i]);
        at_add_state(&R, name, i == 0, (D.sets[i] & finals) != 0);
        free(name);
    }
    R.start = 0;
    for (int i = 0; i < D.n; i++)
        for (int s = 0; s < m; s++)
            at_add_edge(&R, i, s, D.trans[(size_t)i * (size_t)m + (size_t)s], 0);

    char *csv_path = at_with_ext(out_base, ".csv");
    char *dot_path = at_with_ext(out_base, ".dot");
    char *svg_path = at_with_ext(out_base, ".svg");

    int rc = 0;
    if (at_write_csv(csv_path, &R) != 0 || at_write_dot(dot_path, out_base, &R) != 0){
        rc = 1;
    } else {
        fprintf(stderr, "Generated %s\n", csv_path);
        fprintf(stderr, "Generated %s\n", dot_path);
        if (at_render("svg", dot_path, svg_path) == 0)
            fprintf(stderr, "Generated %s\n", svg_path);
    }

    free(csv_path); free(dot_path); free(svg_path);
    free(D.sets); free(D.trans); free(D.table);
    free(eps); free(trans);
    at_free(&R);
    at_free(&N);
    return rc;
}

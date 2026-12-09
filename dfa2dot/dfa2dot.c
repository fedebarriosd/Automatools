// SPDX-License-Identifier: AGPL-3.0-only
//
// dfa2dot - reads a DFA from a sectioned CSV and writes a Graphviz .dot file
// (plus a .png if Graphviz is installed).
//
// Build: make   (or: gcc -O2 -Icommon dfa2dot/dfa2dot.c common/automata.c -o dfa2dot)

#define _POSIX_C_SOURCE 200809L

#include "automata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_help(const char *prog){
    printf(
        "dfa2dot - DFA (sectioned CSV) -> DOT (+ PNG if Graphviz is available)\n"
        "\n"
        "USAGE:\n"
        "  %s <dfa.csv> [output]\n"
        "  %s --help | -h\n"
        "\n"
        "ARGUMENTS:\n"
        "  dfa.csv   CSV file with #states and #transitions sections\n"
        "  output    Base name for the output files (default: dfa)\n"
        "            Generates <output>.dot and, if possible, <output>.png\n"
        "\n"
        "CSV FORMAT:\n"
        "  #states\n"
        "  state,isStart,isFinal\n"
        "  q0,yes,no\n"
        "  q1,no,yes\n"
        "\n"
        "  #transitions\n"
        "  from,symbol,to\n"
        "  q0,a,q1\n"
        "  q1,b,q0\n"
        "\n"
        "IMPLICIT SINK:\n"
        "  Leave 'to' empty, or use one of: ∅  -  _  sink  dead  null  phi.\n"
        "  The program creates a 'sink' state with a self-loop on every symbol and\n"
        "  sends every missing transition to it. (A state you declared with one of\n"
        "  those names is used as a normal state.) Without a sink, missing\n"
        "  transitions are reported as warnings.\n"
        "\n"
        "NOTES:\n"
        "  - Exactly one initial state; any number of final states.\n"
        "  - Every state used in #transitions must be declared in #states.\n"
        "  - Redefining delta(q,a) overwrites it (with a warning).\n"
        "  - Exit codes: 0 ok, 1 usage error or invalid input.\n",
        prog, prog);
}

// Makes delta total when a sink is in use, otherwise reports the holes.
// Rebuilds A->edges in canonical order (state-major, then symbol).
static void complete_dfa(const char *csv, Automaton *A){
    int n = A->n_states, m = A->n_symbols;
    int *delta = at_xrealloc(NULL, (size_t)n * (size_t)m * sizeof *delta);
    for (size_t i = 0; i < (size_t)n * (size_t)m; i++) delta[i] = -1;

    for (int i = 0; i < A->n_edges; i++){
        const AtEdge *e = &A->edges[i];
        int *slot = &delta[(size_t)e->from * m + e->sym];
        if (*slot != -1)
            fprintf(stderr, "%s:%d: warning: overwriting delta(%s,%s)\n", csv, e->line,
                    A->states[e->from].name, A->symbols[e->sym]);
        *slot = e->to;
    }

    if (A->sink >= 0){
        // the sink loops on every symbol unless the user said otherwise
        for (int s = 0; s < m; s++)
            if (delta[(size_t)A->sink * m + s] == -1) delta[(size_t)A->sink * m + s] = A->sink;
        for (int q = 0; q < n; q++)
            for (int s = 0; s < m; s++)
                if (delta[(size_t)q * m + s] == -1) delta[(size_t)q * m + s] = A->sink;
    } else {
        for (int q = 0; q < n; q++)
            for (int s = 0; s < m; s++)
                if (delta[(size_t)q * m + s] == -1)
                    fprintf(stderr, "%s: warning: incomplete delta at (%s,%s)\n",
                            csv, A->states[q].name, A->symbols[s]);
    }

    A->n_edges = 0;
    for (int q = 0; q < n; q++)
        for (int s = 0; s < m; s++)
            if (delta[(size_t)q * m + s] >= 0)
                at_add_edge(A, q, s, delta[(size_t)q * m + s], 0);
    free(delta);
}

int main(int argc, char **argv){
    for (int i = 1; i < argc; i++){
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")){
            print_help(argv[0]);
            return 0;
        }
    }
    if (argc < 2 || argc > 3){
        fprintf(stderr, "Usage: %s <dfa.csv> [output]\n", argv[0]);
        fprintf(stderr, "Try '%s --help' for more information.\n", argv[0]);
        return 1;
    }
    const char *in_csv = argv[1];
    const char *base   = argc == 3 ? argv[2] : "dfa";

    Automaton A;
    if (at_parse(in_csv, AT_DFA, &A) != 0) return 1;
    if (A.n_symbols == 0){
        fprintf(stderr, "%s: error: no symbols found (empty #transitions)\n", in_csv);
        at_free(&A);
        return 1;
    }
    complete_dfa(in_csv, &A);

    char *dot_path = at_with_ext(base, ".dot");
    char *png_path = at_with_ext(base, ".png");

    int rc = 0;
    if (at_write_dot(dot_path, base, &A) != 0){
        rc = 1;
    } else {
        fprintf(stderr, "Generated %s\n", dot_path);
        if (at_render("png", dot_path, png_path) == 0)
            fprintf(stderr, "Generated %s\n", png_path);
    }

    free(dot_path);
    free(png_path);
    at_free(&A);
    return rc;
}

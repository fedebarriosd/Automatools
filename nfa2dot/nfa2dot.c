// SPDX-License-Identifier: AGPL-3.0-only
//
// nfa2dot - reads an NFA from a sectioned CSV and writes a Graphviz .dot file
// (plus a .png if Graphviz is installed).
//
// Build: make   (or: gcc -O2 -Icommon nfa2dot/nfa2dot.c common/automata.c -o nfa2dot)

#define _POSIX_C_SOURCE 200809L

#include "automata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_help(const char *prog){
    printf(
        "nfa2dot - NFA (sectioned CSV) -> DOT (+ PNG if Graphviz is available)\n"
        "\n"
        "USAGE:\n"
        "  %s <nfa.csv> [output]\n"
        "  %s --help | -h\n"
        "\n"
        "ARGUMENTS:\n"
        "  nfa.csv   CSV file with #states and #transitions sections\n"
        "  output    Base name for the output files (default: nfa)\n"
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
        "  q0,1,q1|q0\n"
        "  q1,eps,q0\n"
        "  q1,0,-\n"
        "\n"
        "NOTES:\n"
        "  - Several destinations: q1|q0, q1;q0 or 'q1 q0'. '-' or an empty cell: none.\n"
        "  - Epsilon is written eps, epsilon, ε or λ.\n"
        "  - Whole lines starting with '#' (other than the section names) are comments.\n"
        "  - Exactly one initial state; any number of final states.\n"
        "  - Every state used in #transitions must be declared in #states.\n"
        "  - Epsilon is drawn as 'eps' and is not part of the alphabet.\n"
        "  - Exit codes: 0 ok, 1 usage error or invalid input.\n",
        prog, prog);
}

int main(int argc, char **argv){
    for (int i = 1; i < argc; i++){
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")){
            print_help(argv[0]);
            return 0;
        }
    }
    if (argc < 2 || argc > 3){
        fprintf(stderr, "Usage: %s <nfa.csv> [output]\n", argv[0]);
        fprintf(stderr, "Try '%s --help' for more information.\n", argv[0]);
        return 1;
    }
    const char *in_csv = argv[1];
    const char *base   = argc == 3 ? argv[2] : "nfa";

    Automaton A;
    if (at_parse(in_csv, AT_NFA, &A) != 0) return 1;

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

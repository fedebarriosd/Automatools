// SPDX-License-Identifier: AGPL-3.0-only
//
// automata.h - shared code for the Automatools programs.
//
// Everything the three tools have in common lives here: the in-memory
// automaton, the sectioned-CSV parser, the CSV/DOT writers and the Graphviz
// runner. This ensures all three tools have the same common interface.

#ifndef AUTOMATA_H
#define AUTOMATA_H

#include <stdbool.h>
#include <stdio.h>

// Symbol index used for epsilon transitions.
#define AT_EPS (-1)

typedef struct
{
  char *name;
  bool is_start;
  bool is_final;
} AtState;

typedef struct
{
  int from;
  int sym; // index into Automaton.symbols, or AT_EPS
  int to;
  int line; // source line in the input CSV (0 if generated)
} AtEdge;

typedef struct
{
  AtState *states;
  int n_states;
  int cap_states;
  char **symbols;
  int n_symbols;
  int cap_symbols; // never contains epsilon
  AtEdge *edges;
  int n_edges;
  int cap_edges;
  int start; // index of the initial state (set by at_parse)
  int sink;  // index of the implicit sink state (AT_DFA only), or -1
} Automaton;

typedef enum
{
  AT_NFA, // epsilon allowed, "to" may list several states
  AT_DFA  // no epsilon, one destination, empty/sink tokens create a sink
} AtKind;

// ---- Small utilities -------------------------------------------------------

void *at_xrealloc (void *p, size_t n); // exits on out-of-memory
char *at_xstrdup (const char *s);
char *at_trim (char *s); // trims in place, returns new start
bool at_ieq (const char *a, const char *b); // ASCII case-insensitive equality

// Splits one CSV line in place (commas, with "double quote" support). Fields
// are trimmed and unquoted. Stores up to `max` field pointers in `out` and
// returns the TOTAL number of fields found.
int at_split_csv (char *line, char **out, int max);

// ---- Automaton -------------------------------------------------------------

void at_init (Automaton *A);
void at_free (Automaton *A);
int at_find_state (const Automaton *A, const char *name); // -1 if missing
int at_add_state (Automaton *A, const char *name, bool is_start,
                  bool is_final);
int at_add_symbol (Automaton *A, const char *sym); // find or add
void at_add_edge (Automaton *A, int from, int sym, int to, int line);

// ---- Input / output --------------------------------------------------------

// Parses a sectioned CSV (#states / #transitions). Problems are reported on
// stderr as "file:line: error: ..." (all of them, not just the first).
// Returns 0 on success and -1 if the input is invalid.
int at_parse (const char *path, AtKind kind, Automaton *A);

// Writes the automaton in the same sectioned-CSV format that at_parse reads.
int at_write_csv (const char *path, const Automaton *A);

// Writes a Graphviz DOT file. Edges between the same pair of states are merged
// into a single edge with a comma-separated label.
int at_write_dot (const char *path, const char *graph_name,
                  const Automaton *A);

// Runs `dot -T<fmt> <dot_path> -o <out_path>` without going through a shell.
// Returns 0 on success; on failure prints a warning and returns non-zero.
int at_render (const char *fmt, const char *dot_path, const char *out_path);

// Returns a newly allocated "<base><ext>".
char *at_with_ext (const char *base, const char *ext);

#endif

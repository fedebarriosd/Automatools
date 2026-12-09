# Automatools

Three small C tools for finite automata: one converts an NFA to a DFA, the other two draw NFAs and DFAs with Graphviz. They all read the same CSV format. This file covers what each tool does, the shared format, and how to build and test everything. Each tool's own README has the rest.

## What's in this repository

| Directory | Tool | What it does |
|-----------|------|--------------|
| [`nfa2dfa/`](nfa2dfa/README-nfa2dfa.md) | `nfa2dfa` | NFA (CSV) ➜ DFA (CSV + DOT/SVG), using the subset construction. |
| [`nfa2dot/`](nfa2dot/README-nfa2dot.md) | `nfa2dot` | NFA (CSV) ➜ DOT/PNG. Draws the NFA as written, ε-transitions included, which helps when you are checking a definition or an exercise. |
| [`dfa2dot/`](dfa2dot/README-dfa2dot.md) | `dfa2dot` | DFA (CSV) ➜ DOT/PNG. Puts repeated labels on one edge, completes missing transitions with an implicit sink, and warns if you redefine a transition. |
| `common/` | | Shared code: the CSV parser, the DOT/CSV writers and the Graphviz runner. |
| `examples/` | | Sample input files. |
| `tests/` | | Regression tests (`make test`). |

## Which tool do I need?

- You have an NFA and want the equivalent DFA: `nfa2dfa`. It writes `<base>.csv`, `<base>.dot` and, if Graphviz is installed, `<base>.svg`.
- You only want to see an NFA: `nfa2dot`.
- You have a DFA, written by hand or produced by `nfa2dfa`, and want to draw it: `dfa2dot`.

## Build and test

You need a C11 compiler on a POSIX system (I use [gcc](https://gcc.gnu.org/)) and `make`. [Graphviz](https://graphviz.org/) (the `dot` command) is optional and only needed for PNG/SVG output.

```bash
make            # builds build/nfa2dfa, build/nfa2dot and build/dfa2dot
make test       # runs the regression tests
make install    # installs into /usr/local/bin (PREFIX=... and DESTDIR=... are honored)
make clean
```

Without `make`, each tool is one source file plus the shared code:

```bash
gcc -O2 -Icommon nfa2dfa/nfa2dfa.c common/automata.c -o nfa2dfa-bin
```

To render images, install Graphviz (`sudo pacman -S graphviz`, or the equivalent in your package manager). Without it the tools still write the `.dot` file and warn that the image was not generated.

## Typical pipelines

1. NFA to DFA to diagram
```bash
./build/nfa2dfa examples/exerciseA.csv dfa_exA   # writes dfa_exA.csv, dfa_exA.dot, dfa_exA.svg
```

2. Draw an NFA or a DFA you already have
```bash
./build/nfa2dot examples/contains_101.csv contains_101
./build/dfa2dot examples/contains_01_alphabet_0123.csv contains_01
```

3. Edit the generated DFA and draw it again. The CSV that `nfa2dfa` writes is valid input for `dfa2dot`.
```bash
./build/dfa2dot dfa_exA.csv dfa_exA_png          # writes dfa_exA_png.dot and dfa_exA_png.png
```

## Input format

All three tools share one parser, so they accept exactly the same files:

```
#states
state,isStart,isFinal
p,yes,no
q,no,yes

#transitions
from,symbol,to
p,0,q|p
q,eps,p
q,1,-
```

- The `#states` and `#transitions` sections can come in any order. Other lines starting with `#` are comments, but only whole lines: text after a comma belongs to the cell. Blank lines are ignored.
- Header rows are optional. They are recognized by their exact column names (`state,isStart,...` and `from,symbol,...`), so a state called `state0` or `from_here` is fine.
- `isStart` and `isFinal` take `yes`, `true`, `1` or `y` for true, and `no`, `false`, `0`, `n` or an empty cell for false (case-insensitive). Anything else is reported and counts as false.
- There must be exactly one initial state. Any number of final states is fine.
- Every state used in `#transitions` has to be declared in `#states`. A typo like `q11` is an error with a line number, not a new state.
- Symbols can be any text without commas. In the NFA tools, ε-transitions are written `eps`, `epsilon`, `ε` or `λ`. A bare `e` is an ordinary symbol.
- In an NFA, `to` can list several states separated by `|`, `;` or spaces (`q|s`, `q;s`, `'q s'`). `-` or an empty cell means no transition. This also means state names in NFA destination lists can't contain `|`, `;` or spaces.
- `dfa2dot` takes one destination per row. The implicit sink is described in the [dfa2dot README](dfa2dot/README-dfa2dot.md).
- Fields can be wrapped in double quotes (`"{p,q}"`). That is how `nfa2dfa` writes state names that contain commas. Quote names that start with `#` as well.
- UTF-8 BOM, CRLF line endings, spreadsheet-style section markers (`#states,,`) and rows of empty cells are accepted.

## Messages and exit codes

Problems go to stderr as `file:line: error: ...` or `file:line: warning: ...`, and the tools report every error they find, not just the first. Exit code `0` means success (a missing Graphviz is only a warning). Exit code `1` means a usage error, invalid input or an exceeded limit.

## Quick tips

- Quote output names that contain spaces in your shell. The tools handle any file name safely.
- For reports, SVG is usually the best choice because it scales.
- If you see strange characters, check the CSV encoding (`hexdump -C`, `file`).

## Philosophy

Free as in freedom, not free beer. Forever.

## License

GNU Affero General Public License 3.0

# dfa2dot

## From DFA (CSV) to DOT/PNG

Converts a **DFA** described in **CSV** (with `#states` and `#transitions` sections) into a **.dot** file and, if Graphviz is available, also a **.png**. It reads what [`nfa2dfa`](../nfa2dfa/README-nfa2dfa.md) writes.

## Build
```bash
make                  # from the repository root: builds build/dfa2dot
# or, by hand:
gcc -O2 -Icommon dfa2dot/dfa2dot.c common/automata.c -o dfa2dot-bin
# optional, for PNG rendering:
sudo pacman -S graphviz   # (or your package manager)
```
## Usage
```bash
./build/dfa2dot <dfa.csv> [output]
./build/dfa2dot --help   # or -h
```
## Minimum CSV format
```
#states
state,isStart,isFinal
q0,yes,no
q1,no,yes

#transitions
from,symbol,to
q0,a,q1
q1,b,q0
```
The format is shared by all the tools; see the [root README](../README.md#input-format-shared-by-all-three-tools) for the details.

-   Header rows are optional. Valid booleans (case-insensitive): `yes`, `true`, `1`, `y`.

-   There must be exactly one initial state.

-   Every state used in `#transitions` must be declared in `#states`.

-   One destination per row: `q0,a,q1|q2` is rejected (that is an NFA; use `nfa2dot`). So are ε-transitions.
---
### Notes
-   The DFA should be total; missing transitions are reported on `stderr` as warnings.

-   Implicit sink: you can send a transition "to nowhere" by leaving `to` empty or using `∅`, `-`, `_`, `sink`, `dead`, `null`, or `phi`. The program automatically creates a `sink` state with a self-loop for every symbol and completes missing δ transitions to `sink`. If you don't use this option, incomplete δ transitions are reported as warnings. A state that you declare yourself with one of those names (for example the `∅` state written by `nfa2dfa`) is used as an ordinary state.

-   If you redefine δ(q, a), the last definition wins (with a warning that includes the line number).

-   Groups identical labels per edge (e.g.: `a,b`).

-   Always generates `<output>.dot` (default output name: `dfa`) and, if Graphviz (`dot`) is available, also `<output>.png`. If Graphviz is missing the tool warns and still exits with `0`.

-   Exit codes: `0` ok, `1` usage error or invalid input.
### Quick example
```bash
./build/dfa2dot examples/contains_01_alphabet_0123.csv contains_01
./build/dfa2dot examples/dfa_sink_demo.csv sink_demo     # implicit sink
```

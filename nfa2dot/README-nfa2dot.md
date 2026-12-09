# nfa2dot

## From NFA (CSV) to DOT/PNG

Converts an NFA described in CSV (with `#states` and `#transitions` sections) into a `.dot` file and, if Graphviz is available, also a `.png`.

## Build
```bash
make                  # from the repository root: builds build/nfa2dot
# or, by hand:
gcc -O2 -Icommon nfa2dot/nfa2dot.c common/automata.c -o nfa2dot-bin
# optional, for PNG rendering:
sudo pacman -S graphviz   # (or your package manager)
```
## Usage
```bash
./build/nfa2dot <nfa.csv> [output]
./build/nfa2dot --help   # or -h
```
## Minimum CSV format
```
#states
state,isStart,isFinal
q0,yes,no
q1,no,yes

#transitions
from,symbol,to
q0,a,q0|q1
q1,eps,q0
```
The format is shared by all the tools; see the [root README](../README.md#input-format-shared-by-all-three-tools) for the details.

- Header rows are optional. Valid booleans (case-insensitive): `yes`, `true`, `1`, `y`.
- There must be exactly one initial state. There may be multiple final states.
- ε-transitions: `eps`, `epsilon`, `ε` or `λ`. They are drawn as `eps` and are **not** part of the alphabet.
- In `to` you can list several destinations with `|`, `;` or spaces (`q0|q1`, `q0;q1`, `'q0 q1'`). `-` or an empty cell means "no transition".
---
### Notes

-   This is an NFA: a total δ and determinism are not required.

-   Every state used in `#transitions` must be declared in `#states`; unknown names are errors reported with their line number.

-   States without any transition are still drawn.

-   Groups identical labels per edge (e.g.: `a,b,eps`).

-   Always generates `<output>.dot` (default output name: `nfa`) and, if Graphviz (`dot`) is available, also `<output>.png`. If Graphviz is missing the tool warns and still exits with `0`.

-   Exit codes: `0` ok, `1` usage error or invalid input.

### Quick example
```bash
./build/nfa2dot examples/contains_101.csv contains_101
```

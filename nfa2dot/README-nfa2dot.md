# Automatools

## nfa2dot — from CSV to DOT/PNG

Converts an NFA described in CSV (with `#states` and `#transitions` sections) into a `.dot` file and, if Graphviz is available, also a `.png`.

## Build
```bash
gcc -O2 -std=c11 nfa2dot.c -o nfa2dot
# optional for PNG:
sudo pacman -S graphviz   # (or your package manager)
```
## Usage
```bash
./nfa2dot <nfa.csv> [output]
./nfa2dot --help   # or -h
```
## Minimum CSV format
```bash
#states
state,isStart,isFinal
q0,yes,no
q1,no,yes

#transitions
from,symbol,to
q0,a,q0|q1
q1,eps,q0
```
-   The first line after each section header is ignored.
    
-   Valid booleans (case-insensitive): `true`, `1`, `yes`, `y`.
    
-   There must be exactly one initial state. There may be multiple final states.
    
-   `eps` represents an ε-transition and is **not** added to the alphabet.
    
-   In `to` you can list multiple destinations with `|`.
---
### Notes

-   This is an NFA: total δ and determinism are not required.
    
-   Groups identical labels per edge (e.g.: `a,b,eps`).
    
-   Always generates `<output>.dot` and, if Graphviz (`dot`) is available, also `<output>.png`.
    
-   Exit codes: `0` ok, `1` error/invalid CSV.
    

### Quick example
```bash
./nfa2dot contains_101.csv contains_101
```

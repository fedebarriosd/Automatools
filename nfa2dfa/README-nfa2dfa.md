# Herramientas para Autómatas

## nfa2dfa — de AFND (CSV) a AFD (CSV + DOT/SVG)

Convierte un AFND descrito en CSV con secciones #states y #transitions en su AFD equivalente (construcción por subconjuntos). Exporta la tabla del AFD en CSV y, si tenés Graphviz, también el .dot y el .svg.

## Build
```bash
gcc nfa2dfa.c -o nfa2dfa
# opcional para render SVG (requiere Graphviz):
sudo pacman -S graphviz   # (o el gestor que uses)
```
## Uso
```bash
./nfa2dfa <afnd.csv> <salida_base>
./nfa2dfa --help   # o -h
```
## Formato CSV del AFND
```bash
#states
state,isStart,isFinal
p,yes,no
q,no,yes
r,no,no

#transitions
from,symbol,to
p,0,q|s        # múltiples destinos en una celda: q|s  (también vale 'q|s' o "q s")
p,1,q
q,0,r
q,1,q|r
r,0,s
r,1,p
s,0,-
s,1,p
```
En #states debe haber exactamente un isStart=yes.

isFinal admite: yes/true/1/y (case-insensitive).

En #transitions el campo to puede listar varios destinos con |, ; o espacio.

- o celda vacía ⇒ sin transición.

Épsilon: usá epsilon/eps/e/ε/λ en la columna symbol.
### Notas
- Límite didáctico: hasta 64 estados en el AFND (bitset de 64 bits).

- Los estados del AFD se nombran como conjuntos: {p,q}, {r,s}, ∅.

- Parser tolerante a CRLF/BOM/filas incompletas; avisa por stderr.

- Códigos de salida: 0 ok, >0 error.

### Ejemplo rápido
```bash
./nfa2dfa ejercicioA.csv dfa_ejA
# -> dfa_ejA.csv  dfa_ejA.dot  dfa_ejA.svg
```

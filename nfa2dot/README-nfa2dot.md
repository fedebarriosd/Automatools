# Herramientas para Autómatas

## nfa2dot — de CSV a DOT/PNG

Convierte un AFND descrito en CSV (secciones `#states` y `#transitions`) en un .dot y, si tenés Graphviz, también un .png.

## Build
```bash
gcc -O2 -std=c11 nfa2dot.c -o nfa2dot
# opcional para PNG:
sudo pacman -S graphviz   # (o el gestor que uses)
```
## Uso
```bash
./nfa2dot <nfa.csv> [salida]
./nfa2dot --help   # o -h
```
## Formato CSV mínimo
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
-   La primera línea tras cada sección se ignora como encabezado.
    
-   Booleanos válidos (case-insensitive): `true`, `1`, `yes`, `y`.
    
-   Debe haber exactamente un** estado inicial. Puede haber varios finales.
    
-   `eps` representa una ε-transición y **no** se agrega al alfabeto.
    
-   En `to` podés listar múltiples destinos con `|`.
---
### Notas

-   Es un AFND: no exige δ total ni determinismo.
    
-   Agrupa etiquetas iguales por arista (ej.: `a,b,eps`).
    
-   Genera siempre `<salida>.dot` y, si está Graphviz (`dot`), también `<salida>.png`.
    
-   Códigos de salida: `0` ok, `1` error/CSV inválido.
    

### Ejemplo rápido
```bash
./nfa2dot contiene_101.csv contiene_101
```

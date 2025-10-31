# Herramientas para Autómatas
Bienvenido al ranchito de utilidades AFND/AFD. Este README es el mapa de terreno, lo detalles finos (formatos exactos, ejemplos largos) ya están en los README particulares de cada herramienta; acá te cuento qué es cada cosa, cuándo usarla y cómo encajan entre sí.

Qué hay en este directorio:

-   `nfa2dfa.c` → **AFND (CSV) ➜ AFD (CSV + DOT/SVG)**  
    Usa construcción por subconjuntos. Ideal para pasar de especificaciones no deterministas a deterministas y de ahí a diagrama.
    
-   `nfa2dot.c` → **AFND (CSV seccionado) ➜ DOT/PNG**  
    Dibuja directamente un AFND (incluye ε). Útil para chequear visualmente definiciones o ejercicios.
    
-   `dfa2dot.c` → **AFD (CSV seccionado) ➜ DOT/PNG**  
    Dibuja AFDs totales, agrupa etiquetas repetidas y te avisa si redefinís transiciones.
  
##   Cuándo usar cada herramienta

- **Estoy diseñando un AFND y quiero su AFD equivalente**  
    → `nfa2dfa` (saca `dfa.csv` y, si querés, `dfa.dot`/`dfa.svg`).
    
- **Solo quiero ver el grafo del AFND que ya tengo**  
    → `nfa2dot` (lee CSV con secciones `#states`/`#transitions` y escupe DOT/PNG).
    
- **Ya tengo un AFD (por ejemplo, el que generó `nfa2dfa`) y quiero dibujarlo**
    → `dfa2dot` (misma onda que `nfa2dot` pero para deterministas).

## Pipelines típicos (flujo de trabajo)

1.  AFND ➜ AFD ➜ Diagrama
```bash
./nfa2dfa mi_afnd.csv dfa_salida    # genera dfa_salida.csv/.dot/.svg
```
2. Dibujar un AFND o AFD seccionado
```bash
./nfa2dot mi_afnd.csv mi_afnd
./dfa2dot mi_afd.csv  mi_afd
```

## Formatos de entrada (resumen mental)
```bash
#states
state,isStart,isFinal
...

#transitions
from,symbol,to
...
```
- En `nfa2dfa` y `nfa2dot`, el `symbol` puede ser `epsilon/eps/e/ε/λ`.
- El campo `to` acepta múltiples destino en una sola celda (q|s, 'q|s', q s, q;s).
- En `#states` debe haber solo un estado inicial.
## Requisitos y build (síntesis)
- C estándar y un compilador (yo personalmente uso [gcc](https://gcc.gnu.org/)).
- [Graphviz](https://graphviz.org/) (comando `dot`) para renderizar PNG/SVG desde DOT.
```bash
gcc -O2 nfa2dfa.c -o nfa2dfa
gcc -O2 -std=c11 nfa2dot.c -o nfa2dot
gcc -O2 dfa2dot.c -o dfa2dot
# Render (si pedís DOT/SVG/PNG): sudo pacman -S graphviz  # o el gestor que uses
```
---
### Consejos rápidos
Si el shell te interpreta algo raro, citá nombres con espacios o |.

Si ves cosas extrañas, revisá el CSV por BOM/CRLF (hexdump -C, dos2unix).

Para informes, suele convenir SVG (escala perfecto).

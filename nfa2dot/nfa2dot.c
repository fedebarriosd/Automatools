// Lee un AFND desde CSV (#states / #transitions) y genera .dot (+.png si hay Graphviz).
// - En #transitions, "to" puede tener varios destinos separados por '|'
// - El símbolo puede ser "eps" (ε-transición)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>

#define MAX_STATES   256
#define MAX_SYMBOLS  256
#define MAX_NAME     128
#define MAX_LINE     2048

typedef struct {
    char name[MAX_NAME];
    bool is_final;
} State;

static State states[MAX_STATES];
static int   n_states = 0;
static int   start_idx = -1;

// Alfabeto (EXCLUYE "eps")
static char  symbols[MAX_SYMBOLS][MAX_NAME];
static int   n_symbols = 0;

// AFND: deltaN[q][s][p] = 1 si hay transición con símbolo s de q a p
static unsigned char deltaN[MAX_STATES][MAX_SYMBOLS][MAX_STATES];

// ε-transiciones: epsN[q][p] = 1 si hay ε de q a p
static unsigned char epsN[MAX_STATES][MAX_STATES];

static void die(const char *msg){
    fprintf(stderr, "ERROR: %s\n", msg);
    exit(1);
}

static void print_help(const char *prog){
    fprintf(stdout,
        "nfa2dot — Lee un AFND desde CSV y genera DOT (+PNG si hay Graphviz)\n"
        "\n"
        "USO:\n"
        "  %s <nfa.csv> [salida]\n"
        "\n"
        "ARGUMENTOS:\n"
        "  nfa.csv   Archivo CSV con secciones #states y #transitions\n"
        "  salida    Nombre base de salida (por defecto: nfa)\n"
        "\n"
        "EJEMPLO:\n"
        "  %s nfa.csv ej1\n"
        "\n"
        "FORMATO CSV:\n"
        "  #states\n"
        "  state,isStart,isFinal\n"
        "  q0,1,0\n"
        "  q1,0,1\n"
        "\n"
        "  #transitions\n"
        "  from,symbol,to\n"
        "  q0,1,q1|q2\n"
        "  q1,eps,q0\n"
        "\n"
        "NOTAS:\n"
        "  - 'eps' representa transiciones ε y NO entra al alfabeto.\n"
        "  - En 'to' podés listar múltiples destinos separados por '|'.\n"
        "  - Siempre se genera <salida>.dot. Para PNG se requiere Graphviz (dot).\n",
        prog, prog
    );
}

static char *ltrim(char *s){
    while (*s && isspace((unsigned char)*s)) s++;
    return s;
}
static void rtrim_inplace(char *s){
    int n = (int)strlen(s);
    while (n>0 && isspace((unsigned char)s[n-1])) s[--n] = '\0';
}
static void trim_inplace(char *s){
    char *p = ltrim(s);
    if (p != s) memmove(s, p, strlen(p)+1);
    rtrim_inplace(s);
}
static bool ieq(const char *a, const char *b){
    while (*a && *b){
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a==*b;
}

static int find_state(const char *name){
    for (int i=0;i<n_states;i++) if (strcmp(states[i].name, name)==0) return i;
    return -1;
}
static int add_state(const char *name){
    int i = find_state(name);
    if (i>=0) return i;
    if (n_states>=MAX_STATES) die("Demasiados estados.");
    strncpy(states[n_states].name, name, MAX_NAME-1);
    states[n_states].name[MAX_NAME-1] = '\0';
    states[n_states].is_final = false;
    return n_states++;
}

static int find_symbol(const char *sym){
    for (int i=0;i<n_symbols;i++) if (strcmp(symbols[i], sym)==0) return i;
    return -1;
}
static int add_symbol(const char *sym){
    if (ieq(sym,"eps")) return -2; // no agregar al alfabeto
    int i = find_symbol(sym);
    if (i>=0) return i;
    if (n_symbols>=MAX_SYMBOLS) die("Demasiados símbolos.");
    strncpy(symbols[n_symbols], sym, MAX_NAME-1);
    symbols[n_symbols][MAX_NAME-1] = '\0';
    return n_symbols++;
}

static bool parse_bool(const char *t){
    return ieq(t,"true") || ieq(t,"1") || ieq(t,"yes") || ieq(t,"y");
}

// split rápido por comas (sin comillas)
static void csv_split5(char *line, char *t0, char *t1, char *t2, char *t3, char *t4){
    char *p = line, *tok; int k = 0;
    while ((tok = strsep(&p, ",")) != NULL && k<5){
        trim_inplace(tok);
        switch (k){
            case 0: strncpy(t0,tok,MAX_NAME-1); t0[MAX_NAME-1]='\0'; break;
            case 1: strncpy(t1,tok,MAX_NAME-1); t1[MAX_NAME-1]='\0'; break;
            case 2: strncpy(t2,tok,MAX_NAME-1); t2[MAX_NAME-1]='\0'; break;
            case 3: strncpy(t3,tok,MAX_NAME-1); t3[MAX_NAME-1]='\0'; break;
            case 4: strncpy(t4,tok,MAX_NAME-1); t4[MAX_NAME-1]='\0'; break;
        }
        k++;
    }
    for (;k<5;k++){
        switch (k){
            case 0: t0[0]='\0'; break;
            case 1: t1[0]='\0'; break;
            case 2: t2[0]='\0'; break;
            case 3: t3[0]='\0'; break;
            case 4: t4[0]='\0'; break;
        }
    }
}

static void add_edge_multi_to(int q_from, const char *symTok, const char *toField){
    // toField puede ser "q1|q2|q3"
    char buf[MAX_LINE];
    strncpy(buf, toField, sizeof(buf)-1);
    buf[sizeof(buf)-1] = '\0';
    char *p = buf, *tok;

    if (ieq(symTok,"eps")){
        while ((tok = strsep(&p, "|")) != NULL){
            trim_inplace(tok);
            if(!tok[0]) continue;
            int q_to = add_state(tok);
            epsN[q_from][q_to] = 1;
        }
    } else {
        int s = add_symbol(symTok);
        if (s < 0) return; // por si "eps" se coló
        while ((tok = strsep(&p, "|")) != NULL){
            trim_inplace(tok);
            if(!tok[0]) continue;
            int q_to = add_state(tok);
            deltaN[q_from][s][q_to] = 1;
        }
    }
}

static void write_dot(const char *basename){
    char path[1024];
    snprintf(path, sizeof(path), "%s.dot", basename);
    FILE *f = fopen(path, "w");
    if(!f) die("No pude abrir el .dot para escribir.");

    fprintf(f, "digraph %s {\n", basename);
    fprintf(f, "  rankdir=LR;\n  node [shape=circle];\n");

    // finales
    bool anyF = false;
    for (int i=0;i<n_states;i++) if(states[i].is_final){ anyF = true; break; }
    if (anyF){
        fprintf(f, "  node [shape=doublecircle]; ");
        for (int i=0;i<n_states;i++) if(states[i].is_final)
            fprintf(f, "\"%s\" ", states[i].name);
        fprintf(f, ";\n  node [shape=circle];\n");
    }

    // inicio
    if (start_idx<0) die("Falta estado inicial.");
    fprintf(f, "  __start [shape=point];\n");
    fprintf(f, "  __start -> \"%s\";\n", states[start_idx].name);

    // Para cada par (i,j), juntar etiquetas: símbolos y/o eps si aplica
    for (int i=0;i<n_states;i++){
        for (int j=0;j<n_states;j++){
            char label[4096]; label[0]='\0';
            // símbolos
            for (int s=0;s<n_symbols;s++){
                if (deltaN[i][s][j]){
                    if (label[0]) strncat(label, ",", sizeof(label)-strlen(label)-1);
                    strncat(label, symbols[s], sizeof(label)-strlen(label)-1);
                }
            }
            // eps
            if (epsN[i][j]){
                if (label[0]) strncat(label, ",", sizeof(label)-strlen(label)-1);
                strncat(label, "eps", sizeof(label)-strlen(label)-1);
            }
            if (label[0]){
                fprintf(f, "  \"%s\" -> \"%s\" [label=\"%s\"];\n",
                        states[i].name, states[j].name, label);
            }
        }
    }

    fprintf(f, "}\n");
    fclose(f);
    fprintf(stderr, "Generado %s\n", path);
}

static void try_graphviz(const char *basename){
    char cmd[2048];
    snprintf(cmd, sizeof(cmd), "dot -Tpng %s.dot -o %s.png", basename, basename);
    int r = system(cmd);
    if (r==0){
        fprintf(stderr, "Generado %s.png\n", basename);
    } else {
        fprintf(stderr, "No ejecuté Graphviz (dot). ¿Está instalado? Quedó el .dot.\n");
    }
}

int main(int argc, char **argv){
    // Soporte --help / -h en cualquier posición
    for (int i=1; i<argc; ++i){
        if (strcmp(argv[i], "--help")==0 || strcmp(argv[i], "-h")==0){
            print_help(argv[0]);
            return 0;
        }
    }

    if (argc < 2){
        fprintf(stderr, "Uso: %s <nfa.csv> [salida]\n", argv[0]);
        fprintf(stderr, "Probar: '%s --help' para más información.\n", argv[0]);
        return 1;
    }

    const char *csv = argv[1];
    const char *basename = (argc>=3 ? argv[2] : "nfa");

    memset(deltaN, 0, sizeof(deltaN));
    memset(epsN,   0, sizeof(epsN));

    FILE *fp = fopen(csv, "r");
    if(!fp) die("No pude abrir el CSV.");

    enum { NONE, IN_STATES, IN_TRANS } sec = NONE;
    char line[MAX_LINE];
    bool header_skipped = false;

    while (fgets(line, sizeof(line), fp)){
        trim_inplace(line);
        if(line[0]=='\0') continue;
        if(line[0]=='#'){
            if (ieq(line,"#states")) { sec=IN_STATES; header_skipped=false; }
            else if (ieq(line,"#transitions")) { sec=IN_TRANS; header_skipped=false; }
            continue;
        }
        if (sec==NONE) continue;
        if (!header_skipped){ header_skipped=true; continue; } // saltear encabezado

        if (sec==IN_STATES){
            // state,isStart,isFinal
            char t0[MAX_NAME], t1[MAX_NAME], t2[MAX_NAME], dummy[MAX_NAME];
            csv_split5(line,t0,t1,t2,dummy,dummy);
            if(!t0[0]) continue;
            int idx = add_state(t0);
            if (parse_bool(t1)){
                if (start_idx!=-1 && start_idx!=idx) die("Hay más de un estado inicial.");
                start_idx = idx;
            }
            if (parse_bool(t2)) states[idx].is_final = true;
        } else if (sec==IN_TRANS){
            // from,symbol,to   (to: puede ser q1|q2|q3)
            char t0[MAX_NAME], t1[MAX_NAME], t2[MAX_NAME], dummy[MAX_NAME];
            csv_split5(line,t0,t1,t2,dummy,dummy);
            if(!t0[0]) continue;
            int q_from = add_state(t0);
            if (!t1[0]) die("Transición sin símbolo.");
            if (!t2[0]) die("Transición sin destino(s).");
            add_edge_multi_to(q_from, t1, t2);
        }
    }
    fclose(fp);

    if (start_idx<0) die("No definiste estado inicial en #states.");
    if (n_states==0) die("No hay estados.");
    // En AFND no exigimos δ total ni única.

    write_dot(basename);
    try_graphviz(basename);
    return 0;
}


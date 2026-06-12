// Reads a DFA from a CSV with #states and #transitions sections,
// generates a .dot and, if Graphviz is available, also a .png
// gcc -O2 dfa2dot.c -o dfa2dot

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

static char  symbols[MAX_SYMBOLS][MAX_NAME];
static int   n_symbols = 0;

// delta[i_state][i_symbol] = i_state_dest (>=0) ; -1 if undefined
static int delta[MAX_STATES][MAX_SYMBOLS];

// ---- Implicit SINK ----
static int  sink_idx = -1;
static const char *SINK_NAME = "sink";

static void die(const char *msg){
    fprintf(stderr, "ERROR: %s\n", msg);
    exit(1);
}

static void print_help(const char *prog){
    fprintf(stdout,
            "dfa2dot — Generates a .dot (and .png if Graphviz is available) from a DFA in CSV\n\n"
            "USAGE:\n"
            "  %s <dfa.csv> [output]\n"
            "  %s --help | -h\n\n"
            "CSV (minimum):\n"
            "  #states                (first line after section header is ignored)\n"
            "  state,isStart,isFinal\n"
            "  q0,yes,no\n"
            "  q1,no,yes\n"
            "  \n"
            "  #transitions           (first line after section header is ignored)\n"
            "  from,symbol,to\n"
            "  q0,a,q1\n"
            "  q1,b,q0\n\n"
            "Implicit SINK:\n"
            "  You can send a transition to a sink by leaving 'to' empty or using tokens\n"
            "  like: ∅, -, _, sink, dead, null, phi. The program creates a 'sink' state\n"
            "  with a self-loop for every symbol and completes missing δ transitions to sink.\n",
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
    if (n_states>=MAX_STATES) die("Too many states.");
    strncpy(states[n_states].name, name, MAX_NAME-1);
    states[n_states].name[MAX_NAME-1] = '\0';
    states[n_states].is_final = false;
    for (int s=0;s<MAX_SYMBOLS;s++) delta[n_states][s] = -1;
    return n_states++;
}

static int find_symbol(const char *sym){
    for (int i=0;i<n_symbols;i++) if (strcmp(symbols[i], sym)==0) return i;
    return -1;
}
static int add_symbol(const char *sym){
    int i = find_symbol(sym);
    if (i>=0) return i;
    if (n_symbols>=MAX_SYMBOLS) die("Too many symbols.");
    strncpy(symbols[n_symbols], sym, MAX_NAME-1);
    symbols[n_symbols][MAX_NAME-1] = '\0';
    for (int q=0;q<MAX_STATES;q++) delta[q][n_symbols] = -1;
    // if sink already exists, add auto-loop for the new symbol
    if (sink_idx!=-1) delta[sink_idx][n_symbols] = sink_idx;
    return n_symbols++;
}

static bool parse_bool(const char *t){
    return ieq(t,"true") || ieq(t,"1") || ieq(t,"yes") || ieq(t,"y");
}

static bool is_sink_token(const char *t){
    char tmp[MAX_NAME];
    strncpy(tmp, t ? t : "", MAX_NAME-1); tmp[MAX_NAME-1] = '\0';
    trim_inplace(tmp);
    return tmp[0]=='\0' || ieq(tmp,"sink") || ieq(tmp,"dead") || ieq(tmp,"null")
    || ieq(tmp,"phi") || strcmp(tmp,"∅")==0 || strcmp(tmp,"-")==0 || strcmp(tmp,"_")==0;
}

static void ensure_sink(void){
    if (sink_idx!=-1) return;
    sink_idx = add_state(SINK_NAME);
    // self-loops for existing symbols
    for (int s=0; s<n_symbols; s++) delta[sink_idx][s] = sink_idx;
}

static void csv_split5(char *line, char *t0, char *t1, char *t2, char *t3, char *t4){
    char *p = line;
    char *tok;
    int k = 0;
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

static void write_dot(const char *basename){
    char path[1024];
    snprintf(path, sizeof(path), "%s.dot", basename);
    FILE *f = fopen(path, "w");
    if(!f) die("Could not open .dot file for writing.");

    fprintf(f, "digraph %s {\n", basename);
    fprintf(f, "  rankdir=LR;\n  node [shape=circle];\n");

    bool anyF = false;
    for (int i=0;i<n_states;i++) if(states[i].is_final){ anyF = true; break; }
    if (anyF){
        fprintf(f, "  node [shape=doublecircle]; ");
        for (int i=0;i<n_states;i++) if(states[i].is_final)
            fprintf(f, "\"%s\" ", states[i].name);
        fprintf(f, ";\n  node [shape=circle];\n");
    }

    if (start_idx<0) die("Missing initial state.");
    fprintf(f, "  __start [shape=point];\n");
    fprintf(f, "  __start -> \"%s\";\n", states[start_idx].name);

    for (int i=0;i<n_states;i++){
        for (int j=0;j<n_states;j++){
            char label[4096]; label[0]='\0';
            for (int s=0;s<n_symbols;s++){
                if (delta[i][s]==j){
                    if (label[0]) strncat(label, ",", sizeof(label)-strlen(label)-1);
                    strncat(label, symbols[s], sizeof(label)-strlen(label)-1);
                }
            }
            if (label[0]){
                fprintf(f, "  \"%s\" -> \"%s\" [label=\"%s\"];\n",
                        states[i].name, states[j].name, label);
            }
        }
    }

    fprintf(f, "}\n");
    fclose(f);
    fprintf(stderr, "Generated %s\n", path);
}

static void try_graphviz(const char *basename){
    char cmd[2048];
    snprintf(cmd, sizeof(cmd), "dot -Tpng %s.dot -o %s.png", basename, basename);
    int r = system(cmd);
    if (r==0){
        fprintf(stderr, "Generated %s.png\n", basename);
    } else {
        fprintf(stderr, "Graphviz (dot) not found or failed. The .dot file was kept.\n");
    }
}

int main(int argc, char **argv){
    for (int i=1; i<argc; i++){
        if (strcmp(argv[i], "--help")==0 || strcmp(argv[i], "-h")==0){
            print_help(argv[0]);
            return 0;
        }
    }

    if (argc<2){
        fprintf(stderr, "Usage: %s <dfa.csv> [output]\n", argv[0]);
        fprintf(stderr, "Ex:    %s dfa.csv ex1\n", argv[0]);
        fprintf(stderr, "Help:  %s --help\n", argv[0]);
        return 1;
    }
    const char *csv = argv[1];
    const char *basename = (argc>=3 ? argv[2] : "dfa");

    for (int i=0;i<MAX_STATES;i++)
        for (int j=0;j<MAX_SYMBOLS;j++)
            delta[i][j] = -1;

    FILE *fp = fopen(csv, "r");
    if(!fp) die("Could not open CSV file.");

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
        if (!header_skipped){ header_skipped=true; continue; }

        if (sec==IN_STATES){
            // state,isStart,isFinal
            char t0[MAX_NAME], t1[MAX_NAME], t2[MAX_NAME], dummy[MAX_NAME];
            dummy[0]='\0';
            csv_split5(line,t0,t1,t2,dummy,dummy);
            if(t0[0]=='\0') continue;
            int idx = add_state(t0);
            if (parse_bool(t1)){
                if (start_idx!=-1 && start_idx!=idx)
                    die("More than one initial state defined.");
                start_idx = idx;
            }
            if (parse_bool(t2)) states[idx].is_final = true;
        } else if (sec==IN_TRANS){
            // from,symbol,to
            char t0[MAX_NAME], t1[MAX_NAME], t2[MAX_NAME], dummy[MAX_NAME];
            dummy[0]='\0';
            csv_split5(line,t0,t1,t2,dummy,dummy);
            if(t0[0]=='\0') continue;
            int q_from = add_state(t0);
            int sym = add_symbol(t1);
            int q_to  = -1;

            if (is_sink_token(t2)){
                ensure_sink();
                q_to = sink_idx;
            } else {
                q_to = add_state(t2);
            }

            if (delta[q_from][sym]!=-1){
                fprintf(stderr, "WARNING: overwriting δ(%s,%s).\n", t0,t1);
            }
            delta[q_from][sym] = q_to;
        }
    }
    fclose(fp);

    if (start_idx<0) die("No initial state defined in #states.");
    if (n_states==0) die("No states found.");
    if (n_symbols==0) die("No symbols found (empty transitions).");

    // Complete δ: if sink exists, route all missing transitions to sink (no warning).
    // If no sink, report incomplete δ as before.
    if (sink_idx!=-1){
        for (int q=0;q<n_states;q++)
            for (int s=0;s<n_symbols;s++)
                if (delta[q][s]==-1) delta[q][s] = sink_idx;
    } else {
        for (int q=0;q<n_states;q++)
            for (int s=0;s<n_symbols;s++)
                if (delta[q][s]==-1)
                    fprintf(stderr, "WARNING: incomplete δ at (%s,%s).\n", states[q].name, symbols[s]);
    }

    write_dot(basename);
    try_graphviz(basename);
    return 0;
}

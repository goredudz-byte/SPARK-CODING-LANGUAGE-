// Keep classic parsing and flags intact unless the first option selects native.
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
int spc_classic_main(int, char **);

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "--version")) {
        puts("SPC dual driver 0.2 | SGCC 0.12.1 native backend");
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--native")) {
        char path[PATH_MAX];
        ssize_t n = readlink("/proc/self/exe", path, sizeof(path)-1);
        if (n < 0 || n >= (ssize_t)sizeof(path)-1) {
            fputs("spc: cannot locate native tools beside executable\n", stderr);
            return 2;
        }
        path[n] = 0;
        char *tail = strrchr(path,'/');
        if (!tail || sizeof(path)-(size_t)(tail-path) < sizeof("/sgcc")) return 2;
        strcpy(tail,"/sgcc");
        argv[1] = path;
        execv(path, argv+1);
        perror(path);
        return 2;
    }
    if (argc > 1 && (!strcmp(argv[1],"--help") || !strcmp(argv[1],"-h"))) {
        puts("SPC dual driver | spc --native [run|check|-S|-c|--ir] FILE.sp [--tiny] [options]");
        puts("Use spc --native --help for SGCC options. Classic SPC options follow.");
    }
    return spc_classic_main(argc,argv);
}

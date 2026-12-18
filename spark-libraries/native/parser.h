#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#include <limits.h>
#include <stdio.h>
#include "lis.h"
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <setjmp.h>
#include <stdbool.h>
#include <errno.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif
#ifndef _WIN32
#include <sys/wait.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif
#ifdef _WIN32
#include <io.h>
#define ISATTY(fd) _isatty(fd)
#define PATH_SEP '\\'
#define EXE_SUFFIX ".exe"
#define NULL_DEV "nul"
#else
#include <unistd.h>
#define ISATTY(fd) isatty(fd)
#define PATH_SEP '/'
#define EXE_SUFFIX ""
#define NULL_DEV "/dev/null"
#endif

#define VERSION    "0.11-systems-sgr3"
#define MAX_ERRORS 100
#define MAX_PARAMS 12
#define MAX_FIELDS 24

/* =============================================================================
 *  0. TINY HELPERS
 * ============================================================================= */

static void die(const char *msg) { fprintf(stderr, "spc: %s\n", msg); exit(2); }
static void *xmalloc(size_t n) { void *p = malloc(n ? n : 1); if (!p) die("out of memory"); return p; }
static void *xrealloc(void *p, size_t n) { p = realloc(p, n ? n : 1); if (!p) die("out of memory"); return p; }
static char *xstrndup(const char *s, size_t n) { char *r = xmalloc(n + 1); memcpy(r, s, n); r[n] = 0; return r; }
static char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }

/* A growing string for tokens, names and diagnostics. */
typedef struct { char *s; int len, cap; } Buf;
#define BS(b) ((b).s ? (b).s : "")          /* the text inside a Buf ("" if empty) */

static void buf_reserve(Buf *b, int extra) {
    if (extra < 0 || b->len >= INT_MAX - extra) die("buffer size overflow");
    if (b->len + extra + 1 > b->cap) {
        int need = b->len + extra + 1;
        b->cap = need > INT_MAX / 2 ? need : need * 2;
        if (b->cap < 64) b->cap = 64;
        b->s = xrealloc(b->s, b->cap);
    }
}
static void buf_add(Buf *b, const char *s) {
    int n = (int)strlen(s);
    buf_reserve(b, n);
    memcpy(b->s + b->len, s, n + 1);
    b->len += n;
}
static void buf_vprintf(Buf *b, const char *fmt, va_list ap) {
    va_list ap2; va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap2);
    va_end(ap2);
    buf_reserve(b, n);
    vsnprintf(b->s + b->len, n + 1, fmt, ap);
    b->len += n;
}
static void buf_printf(Buf *b, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); buf_vprintf(b, fmt, ap); va_end(ap);
}

/* "Did you mean ...?" support: how different are two words? */
static int edit_distance(const char *a, const char *b) {
    int la = (int)strlen(a), lb = (int)strlen(b);
    if (la > 40 || lb > 40) return 99;
    int d[41][41];
    for (int i = 0; i <= la; i++) d[i][0] = i;
    for (int j = 0; j <= lb; j++) d[0][j] = j;
    for (int i = 1; i <= la; i++)
        for (int j = 1; j <= lb; j++) {
            int c = tolower((unsigned char)a[i-1]) != tolower((unsigned char)b[j-1]);
            int m = d[i-1][j] + 1;
            if (d[i][j-1] + 1 < m) m = d[i][j-1] + 1;
            if (d[i-1][j-1] + c < m) m = d[i-1][j-1] + c;
            d[i][j] = m;
        }
    return d[la][lb];
}
static const char *closest(const char *name, const char **cands, int n) {
    int L = (int)strlen(name);
    if (L < 2) return NULL;
    int lim = L <= 3 ? 1 : (L <= 7 ? 2 : 3);
    const char *best = NULL; int bd = 99;
    for (int i = 0; i < n; i++) {
        if (!strcmp(name, cands[i])) continue;
        int dd = edit_distance(name, cands[i]);
        if (dd < bd) { bd = dd; best = cands[i]; }
    }
    return (best && bd <= lim && bd < L) ? best : NULL;
}

/* =============================================================================
 *  1. SOURCE FILES, TOKENS AND THE ERROR REPORTER
 * ============================================================================= */

typedef struct { char *path; char *text; } Source;
static Source srcs[64];
static int nsrcs = 0;
static int use_color = 0;

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = xmalloc(n + 1);
    size_t got = fread(b, 1, n, f); fclose(f);
    /* drop '\r' (Windows line endings) and a UTF-8 byte-order mark */
    char *w = b; size_t i = 0;
    if (got >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) i = 3;
    for (; i < got; i++) if (b[i] != '\r') *w++ = b[i];
    *w = 0;
    return b;
}

enum {
    T_EOF, T_NEWLINE, T_INDENT, T_DEDENT, T_IDENT, T_INT, T_FLOAT, T_STRING, T_IMPORT,
    /* keywords (must stay in this order: T_LET .. T_NOT) */
    T_LET, T_MUT, T_CONST, T_FN, T_IF, T_ELSE, T_FOR, T_IN, T_LOOP, T_RETURN, T_BREAK,
    T_CONTINUE, T_PRINT, T_STRUCT, T_TRUE, T_FALSE, T_AND, T_OR, T_NOT,
    T_LPAREN, T_RPAREN, T_LBRACE, T_RBRACE, T_COMMA, T_COLON, T_DOT, T_DOTDOT, T_ARROW, T_FATARROW,
    T_ASSIGN, T_EQ, T_NE, T_LT, T_LE, T_GT, T_GE, T_PLUS, T_MINUS, T_STAR, T_SLASH, T_PERCENT,
    T_PLUSEQ, T_MINUSEQ, T_STAREQ, T_SLASHEQ,
    T_LSQ, T_RSQ, T_NTOK
};
static const char *tk_name[T_NTOK] = {
    "EOF", "NEWLINE", "INDENT", "DEDENT", "IDENT", "INT", "FLOAT", "STRING", "$import",
    "let", "mut", "const", "fn", "if", "else", "for", "in", "loop", "return", "break",
    "continue", "print", "struct", "true", "false", "and", "or", "not",
    "(", ")", "{", "}", ",", ":", ".", "..", "->", "=>",
    "=", "==", "!=", "<", "<=", ">", ">=", "+", "-", "*", "/", "%",
    "+=", "-=", "*=", "/=", "[", "]"
};

typedef struct {
    int kind;
    int file, line, col, len;   /* where it is (for error messages) */
    long long ival;             /* value of an INT */
    char *sval;                 /* text of IDENT / STRING / INT / FLOAT */
} Token;

/* ---- the error reporter: every message in the compiler goes through here ---- */

static FILE *audit_log = NULL;
static int audit_byte_corrections = 0; /* logging only: no byte repair is performed */
static int audit_compilation_succeeded = 0;
static char audit_path[1200];
static void audit(const char *fmt, ...) {
    if (!audit_log) return;
    va_list ap; va_start(ap, fmt); vfprintf(audit_log, fmt, ap); va_end(ap);
    fputc('\n', audit_log);
}
static void audit_finish(void) {
    if (!audit_log) return;
    audit("[BYTE CORRECTIONS] Recorded corrections: %d (SPC does not perform automatic byte repair)", audit_byte_corrections);
    audit("[SUMMARY] Compilation: %s", audit_compilation_succeeded ? "SUCCESS" : "INCOMPLETE OR FAILED");
    fflush(audit_log); fclose(audit_log); audit_log = NULL;
    printf("\n===== Sparks --L audit: %s =====\n", audit_path);
    FILE *f = fopen(audit_path, "rb");
    if (!f) return;
    char b[4096]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) != 0) fwrite(b, 1, n, stdout);
    fclose(f);
    puts("===== End of audit =====");
}
static int n_errors = 0, n_warnings = 0;
static char *reported[512];
static int nreported = 0;

static void diag(int warn, const Token *t, const char *help, const char *fmt, va_list ap) {
    char msg[600];
    vsnprintf(msg, sizeof msg, fmt, ap);
    audit("[%s] %s (%s:%d:%d)", warn ? "WARNING" : "ERROR", msg, t ? srcs[t->file].path : "compiler", t ? t->line : 0, t ? t->col : 0);
    char key[760];                       /* don't print the same message twice */
    snprintf(key, sizeof key, "%d|%d|%d|%d|%s", warn, t ? t->file : -1, t ? t->line : 0, t ? t->col : 0, msg);
    for (int i = 0; i < nreported; i++) if (!strcmp(reported[i], key)) return;
    if (nreported < 512) reported[nreported++] = xstrdup(key);

    const char *k = use_color ? (warn ? "\033[1;33m" : "\033[1;31m") : "";
    const char *b = use_color ? "\033[1m" : "";
    const char *c = use_color ? "\033[1;36m" : "";
    const char *r = use_color ? "\033[0m" : "";
    fprintf(stderr, "%s%s%s: %s%s%s\n", k, warn ? "warning" : "error", r, b, msg, r);
    if (t) {
        Source *s = &srcs[t->file];
        fprintf(stderr, "  %s-->%s %s:%d:%d\n", c, r, s->path, t->line, t->col);
        const char *p = s->text; int ln = 1;
        while (ln < t->line && *p) { if (*p++ == '\n') ln++; }
        const char *e = p; while (*e && *e != '\n') e++;
        fprintf(stderr, "      %s|%s\n%5d %s|%s %.*s\n      %s|%s ", c, r, t->line, c, r, (int)(e - p), p, c, r);
        for (int i = 1; i < t->col && p + i - 1 < e; i++) fputc(p[i-1] == '\t' ? '\t' : ' ', stderr);
        int room = (int)(e - p) - (t->col - 1); if (room < 1) room = 1;
        int len = t->len < room ? t->len : room; if (len < 1) len = 1;
        fputs(k, stderr); for (int i = 0; i < len; i++) fputc('^', stderr); fputs(r, stderr);
        fputc('\n', stderr);
    }
    if (help) fprintf(stderr, "      %s= help:%s %s\n", c, r, help);
    fputc('\n', stderr);
    if (warn) n_warnings++;
    else if (++n_errors >= MAX_ERRORS) {
        fprintf(stderr, "Too many errors - stopping here. Fix the first ones and try again.\n");
        exit(1);
    }
}
static void error_at(const Token *t, const char *help, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); diag(0, t, help, fmt, ap); va_end(ap);
}
static void warn_at(const Token *t, const char *help, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); diag(1, t, help, fmt, ap); va_end(ap);
}

/* =============================================================================
 *  2. THE LEXER   (characters -> tokens)
 *
 *  Besides words and symbols, the lexer looks at the INDENTATION of every line.
 *  When a line is indented more than the one before, it emits an INDENT token;
 *  when less, one DEDENT token per block that ended. That is how Sparks knows
 *  where blocks start and stop, without any { } characters.
 * ============================================================================= */

typedef struct { Token *v; int n, cap; } Toks;
static void tpush(Toks *t, Token k) {
    if (t->n == t->cap) { t->cap = t->cap ? t->cap * 2 : 256; t->v = xrealloc(t->v, t->cap * sizeof(Token)); }
    t->v[t->n++] = k;
}
static Token mk(int kind, int file, int line, int col, int len) {
    Token t; memset(&t, 0, sizeof t);
    t.kind = kind; t.file = file; t.line = line; t.col = col; t.len = len;
    return t;
}

static void lex(int file, Toks *out) {
    const char *s = srcs[file].text;
    int i = 0, line = 1, ls = 0;       /* i = position, ls = where this line starts */
    int depth = 0;                     /* how many ( or { are open: newlines are ignored inside */
    int at_start = 1;                  /* are we at the start of a line? */
    int ind[128], nind = 1; ind[0] = 0;/* stack of indentation widths */
    int last_end = 1;                  /* column just after the last token (for NEWLINE position) */

    for (;;) {
        /* ---- start of a line: measure the indentation ---- */
        if (at_start && depth == 0) {
            int j = i, col = 0, tab_seen = 0;
            while (s[j] == ' ' || s[j] == '\t') {
                if (s[j] == '\t') {
                    if (!tab_seen) {
                        Token tt = mk(T_INDENT, file, line, j - ls + 1, 1);
                        error_at(&tt, "use spaces (4 per level) to indent your code", "tabs are not allowed in Sparks code");
                        tab_seen = 1;
                    }
                    col += 4;
                } else col++;
                j++;
            }
            if (s[j] == '\n' || s[j] == '\0' || (s[j] == '/' && s[j+1] == '/')) {   /* blank or comment-only line */
                while (s[j] && s[j] != '\n') j++;
                if (!s[j]) { i = j; break; }
                i = j + 1; line++; ls = i;
                continue;
            }
            i = j;
            Token t = mk(T_INDENT, file, line, i - ls + 1, 1);
            if (col > ind[nind-1]) {
                if (nind >= 127) die("code is nested too deeply");
                ind[nind++] = col;
                tpush(out, t);
            } else if (col < ind[nind-1]) {
                t.kind = T_DEDENT;
                while (nind > 1 && col < ind[nind-1]) { nind--; tpush(out, t); }
                if (col != ind[nind-1])
                    error_at(&t, "line this up with an earlier line of the same block",
                             "this line's indentation doesn't match any block above it");
            }
            at_start = 0; last_end = 1;
        }

        char c = s[i];
        if (c == '\0') break;
        if (c == '\n') {
            i++;
            if (depth == 0) { tpush(out, mk(T_NEWLINE, file, line, last_end, 1)); at_start = 1; }
            line++; ls = i;
            continue;
        }
        if (c == ' ' || c == '\t') { i++; continue; }
        if (c == '/' && s[i+1] == '/') { while (s[i] && s[i] != '\n') i++; continue; }   /* comment */

        int col = i - ls + 1;
        Token t = mk(T_EOF, file, line, col, 1);

        /* ---- numbers ---- */
        if (isdigit((unsigned char)c)) {
            int j = i;
            while (isdigit((unsigned char)s[j])) j++;
            int isf = 0;
            if (s[j] == '.' && isdigit((unsigned char)s[j+1])) {       /* 0..10 must NOT become the float "0." */
                isf = 1; j++;
                while (isdigit((unsigned char)s[j])) j++;
            }
            if (isalpha((unsigned char)s[j]) || s[j] == '_') {
                int k = j; while (isalnum((unsigned char)s[k]) || s[k] == '_') k++;
                t.len = k - i;
                error_at(&t, "names can't start with a digit, and numbers can't contain letters", "`%.*s` is not a valid number or name", k - i, s + i);
                i = k; continue;
            }
            t.len = j - i; t.sval = xstrndup(s + i, j - i);
            if (isf) t.kind = T_FLOAT;
            else {
                t.kind = T_INT;
                errno = 0;
                long long v = strtoll(t.sval, NULL, 10);
                if (errno == ERANGE) { error_at(&t, "literal exceeds signed 64-bit range", "this number is too big"); v = 0; }
                t.ival = v;
            }
            tpush(out, t); i = j; last_end = col + t.len;
            continue;
        }

        /* ---- words: names and keywords ---- */
        if (isalpha((unsigned char)c) || c == '_') {
            int j = i;
            while (isalnum((unsigned char)s[j]) || s[j] == '_') j++;
            t.len = j - i; t.sval = xstrndup(s + i, t.len); t.kind = T_IDENT;
            for (int k = T_LET; k <= T_NOT; k++) if (!strcmp(t.sval, tk_name[k])) { t.kind = k; break; }
            if (!strcmp(t.sval, "da") && (s[j] == '?' || s[j] == '!' || s[j] == '@')) {
                char op = s[j++];
                t.sval = xstrdup(op == '?' ? "da_check" : op == '!' ? "da_delete" : "da_incoming");
                t.len = j - i;
            }
            tpush(out, t); i = j; last_end = col + t.len;
            continue;
        }

        /* ---- $import ---- */
        if (c == '$') {
            int j = i + 1;
            while (isalpha((unsigned char)s[j])) j++;
            t.len = j - i;
            if (j - i == 7 && !strncmp(s + i, "$import", 7)) { t.kind = T_IMPORT; tpush(out, t); last_end = col + t.len; }
            else error_at(&t, "the only directive is $import", "I don't know the directive `%.*s`", j - i, s + i);
            i = j; continue;
        }

        /* ---- text in "quotes" ---- */
        if (c == '"') {
            Buf sb = {0};
            int j = i + 1, ok = 0;
            while (s[j] && s[j] != '\n') {
                if (s[j] == '"') { ok = 1; break; }
                if (s[j] == '\\') {
                    char e = s[j+1]; int ch = -1;
                    if (!e || e == '\n') break;
                    switch (e) {
                        case 'n': ch = '\n'; break;  case 't': ch = '\t'; break;
                        case '\\': ch = '\\'; break; case '"': ch = '"'; break;
                        case 'e': ch = 27; break;
                    }
                    if (ch < 0) {
                        Token et = mk(T_STRING, file, line, j - ls + 1, 2);
                        error_at(&et, "valid escapes: \\n (new line)  \\t (tab)  \\\" (quote)  \\\\ (backslash)  \\e (terminal escape)",
                                 "unknown escape `\\%c` in this text", e);
                        ch = '?';
                    }
                    char tmp[2] = { (char)ch, 0 }; buf_add(&sb, tmp); j += 2; continue;
                }
                char tmp[2] = { s[j], 0 }; buf_add(&sb, tmp); j++;
            }
            if (!ok) {
                t.len = j - i;
                error_at(&t, "end the text with another \" on the same line", "this text never ends (the closing quote is missing)");
            } else j++;
            t.kind = T_STRING; t.len = j - i; t.sval = sb.s ? sb.s : xstrdup("");
            tpush(out, t); i = j; last_end = col + t.len;
            continue;
        }

        /* ---- symbols ---- */
        int k = T_EOF, len = 1; char d = s[i+1];
        switch (c) {
#ifdef SGCC_NATIVE
            case '[': k=T_LSQ;depth++;break;
            case ']': k=T_RSQ;if(depth>0)depth--;break;
#endif
            case '(': k = T_LPAREN; depth++; break;
            case ')': k = T_RPAREN; if (depth > 0) depth--; break;
            case '{': k = T_LBRACE; depth++; break;
            case '}': k = T_RBRACE; if (depth > 0) depth--; break;
            case ',': k = T_COMMA; break;
            case ':': k = T_COLON; break;
            case '.': if (d == '.') { k = T_DOTDOT; len = 2; } else k = T_DOT; break;
            case '-': if (d == '>') { k = T_ARROW; len = 2; } else if (d == '=') { k = T_MINUSEQ; len = 2; } else k = T_MINUS; break;
            case '=': if (d == '=') { k = T_EQ; len = 2; } else if (d == '>') { k = T_FATARROW; len = 2; } else k = T_ASSIGN; break;
            case '!': if (d == '=') { k = T_NE; len = 2; } else k = T_NOT; break;
            case '<': if (d == '=') { k = T_LE; len = 2; } else k = T_LT; break;
            case '>': if (d == '=') { k = T_GE; len = 2; } else k = T_GT; break;
            case '+': if (d == '=') { k = T_PLUSEQ; len = 2; } else k = T_PLUS; break;
            case '*': if (d == '=') { k = T_STAREQ; len = 2; } else k = T_STAR; break;
            case '/': if (d == '=') { k = T_SLASHEQ; len = 2; } else k = T_SLASH; break;
            case '%': k = T_PERCENT; break;
            case '&': if (d == '&') { k = T_AND; len = 2; } break;
            case '|': if (d == '|') { k = T_OR; len = 2; } break;
        }
        if (k == T_EOF) {
            if (c == ';') error_at(&t, "just press Enter instead - every line is one statement", "Sparks doesn't use `;`");
            else if (c == '[' || c == ']') error_at(&t, NULL, "square brackets (lists) are not part of Sparks yet");
            else if (c == '&') error_at(&t, "write `and` (or &&) to mean \"both\"", "a single `&` isn't used in Sparks");
            else if (c == '|') error_at(&t, "write `or` (or ||) to mean \"either\"", "a single `|` isn't used in Sparks");
            else if (c == '\'') error_at(&t, "text goes in double quotes, like \"hello\"", "single quotes aren't used in Sparks");
            else error_at(&t, NULL, "I don't understand the character `%c`", c);
            i++; continue;
        }
        t.kind = k; t.len = len; tpush(out, t);
        i += len; last_end = col + len;
    }

    /* ---- end of file: close the last line and any blocks still open ---- */
    if (!at_start && depth == 0) tpush(out, mk(T_NEWLINE, file, line, last_end, 1));
    for (; nind > 1; nind--) tpush(out, mk(T_DEDENT, file, line, 1, 1));
    tpush(out, mk(T_EOF, file, line, last_end, 1));
}

/* =============================================================================
 *  3. THE SYNTAX TREE (AST)
 * ============================================================================= */

enum {
    N_PROGRAM, N_IMPORT, N_FN, N_STRUCT, N_PARAM, N_BLOCK,
    N_LET, N_ASSIGN, N_EXPRSTMT, N_PRINT, N_IF, N_LOOP, N_FOR, N_RETURN, N_BREAK, N_CONTINUE,
    N_INT, N_FLOAT, N_STR, N_BOOL, N_IDENT, N_UNARY, N_BINARY, N_CALL, N_FIELD, N_STRUCTLIT, N_FIELDINIT,
    N_GFX, N_SPASM, N_RELEASE,
    N_ARRAY, N_INDEX, N_NKINDS
};
static const char *nk_name[N_NKINDS] = {
    "Program", "Import", "Fn", "Struct", "Param", "Block",
    "Let", "Assign", "ExprStmt", "Print", "If", "Loop", "For", "Return", "Break", "Continue",
    "Int", "Float", "Str", "Bool", "Ident", "Unary", "Binary", "Call", "Field", "StructLit", "FieldInit", "Gfx", "Spasm", "Release", "Array", "Index"
};

typedef struct Node Node;
struct Node {
    int kind;
    Token tok;                 /* where this node is in the source */
    char *name;                /* names, text values */
    long long ival;            /* ints and bools */
    int op;                    /* operator token kind */
    int flag;                  /* N_LET: 0 let / 1 mut / 2 const.  N_EXPRSTMT: 1 = last line of a function */
    Node *a, *b, *c;           /* children, meaning depends on kind */
    Node **list; int n, cap;   /* list of children (statements, arguments, fields...) */
    char *tname; Token ttok;   /* a written-out type, like  x: f32  */
};

static Node *node(int kind, const Token *t) {
    Node *n = xmalloc(sizeof *n);
    memset(n, 0, sizeof *n);
    n->kind = kind;
    if (t) n->tok = *t;
    return n;
}
static void push(Node *p, Node *c) {
    if (p->n == p->cap) { p->cap = p->cap ? p->cap * 2 : 4; p->list = xrealloc(p->list, p->cap * sizeof(Node *)); }
    p->list[p->n++] = c;
}

static void dump_node(Node *n, int d) {
    if (!n) return;
    printf("%*s%s", d * 2, "", nk_name[n->kind]);
    if (n->kind == N_STR) printf(" \"%s\"", n->name);
    else if (n->name) printf(" %s", n->name);
    if (n->kind == N_INT || n->kind == N_BOOL) printf(" %lld", n->ival);
    if (n->kind == N_FLOAT) printf(" %s", n->tok.sval);
    if (n->kind == N_UNARY || n->kind == N_BINARY || n->kind == N_ASSIGN) printf(" '%s'", tk_name[n->op]);
    if (n->kind == N_LET) printf(" (%s)", n->flag == 0 ? "let" : n->flag == 1 ? "mut" : "const");
    if (n->tname) printf(" : %s", n->tname);
    printf("\n");
    dump_node(n->a, d + 1); dump_node(n->b, d + 1); dump_node(n->c, d + 1);
    for (int i = 0; i < n->n; i++) dump_node(n->list[i], d + 1);
}

/* =============================================================================
 *  4. THE PARSER   (tokens -> syntax tree)
 *
 *  Recursive descent: one C function per grammar rule. When the parser finds
 *  something that doesn't fit the grammar, it reports a SYNTAX ERROR, skips the
 *  rest of the broken line (and its indented block) and keeps going, so you
 *  can see several mistakes in one run.
 * ============================================================================= */

static Toks *PT;                 /* the tokens being parsed */
static int ppos;                 /* index of the current token */
static jmp_buf *cur_jb;          /* where to jump after a syntax error */

static Token *cur(void) { return &PT->v[ppos]; }
static int at(int k) { return PT->v[ppos].kind == k; }
static Token *adv(void) { Token *t = &PT->v[ppos]; if (t->kind != T_EOF) ppos++; return t; }
static int accept(int k) { if (at(k)) { adv(); return 1; } return 0; }

static const char *describe(const Token *t) {      /* a token, in words */
    static char b[4][100]; static int k;
    char *r = b[k++ & 3];
    switch (t->kind) {
        case T_EOF:     return "the end of the file";
        case T_NEWLINE: return "the end of the line";
        case T_INDENT:  return "extra indentation";
        case T_DEDENT:  return "the end of the block";
        case T_IDENT:   snprintf(r, 100, "`%s`", t->sval); return r;
        case T_INT: case T_FLOAT: snprintf(r, 100, "the number `%s`", t->sval); return r;
        case T_STRING:  return "a piece of text";
        default:        snprintf(r, 100, "`%s`", tk_name[t->kind]); return r;
    }
}

#if defined(__GNUC__)
#define NORETURN __attribute__((noreturn))
#else
#define NORETURN
#endif
NORETURN static void perr(const Token *t, const char *help, const char *fmt, ...) {   /* report, then recover */
    va_list ap; va_start(ap, fmt); diag(0, t, help, fmt, ap); va_end(ap);
    if (cur_jb) longjmp(*cur_jb, 1);
    exit(1);
}

/* After an error: skip the rest of the broken line, and the block hanging off it. */
static void parser_sync(void) {
    while (!at(T_EOF) && !at(T_NEWLINE) && !at(T_DEDENT) && !at(T_INDENT)) adv();
    if (at(T_NEWLINE)) adv();
    if (at(T_INDENT)) {
        int d = 0;
        do {
            if (at(T_INDENT)) d++; else if (at(T_DEDENT)) d--;
            if (at(T_EOF)) break;
            adv();
        } while (d > 0);
    }
}

static void expect_eol(Node *first) {            /* a statement must end at the end of the line */
    if (at(T_NEWLINE)) { adv(); return; }
    if (at(T_EOF)) return;
    Token *t = cur();
    const char *help = NULL; char hb[200];
    if (first && first->kind == N_IDENT) {
        const char *kw[] = { "print", "let", "mut", "const", "return", "loop", "for", "if", "else", "break", "continue", "struct", "fn", "window", "color", "background", "draw", "show" };
        const char *s = closest(first->name, kw, 18);
        if (s) { snprintf(hb, sizeof hb, "did you mean `%s`? (`%s` is not a Sparks word)", s, first->name); help = hb; }
    }
    if (!help) switch (t->kind) {
        case T_ASSIGN: help = "to compare two values use `==`; a single `=` stores a value"; break;
        case T_LBRACE: case T_RBRACE: help = "Sparks doesn't use { } - group lines with indentation instead"; break;
        case T_RPAREN: help = "there is a `)` with no matching `(` before it"; break;
        case T_IDENT: case T_INT: case T_FLOAT: case T_STRING:
            help = "two values are side by side - did you forget an operator (like `+`) or a comma?"; break;
        default: help = "every statement goes on its own line"; break;
    }
    perr(t, help, "I didn't expect %s here - the line should have ended before it", describe(t));
}

static void expect_close(Token open, int kind, const char *expected) {
    if (at(kind)) { adv(); return; }
    Token *c = cur();
    if (c->kind == T_EOF || c->line != open.line)
        perr(&open, "add the matching closing bracket", "this `%s` is never closed", tk_name[open.kind]);
    perr(c, NULL, "expected %s here, but found %s", expected, describe(c));
}

/* ---------- expressions (lowest precedence first) ---------- */

static Node *parse_expr(void);
static Node *parse_statement(void);

static Node *binop(Node *l, const Token *op, Node *r) {
    Node *n = node(N_BINARY, op); n->op = op->kind; n->a = l; n->b = r; return n;
}

static Node *parse_primary(void) {
    Token *t = cur();
    switch (t->kind) {
    case T_LSQ:{
        Token open=*adv();
        Node *arr=node(N_ARRAY,&open);
        while(!at(T_RSQ)){
            push(arr,parse_expr());
            if(!accept(T_COMMA))break;
        }
        expect_close(open,T_RSQ,"a closing square bracket");
        return arr;
    }
    case T_INT:    { Node *n = node(N_INT, t); n->ival = t->ival; adv(); return n; }
    case T_FLOAT:  { Node *n = node(N_FLOAT, t); n->name = t->sval; adv(); return n; }
    case T_STRING: { Node *n = node(N_STR, t); n->name = t->sval; adv(); return n; }
    case T_TRUE: case T_FALSE: { Node *n = node(N_BOOL, t); n->ival = t->kind == T_TRUE; adv(); return n; }
    case T_LPAREN: {
        Token open = *adv();
        Node *e = parse_expr();
        expect_close(open, T_RPAREN, "`)`");
        return e;
    }
    case T_IDENT: {
        Token nm = *adv();
        if (at(T_LPAREN)) {                                   /* function call */
            Token open = *adv();
            Node *n = node(N_CALL, &nm); n->name = nm.sval;
            while (!at(T_RPAREN)) {
                push(n, parse_expr());
                if (!accept(T_COMMA)) break;
            }
            expect_close(open, T_RPAREN, "`,` or `)`");
            return n;
        }
        if (at(T_LBRACE) && isupper((unsigned char)nm.sval[0])) {   /* struct literal:  Name { x: 1, y: 2 } */
            Token open = *adv();
            Node *n = node(N_STRUCTLIT, &nm); n->name = nm.sval;
            while (!at(T_RBRACE)) {
                Token *ft = cur();
                if (!at(T_IDENT)) perr(ft, "fields are written like  x: 1.0", "expected a field name, but found %s", describe(ft));
                Node *fi = node(N_FIELDINIT, ft); fi->name = ft->sval; adv();
                if (!at(T_COLON)) perr(cur(), "fields are written like  x: 1.0", "expected `:` after the field name `%s`, but found %s", fi->name, describe(cur()));
                adv();
                fi->a = parse_expr();
                push(n, fi);
                if (!accept(T_COMMA)) break;
            }
            expect_close(open, T_RBRACE, "`,` or `}`");
            return n;
        }
        Node *n = node(N_IDENT, &nm); n->name = nm.sval;
        return n;
    }
    default: break;
    }
    const char *help = "a value is a number, some text, a name, or something in ( )";
    if (t->kind == T_NEWLINE) help = "the line ended too early - an operator like `+` needs a value on its right";
    else if (t->kind >= T_LET && t->kind <= T_NOT && t->kind != T_NOT) help = "that is a reserved word, it can't be used as a name or a value";
    else if (t->kind == T_RPAREN) help = "there is a `)` with no matching `(`";
    perr(t, help, "I expected a value here, but found %s", describe(t));
    return NULL;
}

static Node *parse_postfix(void) {
    Node *e = parse_primary();
    while (at(T_DOT) || at(T_LSQ)) {
        if(at(T_LSQ)){
            Token open=*adv();
            Node *idx=node(N_INDEX,&open);
            idx->a=e; idx->b=parse_expr();
            expect_close(open,T_RSQ,"a closing square bracket");
            e=idx;continue;
        }
        adv();
        Token *nm = cur();
        if (!at(T_IDENT)) perr(nm, "example: player.score", "expected a field name after `.`, but found %s", describe(nm));
        Node *n = node(N_FIELD, nm); n->name = nm->sval; n->a = e; adv();
        e = n;
    }
    return e;
}
static Node *parse_unary(void) {
    if (at(T_MINUS)) { Token op = *adv(); Node *n = node(N_UNARY, &op); n->op = T_MINUS; n->a = parse_unary(); return n; }
    return parse_postfix();
}
static Node *parse_mul(void) {
    Node *l = parse_unary();
    while (at(T_STAR) || at(T_SLASH) || at(T_PERCENT)) { Token op = *adv(); Node *r = parse_unary(); l = binop(l, &op, r); }
    return l;
}
static Node *parse_add(void) {
    Node *l = parse_mul();
    while (at(T_PLUS) || at(T_MINUS)) { Token op = *adv(); Node *r = parse_mul(); l = binop(l, &op, r); }
    return l;
}
static Node *parse_cmp(void) {
    Node *l = parse_add();
    while (at(T_EQ) || at(T_NE) || at(T_LT) || at(T_LE) || at(T_GT) || at(T_GE)) { Token op = *adv(); Node *r = parse_add(); l = binop(l, &op, r); }
    return l;
}
static Node *parse_not(void) {
    if (at(T_NOT)) { Token op = *adv(); Node *n = node(N_UNARY, &op); n->op = T_NOT; n->a = parse_not(); return n; }
    return parse_cmp();
}
static Node *parse_and(void) {
    Node *l = parse_not();
    while (at(T_AND)) { Token op = *adv(); Node *r = parse_not(); l = binop(l, &op, r); }
    return l;
}
static Node *parse_or(void) {
    Node *l = parse_and();
    while (at(T_OR)) { Token op = *adv(); Node *r = parse_and(); l = binop(l, &op, r); }
    return l;
}
static Node *parse_expr(void) { return parse_or(); }

static Node *parse_condition(void) {
    Node *e = parse_expr();
    if (at(T_ASSIGN)) perr(cur(), "to compare two values use `==`; a single `=` stores a value", "found `=` where a true/false question was expected");
    return e;
}

/* ---------- blocks and statements ---------- */

static Node *parse_block(const char *what) {          /* NEWLINE INDENT statements DEDENT */
    Node *blk = node(N_BLOCK, cur());
    if (!at(T_NEWLINE))
        perr(cur(), "put the body on the next line, indented by 4 spaces", "I didn't expect %s here - the body of %s goes on its own indented lines", describe(cur()), what);
    adv();
    if (!at(T_INDENT)) {
        error_at(cur(), "indent the lines that belong inside (4 spaces) so Sparks knows where the block starts",
                 "expected an indented block after %s", what);
        return blk;
    }
    adv();
    jmp_buf jb, *prev = cur_jb;
    cur_jb = &jb;
    while (!at(T_DEDENT) && !at(T_EOF)) {
        volatile int before = ppos;
        if (setjmp(jb) == 0) {
            Node *s = parse_statement();
            if (s) push(blk, s);
        } else {
            parser_sync();
            if (ppos == before) adv();
        }
    }
    cur_jb = prev;
    if (at(T_DEDENT)) adv();
    return blk;
}

static void parse_type_into(Node *n) {
    Token *t = cur();
    if (!at(T_IDENT)) perr(t, "types look like `int`, `f32`, `str`, `bool` or a struct name", "expected a type name, but found %s", describe(t));
    n->tname = t->sval; n->ttok = *t; adv();
}

static Node *parse_let(void) {
    Token kw = *adv();
    Node *n = node(N_LET, &kw);
    n->flag = kw.kind == T_LET ? 0 : kw.kind == T_MUT ? 1 : 2;
    Token *nm = cur();
    if (!at(T_IDENT)) {
        const char *h = (nm->kind >= T_LET && nm->kind <= T_NOT) ? "that is a reserved word - pick another name" : "example: let score = 0";
        perr(nm, h, "expected a name after `%s`, but found %s", kw.kind == T_LET ? "let" : kw.kind == T_MUT ? "mut" : "const", describe(nm));
    }
    n->name = nm->sval; n->tok = *nm; adv();
    if (accept(T_COLON)) parse_type_into(n);
    if (!at(T_ASSIGN)) perr(cur(), "give it a starting value, like  let score = 0", "expected `=` after the name `%s`, but found %s", n->name, describe(cur()));
    adv();
    n->a = parse_expr();
    expect_eol(NULL);
    return n;
}

static Node *parse_if(void) {
    Token kw = *adv();
    Node *n = node(N_IF, &kw);
    n->a = parse_condition();
    n->b = parse_block("the `if` line");
    if (at(T_ELSE)) {
        adv();
        if (at(T_IF)) n->c = parse_if();                 /* else if ...  */
        else n->c = parse_block("`else`");
    }
    return n;
}

static Node *parse_loop(void) {
    Token kw = *adv();
    Node *n = node(N_LOOP, &kw);
    if (!at(T_NEWLINE)) n->a = parse_condition();        /* plain `loop` runs forever (until `break`) */
    n->b = parse_block("the `loop` line");
    return n;
}

static Node *parse_for(void) {
    Token kw = *adv();
    Node *n = node(N_FOR, &kw);
    Token *v = cur();
    if (!at(T_IDENT)) perr(v, "example: for i in 0..10", "expected a name for the loop counter after `for`, but found %s", describe(v));
    n->name = v->sval; n->tok = *v; adv();
    if (!at(T_IN)) perr(cur(), "example: for i in 0..10", "expected `in` after `for %s`, but found %s", n->name, describe(cur()));
    adv();
    n->a = parse_expr();
    if (!at(T_DOTDOT)) perr(cur(), "a range looks like 0..10 (it counts 0 up to 9)", "expected `..` to make a range, but found %s", describe(cur()));
    adv();
    n->b = parse_expr();
    n->c = parse_block("the `for` line");
    return n;
}

static Node *parse_simple(void) {                        /* assignment, or an expression on its own */
    Node *e = parse_expr();
    if (at(T_ASSIGN) || at(T_PLUSEQ) || at(T_MINUSEQ) || at(T_STAREQ) || at(T_SLASHEQ)) {
        Token op = *adv();
        if (e->kind != N_IDENT && e->kind != N_FIELD && e->kind != N_INDEX)
            perr(&op, "only a variable (or a field like p.x) can be changed", "you can't store a value into this");
        Node *n = node(N_ASSIGN, &op); n->op = op.kind; n->a = e; n->b = parse_expr();
        expect_eol(NULL);
        return n;
    }
    Node *n = node(N_EXPRSTMT, &e->tok); n->a = e;
    expect_eol(e);
    return n;
}

/* Graphics statements are "soft keywords": words like `draw` and `color` only act as commands when
 * they are followed by their arguments, so you can still use them as names (fn draw() ...). */
static const char *gfx_shapes[] = { "rect", "circle", "line", "text", "pixel", "box", "ring" };
static Node *parse_gfx(void) {
    Token *t = cur();
    if (!t->sval) return NULL;
    const char *w = t->sval;
    int nk = PT->v[ppos + 1].kind;
    int is = 0;
    if (!strcmp(w, "show")) is = nk == T_NEWLINE;
    else if (!strcmp(w, "window") || !strcmp(w, "color") || !strcmp(w, "background") || !strcmp(w,"pixel_bits") || !strcmp(w,"pixel_size"))
        is = nk == T_INT || nk == T_FLOAT || nk == T_STRING || nk == T_IDENT;
    else if (!strcmp(w, "draw")) is = nk == T_IDENT;
    if (!is) return NULL;
    Token kw = *adv();
    Node *n = node(N_GFX, &kw);
    Buf nm = {0}; buf_add(&nm, w);
    if (!strcmp(w, "draw")) {
        Token *sh = cur();
        int ok = 0;
        for (int i = 0; i < 7; i++) if (!strcmp(sh->sval, gfx_shapes[i])) ok = 1;
        if (!ok) {
            const char *s = closest(sh->sval, gfx_shapes, 7); char hb[160];
            snprintf(hb, sizeof hb, s ? "did you mean `draw %s`?" : "you can draw: rect, circle, line, text, pixel, box, ring", s ? s : "");
            perr(sh, hb, "I don't know how to draw a `%s`", sh->sval);
        }
        buf_printf(&nm, " %s", sh->sval); adv();
    }
    n->name = nm.s;
    if (!at(T_NEWLINE)) { push(n, parse_expr()); while (accept(T_COMMA)) push(n, parse_expr()); }
    if (!strcmp(n->name,"draw text") && accept(T_LBRACE)) {
        if(n->n!=3) perr(cur(),NULL,"font block requires three text arguments");
        Node *size=NULL; char *font="builtin";
        while(!at(T_RBRACE)) {
            if(!at(T_IDENT)) perr(cur(),NULL,"expected font or size");
            char *key=adv()->sval;
            if(!strcmp(key,"font")) { if(!at(T_STRING)) perr(cur(),NULL,"expected font path"); font=adv()->sval; }
            else if(!strcmp(key,"size")) size=parse_expr();
            else perr(cur(),NULL,"unsupported font option: %s",key);
            accept(T_COMMA);
        }
        adv(); n->tname=font;
        if(!size){size=node(N_INT,&kw);size->ival=8;}
        push(n,size);
    }
    expect_eol(NULL);
    return n;
}

/* SPASM: indentation-based native assembly and literal instruction bytes. */
static Node *parse_spasm(void) {
    Token kw = *adv();
    Node *n = node(N_SPASM, &kw);
    if (!at(T_NEWLINE)) perr(cur(), "write spasm on its own line", "expected a newline after spasm");
    adv();
    if (!at(T_INDENT)) perr(cur(), "indent asm/hex lines under spasm", "expected an indented SPASM block");
    adv();
    while (!at(T_DEDENT) && !at(T_EOF)) {
        Token *op = cur();
        if (!at(T_IDENT) || (strcmp(op->sval,"asm") && strcmp(op->sval,"hex") && strcmp(op->sval,"clobber")))
            perr(op, "use asm \"nop\" or hex \"90\"", "expected asm, hex or clobber inside spasm");
        Node *line = node(N_STR, op);
        line->flag = !strcmp(op->sval,"clobber") ? 2 : !strcmp(op->sval, "hex");
        adv();
        if (!at(T_STRING)) perr(cur(), "put the instruction in double quotes", "expected a string after asm/hex");
        line->name = cur()->sval;
        adv();
        expect_eol(NULL);
        push(n, line);
    }
    if (at(T_DEDENT)) adv();
    if (!n->n) error_at(&kw, "add at least one asm or hex line", "empty SPASM block");
    return n;
}

static Node *parse_statement(void) {
    Token *t = cur();
    if (at(T_IDENT) && !strcmp(t->sval,"rs") && PT->v[ppos+1].kind==T_NOT) {
        Token kw=*adv(); adv(); Token open=*cur();
        if (!accept(T_LPAREN)) perr(cur(),NULL,"expected ( after rs!");
        Node *n=node(N_RELEASE,&kw);
        if (!at(T_IDENT)) perr(cur(),NULL,"rs! requires an owned variable name");
        n->name=adv()->sval; expect_close(open,T_RPAREN," ) "); expect_eol(NULL); return n;
    }
    switch (t->kind) {
    case T_LET: case T_MUT: case T_CONST: return parse_let();
    case T_IF:   return parse_if();
    case T_LOOP: return parse_loop();
    case T_FOR:  return parse_for();
    case T_RETURN: {
        Token kw = *adv(); Node *n = node(N_RETURN, &kw);
        if (!at(T_NEWLINE)) n->a = parse_expr();
        expect_eol(NULL);
        return n;
    }
    case T_BREAK: case T_CONTINUE: {
        Token kw = *adv(); Node *n = node(kw.kind == T_BREAK ? N_BREAK : N_CONTINUE, &kw);
        expect_eol(NULL);
        return n;
    }
    case T_PRINT: {
        Token kw = *adv(); Node *n = node(N_PRINT, &kw);
        if (!at(T_NEWLINE)) { push(n, parse_expr()); while (accept(T_COMMA)) push(n, parse_expr()); }
        expect_eol(NULL);
        return n;
    }
    case T_ELSE:
        perr(t, "`else` must line up exactly with the `if` it belongs to", "this `else` has no `if` before it");
    case T_LBRACE: case T_RBRACE:
        perr(t, "Sparks uses indentation instead of braces: indent the lines that belong inside, by 4 spaces", "Sparks doesn't use `{ }` to group code");
    case T_INDENT:
        perr(t, "nothing above opened a block (`if`, `loop`, `for`, `fn`...), so remove the extra spaces", "this line is indented too far");
    case T_FN:
        perr(t, "define functions at the left edge of the file, outside of other code", "a function can't be defined inside another function");
    case T_STRUCT:
        perr(t, "define structs at the left edge of the file", "a struct can't be defined inside a function");
    case T_IMPORT:
        perr(t, "put $import lines at the very top of the file", "$import can't be used inside a function");
    case T_IDENT: { if (t->sval && !strcmp(t->sval, "spasm") && PT->v[ppos+1].kind == T_NEWLINE) return parse_spasm(); Node *g = parse_gfx(); if (g) return g; break; }
    default: break;
    }
    return parse_simple();
}

/* ---------- top-level declarations ---------- */

static void parse_params(Node *fn, Token open) {
    while (!at(T_RPAREN)) {
        Token *t = cur();
        if (!at(T_IDENT)) perr(t, "parameters look like  a  or  a: int", "expected a parameter name, but found %s", describe(t));
        Node *p = node(N_PARAM, t); p->name = t->sval; adv();
        for (int i = 0; i < fn->n; i++)
            if (!strcmp(fn->list[i]->name, p->name)) perr(t, "give each parameter its own name", "two parameters are both called `%s`", p->name);
        if (accept(T_COLON)) parse_type_into(p);
        push(fn, p);
        if (!accept(T_COMMA)) break;
    }
    expect_close(open, T_RPAREN, "`,` or `)`");
}

static Node *parse_fn(void) {
    Token kw = *adv();
    Node *n = node(N_FN, &kw);
    Token *nm = cur();
    if (!at(T_IDENT)) perr(nm, "example: fn greet(name)", "expected a function name after `fn`, but found %s", describe(nm));
    n->name = nm->sval; n->tok = *nm; adv();
    if (!at(T_LPAREN)) perr(cur(), "example: fn greet(name)", "expected `(` after the function name `%s`, but found %s", n->name, describe(cur()));
    Token open = *adv();
    parse_params(n, open);
    if (accept(T_ARROW)) {
        Token *rt = cur();
        if (!at(T_IDENT)) perr(rt, "example: fn size() -> int", "expected a type after `->`, but found %s", describe(rt));
        n->tname = rt->sval; n->ttok = *rt; adv();
    }
    if (at(T_FATARROW)) {                                /* fn square(n) => n * n */
        Token arrow = *adv();
        Node *blk = node(N_BLOCK, &arrow);
        Node *es = node(N_EXPRSTMT, &arrow);
        es->a = parse_expr();
        push(blk, es);
        expect_eol(NULL);
        n->a = blk;
    } else {
        n->a = parse_block("the `fn` line");
    }
    return n;
}

static void parse_struct_fields(Node *n) {
    jmp_buf jb, *prev = cur_jb;
    cur_jb = &jb;
    while (!at(T_DEDENT) && !at(T_EOF)) {
        volatile int before = ppos;
        if (setjmp(jb) == 0) {
            Token *ft = cur();
            if (!at(T_IDENT)) perr(ft, "fields are written like  x: f32", "expected a field name, but found %s", describe(ft));
            Node *p = node(N_PARAM, ft); p->name = ft->sval; adv();
            if (!at(T_COLON)) perr(cur(), "fields are written like  x: f32", "expected `:` and a type after the field name `%s`, but found %s", p->name, describe(cur()));
            adv();
            parse_type_into(p);
            expect_eol(NULL);
            push(n, p);
        } else {
            parser_sync();
            if (ppos == before) adv();
        }
    }
    cur_jb = prev;
    if (at(T_DEDENT)) adv();
}

static Node *parse_struct(void) {
    adv();
    Token *nm = cur();
    if (!at(T_IDENT)) perr(nm, "example: struct Point", "expected a name after `struct`, but found %s", describe(nm));
    Node *n = node(N_STRUCT, nm); n->name = nm->sval; adv();
    if (!at(T_NEWLINE)) perr(cur(), "the fields go on the next lines, indented", "I didn't expect %s here - a struct's fields go on their own lines", describe(cur()));
    adv();
    if (!at(T_INDENT)) {
        error_at(cur(), "list the fields indented below, like  x: f32", "expected an indented list of fields after `struct %s`", n->name);
        return n;
    }
    adv();
    parse_struct_fields(n);
    return n;
}

static Node *parse_decl(void) {
    Token *t = cur();
    switch (t->kind) {
    case T_IMPORT: {
        adv();
        Token *s = cur();
        if (!at(T_STRING)) perr(s, "example: $import \"io\"", "expected the module name in quotes after `$import`, but found %s", describe(s));
        Node *n = node(N_IMPORT, s); n->name = s->sval; adv();
        if (accept(T_PLUS)) {
            Token *backend = cur();
            if (!at(T_STRING)) perr(backend, "write $import \"graphics\" + \"raylib\"", "expected a quoted backend name after +");
            n->tname = backend->sval;
            adv();
        }
        expect_eol(NULL);
        return n;
    }
    case T_FN:     return parse_fn();
    case T_STRUCT: return parse_struct();
    case T_LET: case T_MUT: case T_CONST: return parse_let();
    case T_INDENT:
        perr(t, "top-level code starts at the left edge", "this line is indented, but nothing above opened a block");
    case T_IF: case T_LOOP: case T_FOR: case T_PRINT: case T_RETURN: case T_BREAK: case T_CONTINUE:
        perr(t, "put this inside a function - for example write  fn main()  and indent this line under it",
             "`%s` can't be used outside of a function", tk_name[t->kind]);
    default:
        perr(t, "at the top level you can write: fn, struct, let, mut, const or $import",
             "I didn't expect %s here", describe(t));
    }
    return NULL;
}

/* ---------- files and imports ---------- */

static int mod_on[6] = { 1, 0, 0, 0, 0, 0 };              /* which built-in modules were imported */
enum { M_CORE, M_IO, M_MATH, M_GAME, M_GFX, M_SYS };
static const char *mod_names[6] = { "core", "io", "math", "game", "graphics", "syscalls" };
static int graphics_backend = 2; /* 0 SDL2, 1 raylib, 2 SGR X11 */
static int renderer_override = -1;
static const char *lis_root = NULL;
static char lis_pkg[128] = "";
static int opt_tokens = 0;
static long total_tokens = 0;

static void parse_file(const char *path, const Token *from, Node *prog);

static void handle_import(Node *d, Node *prog, int file) {
    const char *name = d->name; size_t L = strlen(name);
    if (d->tname) {
        LisLibrary lib;
        char err[256];
        const char *root = getenv("SPC_LIB_PATH");
        if (!root || !*root) root = "libraries";
        if (lis_resolve(root, name, d->tname, &lib, err, sizeof err) != 0) {
            error_at(&d->tok, "install a LIS backend under libraries/<module>/<backend>/", "LIS: %s + %s: %s", name, d->tname, err);
            return;
        }
        if (!strcmp(name, "graphics")) {
            if (strcmp(d->tname, "raylib")) {
                error_at(&d->tok, "only raylib has a graphics runtime adapter so far", "LIS graphics backend '%s' has no runtime adapter", d->tname);
                return;
            }
            graphics_backend = 1;
            mod_on[M_GFX] = 1;
            return;
        }
        if (lis_pkg[0] && lib.pkg_config[0] && strcmp(lis_pkg, lib.pkg_config)) {
            error_at(&d->tok, "this LIS prototype supports one external pkg-config dependency per program", "conflicting LIS dependencies");
            return;
        }
        if (lib.pkg_config[0]) snprintf(lis_pkg, sizeof lis_pkg, "%s", lib.pkg_config);
        parse_file(lib.source, &d->tok, prog);
        return;
    }
    if (L > 3 && !strcmp(name + L - 3, ".sp")) {         /* another Sparks file, next to this one */
        const char *me = srcs[file].path;
        const char *slash = strrchr(me, PATH_SEP);
        Buf p = {0};
        if (slash) { char *dir = xstrndup(me, slash - me + 1); buf_add(&p, dir); }
        buf_add(&p, name);
        parse_file(BS(p), &d->tok, prog);
        return;
    }
    for (int m = 1; m < 6; m++) if (!strcmp(name, mod_names[m])) { mod_on[m] = 1; return; }
    error_at(&d->tok, "built-in modules are \"io\", \"math\", \"game\", \"graphics\" and \"syscalls\". To use your own file, write its name ending in .sp",
             "I don't know a module called \"%s\"", name);
}

static void parse_toplevel(Node *prog, int file) {
    jmp_buf jb, *prev = cur_jb;
    cur_jb = &jb;
    while (!at(T_EOF)) {
        volatile int before = ppos;
        if (setjmp(jb) == 0) {
            if (at(T_NEWLINE)) { adv(); continue; }
            Node *d = parse_decl();
            if (d) { if (d->kind == N_IMPORT) handle_import(d, prog, file); else push(prog, d); }
        } else {
            parser_sync();
            if (ppos == before) adv();
        }
    }
    cur_jb = prev;
}

static char *seen_files[64];
static int nseen = 0;

static void dump_tokens(Toks *t) {
    for (int i = 0; i < t->n; i++) {
        Token *k = &t->v[i];
        printf("%4d:%-3d %-9s", k->line, k->col, tk_name[k->kind]);
        if (k->kind == T_IDENT || k->kind == T_INT || k->kind == T_FLOAT) printf(" %s", k->sval);
        else if (k->kind == T_STRING) printf(" \"%s\"", k->sval);
        printf("\n");
    }
}

static void parse_file(const char *path, const Token *from, Node *prog) {
    for (int i = 0; i < nseen; i++) if (!strcmp(seen_files[i], path)) return;     /* already loaded */
    if (nseen >= 64 || nsrcs >= 64) die("too many files");
    seen_files[nseen++] = xstrdup(path);
    char *text = read_file(path);
    if (!text) {
        if (from) error_at(from, "check the spelling, and that the file is in the same folder", "I can't open the file `%s`", path);
        else { fprintf(stderr, "spc: can't open `%s`\n", path); exit(1); }
        return;
    }
    int f = nsrcs++;
    srcs[f].path = xstrdup(path); srcs[f].text = text;
    audit("[READ] %s (%zu bytes)", path, strlen(text));
    Toks *toks = xmalloc(sizeof *toks); memset(toks, 0, sizeof *toks);
    lex(f, toks);
    total_tokens += toks->n;
    if (audit_log) for (int i = 0; i < toks->n; i++) {
        Token *t = &toks->v[i];
        audit("[TOKEN] %s:%d:%d %-10s %s", path, t->line, t->col,
              tk_name[t->kind], t->sval ? t->sval : "");
    }
    if (opt_tokens && f == 0) dump_tokens(toks);
    Toks *saved = PT; int savedpos = ppos;
    PT = toks; ppos = 0;
    parse_toplevel(prog, f);
    audit("[PARSE] %s parsed; total top-level declarations: %d", path, prog->n);
    PT = saved; ppos = savedpos;
}

static void fail_if_errors(void) {
    if (n_errors == 0) return;
    fprintf(stderr, "Found %d error%s. No program was made - fix %s and try again.\n",
            n_errors, n_errors == 1 ? "" : "s", n_errors == 1 ? "it" : "them");
    exit(1);
}

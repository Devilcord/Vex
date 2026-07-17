#include "vex.h"
#include <ctype.h>

static void push_tok(TokenList *list, Token t) {
    if (list->count >= list->cap) {
        list->cap = list->cap ? list->cap * 2 : 64;
        list->tokens = realloc(list->tokens, sizeof(Token) * list->cap);
    }
    list->tokens[list->count++] = t;
}

static char *dupn(const char *s, int n) {
    char *r = malloc(n + 1);
    memcpy(r, s, n);
    r[n] = '\0';
    return r;
}

typedef struct { const char *kw; TokenType type; } Keyword;
static Keyword keywords[] = {
    {"let", TOK_LET}, {"fn", TOK_FN}, {"struct", TOK_STRUCT}, {"if", TOK_IF},
    {"else", TOK_ELSE}, {"while", TOK_WHILE}, {"for", TOK_FOR}, {"in", TOK_IN},
    {"return", TOK_RETURN}, {"break", TOK_BREAK}, {"continue", TOK_CONTINUE},
    {"true", TOK_TRUE}, {"false", TOK_FALSE}, {"nil", TOK_NIL},
    {"import", TOK_IMPORT}, {NULL, 0}
};

TokenList lex(const char *src) {
    TokenList list = {0};
    int i = 0, line = 1;
    int len = (int)strlen(src);

    while (i < len) {
        char c = src[i];

        if (c == '\n') { line++; i++; continue; }
        if (isspace((unsigned char)c)) { i++; continue; }

        if (c == '/' && i + 1 < len && src[i+1] == '/') {
            while (i < len && src[i] != '\n') i++;
            continue;
        }
        if (c == '/' && i + 1 < len && src[i+1] == '*') {
            i += 2;
            while (i + 1 < len && !(src[i] == '*' && src[i+1] == '/')) {
                if (src[i] == '\n') line++;
                i++;
            }
            i += 2;
            continue;
        }

        if (isdigit((unsigned char)c)) {
            int start = i;
            while (i < len && isdigit((unsigned char)src[i])) i++;
            if (i < len && src[i] == '.' && i + 1 < len && isdigit((unsigned char)src[i+1])) {
                i++;
                while (i < len && isdigit((unsigned char)src[i])) i++;
            }
            char *numtext = dupn(src + start, i - start);
            Token t = { TOK_NUMBER, NULL, atof(numtext), line };
            free(numtext);
            push_tok(&list, t);
            continue;
        }

        if (isalpha((unsigned char)c) || c == '_') {
            int start = i;
            while (i < len && (isalnum((unsigned char)src[i]) || src[i] == '_')) i++;
            char *word = dupn(src + start, i - start);
            TokenType kwType = TOK_IDENT;
            bool isKw = false;
            for (int k = 0; keywords[k].kw; k++) {
                if (strcmp(keywords[k].kw, word) == 0) { kwType = keywords[k].type; isKw = true; break; }
            }
            Token t = { kwType, isKw ? NULL : word, 0, line };
            if (isKw) free(word);
            push_tok(&list, t);
            continue;
        }

        if (c == '"') {
            i++;
            int start = i;
            /* build with escape handling */
            char *buf = malloc((len - i + 1));
            int bi = 0;
            while (i < len && src[i] != '"') {
                if (src[i] == '\\' && i + 1 < len) {
                    char esc = src[i+1];
                    switch (esc) {
                        case 'n': buf[bi++] = '\n'; break;
                        case 't': buf[bi++] = '\t'; break;
                        case '"': buf[bi++] = '"'; break;
                        case '\\': buf[bi++] = '\\'; break;
                        default: buf[bi++] = esc; break;
                    }
                    i += 2;
                } else {
                    if (src[i] == '\n') line++;
                    buf[bi++] = src[i++];
                }
            }
            buf[bi] = '\0';
            if (i >= len) { vex_error(line, "Unterminated string literal"); }
            i++; /* closing quote */
            (void)start;
            Token t = { TOK_STRING, buf, 0, line };
            push_tok(&list, t);
            continue;
        }

        /* operators / punctuation */
        Token t = {0};
        t.line = line;
        switch (c) {
            case '+': t.type = TOK_PLUS; i++; break;
            case '-': t.type = TOK_MINUS; i++; break;
            case '*': t.type = TOK_STAR; i++; break;
            case '/': t.type = TOK_SLASH; i++; break;
            case '%': t.type = TOK_PERCENT; i++; break;
            case '(': t.type = TOK_LPAREN; i++; break;
            case ')': t.type = TOK_RPAREN; i++; break;
            case '{': t.type = TOK_LBRACE; i++; break;
            case '}': t.type = TOK_RBRACE; i++; break;
            case '[': t.type = TOK_LBRACKET; i++; break;
            case ']': t.type = TOK_RBRACKET; i++; break;
            case ',': t.type = TOK_COMMA; i++; break;
            case '.': t.type = TOK_DOT; i++; break;
            case ';': t.type = TOK_SEMI; i++; break;
            case ':': t.type = TOK_COLON; i++; break;
            case '=':
                if (i+1 < len && src[i+1] == '=') { t.type = TOK_EQEQ; i += 2; }
                else { t.type = TOK_EQ; i++; }
                break;
            case '!':
                if (i+1 < len && src[i+1] == '=') { t.type = TOK_BANGEQ; i += 2; }
                else { t.type = TOK_BANG; i++; }
                break;
            case '<':
                if (i+1 < len && src[i+1] == '=') { t.type = TOK_LTE; i += 2; }
                else { t.type = TOK_LT; i++; }
                break;
            case '>':
                if (i+1 < len && src[i+1] == '=') { t.type = TOK_GTE; i += 2; }
                else { t.type = TOK_GT; i++; }
                break;
            case '&':
                if (i+1 < len && src[i+1] == '&') { t.type = TOK_ANDAND; i += 2; }
                else { vex_error(line, "Unexpected character '&'"); }
                break;
            case '|':
                if (i+1 < len && src[i+1] == '|') { t.type = TOK_OROR; i += 2; }
                else { vex_error(line, "Unexpected character '|'"); }
                break;
            default:
                vex_error(line, "Unexpected character '%c'", c);
        }
        push_tok(&list, t);
    }

    Token eof = { TOK_EOF, NULL, 0, line };
    push_tok(&list, eof);
    return list;
}

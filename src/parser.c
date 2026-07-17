#include "vex.h"
#include <stdarg.h>

typedef struct {
    Token *toks;
    int count;
    int pos;
    const char *filename;
    /* When true, a bare `Ident {` at parse_primary is NOT treated as the
       start of a struct literal. This resolves the classic ambiguity where
       `for x in someArray { ... }` could otherwise be misparsed as
       `someArray { ... }` being a struct literal that swallows the loop
       body. Cleared whenever we enter a delimited sub-expression (parens,
       brackets, call args, struct-literal field values) where the
       ambiguity can't occur, and restored on the way back out. */
    bool noStructLiteral;
} Parser;

static Token *peek(Parser *p) { return &p->toks[p->pos]; }
static Token *previous(Parser *p) { return &p->toks[p->pos - 1]; }
static bool check(Parser *p, TokenType t) { return peek(p)->type == t; }
static bool is_at_end(Parser *p) { return peek(p)->type == TOK_EOF; }

static Token *advance(Parser *p) {
    if (!is_at_end(p)) p->pos++;
    return previous(p);
}

static bool match(Parser *p, TokenType t) {
    if (check(p, t)) { advance(p); return true; }
    return false;
}

static void perror_at(Parser *p, const char *fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    fprintf(stderr, "%s:%d: parse error: %s\n", p->filename, peek(p)->line, buf);
    exit(65);
}

static Token *expect(Parser *p, TokenType t, const char *what) {
    if (check(p, t)) return advance(p);
    perror_at(p, "expected %s", what);
    return NULL;
}

static AstNode *new_node(NodeType type, int line) {
    AstNode *n = calloc(1, sizeof(AstNode));
    n->type = type;
    n->line = line;
    return n;
}

/* forward decls */
static AstNode *parse_statement(Parser *p);
static AstNode *parse_block(Parser *p);
static AstNode *parse_expr(Parser *p);
static AstNode *parse_assignment(Parser *p);

static char **parse_param_list(Parser *p, int *outCount) {
    char **params = NULL;
    int count = 0, cap = 0;
    expect(p, TOK_LPAREN, "'('");
    if (!check(p, TOK_RPAREN)) {
        do {
            Token *id = expect(p, TOK_IDENT, "parameter name");
            if (count >= cap) { cap = cap ? cap * 2 : 4; params = realloc(params, sizeof(char*) * cap); }
            params[count++] = strdup(id->text);
        } while (match(p, TOK_COMMA));
    }
    expect(p, TOK_RPAREN, "')'");
    *outCount = count;
    return params;
}

static AstNode **parse_arg_list(Parser *p, int *outCount) {
    AstNode **args = NULL;
    int count = 0, cap = 0;
    bool saved = p->noStructLiteral;
    p->noStructLiteral = false;
    if (!check(p, TOK_RPAREN)) {
        do {
            AstNode *arg = parse_expr(p);
            if (count >= cap) { cap = cap ? cap * 2 : 4; args = realloc(args, sizeof(AstNode*) * cap); }
            args[count++] = arg;
        } while (match(p, TOK_COMMA));
    }
    expect(p, TOK_RPAREN, "')'");
    p->noStructLiteral = saved;
    *outCount = count;
    return args;
}

static AstNode *parse_primary(Parser *p) {
    int line = peek(p)->line;

    if (match(p, TOK_NUMBER)) {
        AstNode *n = new_node(EXPR_NUMBER, line);
        n->as.number = previous(p)->number;
        return n;
    }
    if (match(p, TOK_STRING)) {
        AstNode *n = new_node(EXPR_STRING, line);
        n->as.string = strdup(previous(p)->text);
        return n;
    }
    if (match(p, TOK_TRUE)) { AstNode *n = new_node(EXPR_BOOL, line); n->as.boolean = true; return n; }
    if (match(p, TOK_FALSE)) { AstNode *n = new_node(EXPR_BOOL, line); n->as.boolean = false; return n; }
    if (match(p, TOK_NIL)) { return new_node(EXPR_NIL, line); }

    if (match(p, TOK_FN)) {
        AstNode *n = new_node(EXPR_FUNC, line);
        n->as.func.params = parse_param_list(p, &n->as.func.paramCount);
        n->as.func.body = parse_block(p);
        return n;
    }

    if (match(p, TOK_LBRACKET)) {
        AstNode *n = new_node(EXPR_ARRAY, line);
        AstNode **items = NULL; int count = 0, cap = 0;
        bool saved = p->noStructLiteral;
        p->noStructLiteral = false;
        if (!check(p, TOK_RBRACKET)) {
            do {
                if (check(p, TOK_RBRACKET)) break;
                AstNode *item = parse_expr(p);
                if (count >= cap) { cap = cap ? cap*2:4; items = realloc(items, sizeof(AstNode*)*cap); }
                items[count++] = item;
            } while (match(p, TOK_COMMA));
        }
        expect(p, TOK_RBRACKET, "']'");
        p->noStructLiteral = saved;
        n->as.array.items = items;
        n->as.array.count = count;
        return n;
    }

    if (match(p, TOK_LPAREN)) {
        bool saved = p->noStructLiteral;
        p->noStructLiteral = false;
        AstNode *e = parse_expr(p);
        expect(p, TOK_RPAREN, "')'");
        p->noStructLiteral = saved;
        return e;
    }

    if (match(p, TOK_IDENT)) {
        char *name = strdup(previous(p)->text);
        /* struct literal: Ident { field: expr, ... }  -- only when next is
           '{' AND we're not in a context where that '{' more plausibly
           belongs to something else (see Parser.noStructLiteral). */
        if (check(p, TOK_LBRACE) && !p->noStructLiteral) {
            advance(p);
            AstNode *n = new_node(EXPR_STRUCT_LIT, line);
            n->as.structLit.structName = name;
            char **names = NULL; AstNode **vals = NULL; int count = 0, cap = 0;
            bool saved = p->noStructLiteral;
            p->noStructLiteral = false;
            if (!check(p, TOK_RBRACE)) {
                do {
                    if (check(p, TOK_RBRACE)) break;
                    Token *fname = expect(p, TOK_IDENT, "field name");
                    expect(p, TOK_COLON, "':'");
                    AstNode *fval = parse_expr(p);
                    if (count >= cap) { cap = cap?cap*2:4; names = realloc(names, sizeof(char*)*cap); vals = realloc(vals, sizeof(AstNode*)*cap); }
                    names[count] = strdup(fname->text);
                    vals[count] = fval;
                    count++;
                } while (match(p, TOK_COMMA));
            }
            expect(p, TOK_RBRACE, "'}'");
            p->noStructLiteral = saved;
            n->as.structLit.fieldNames = names;
            n->as.structLit.fieldValues = vals;
            n->as.structLit.count = count;
            return n;
        }
        AstNode *n = new_node(EXPR_IDENT, line);
        n->as.string = name;
        return n;
    }

    perror_at(p, "unexpected token");
    return NULL;
}

static AstNode *parse_call(Parser *p) {
    AstNode *expr = parse_primary(p);
    for (;;) {
        int line = peek(p)->line;
        if (match(p, TOK_LPAREN)) {
            AstNode *n = new_node(EXPR_CALL, line);
            n->as.call.callee = expr;
            n->as.call.args = parse_arg_list(p, &n->as.call.argCount);
            expr = n;
        } else if (match(p, TOK_DOT)) {
            Token *fname = expect(p, TOK_IDENT, "field name after '.'");
            AstNode *n = new_node(EXPR_FIELD, line);
            n->as.field.object = expr;
            n->as.field.name = strdup(fname->text);
            expr = n;
        } else if (match(p, TOK_LBRACKET)) {
            bool saved = p->noStructLiteral;
            p->noStructLiteral = false;
            AstNode *idx = parse_expr(p);
            expect(p, TOK_RBRACKET, "']'");
            p->noStructLiteral = saved;
            AstNode *n = new_node(EXPR_INDEX, line);
            n->as.index.object = expr;
            n->as.index.index = idx;
            expr = n;
        } else break;
    }
    return expr;
}

static AstNode *parse_unary(Parser *p) {
    int line = peek(p)->line;
    if (match(p, TOK_BANG)) {
        AstNode *n = new_node(EXPR_UNARY, line);
        n->as.unary.op = OP_NOT;
        n->as.unary.operand = parse_unary(p);
        return n;
    }
    if (match(p, TOK_MINUS)) {
        AstNode *n = new_node(EXPR_UNARY, line);
        n->as.unary.op = OP_NEG;
        n->as.unary.operand = parse_unary(p);
        return n;
    }
    return parse_call(p);
}

static AstNode *parse_factor(Parser *p) {
    AstNode *e = parse_unary(p);
    for (;;) {
        OpType op;
        if (match(p, TOK_STAR)) op = OP_MUL;
        else if (match(p, TOK_SLASH)) op = OP_DIV;
        else if (match(p, TOK_PERCENT)) op = OP_MOD;
        else break;
        AstNode *n = new_node(EXPR_BINARY, previous(p)->line);
        n->as.binary.op = op; n->as.binary.left = e; n->as.binary.right = parse_unary(p);
        e = n;
    }
    return e;
}

static AstNode *parse_term(Parser *p) {
    AstNode *e = parse_factor(p);
    for (;;) {
        OpType op;
        if (match(p, TOK_PLUS)) op = OP_ADD;
        else if (match(p, TOK_MINUS)) op = OP_SUB;
        else break;
        AstNode *n = new_node(EXPR_BINARY, previous(p)->line);
        n->as.binary.op = op; n->as.binary.left = e; n->as.binary.right = parse_factor(p);
        e = n;
    }
    return e;
}

static AstNode *parse_comparison(Parser *p) {
    AstNode *e = parse_term(p);
    for (;;) {
        OpType op;
        if (match(p, TOK_LT)) op = OP_LT;
        else if (match(p, TOK_LTE)) op = OP_LTE;
        else if (match(p, TOK_GT)) op = OP_GT;
        else if (match(p, TOK_GTE)) op = OP_GTE;
        else break;
        AstNode *n = new_node(EXPR_BINARY, previous(p)->line);
        n->as.binary.op = op; n->as.binary.left = e; n->as.binary.right = parse_term(p);
        e = n;
    }
    return e;
}

static AstNode *parse_equality(Parser *p) {
    AstNode *e = parse_comparison(p);
    for (;;) {
        OpType op;
        if (match(p, TOK_EQEQ)) op = OP_EQ;
        else if (match(p, TOK_BANGEQ)) op = OP_NEQ;
        else break;
        AstNode *n = new_node(EXPR_BINARY, previous(p)->line);
        n->as.binary.op = op; n->as.binary.left = e; n->as.binary.right = parse_comparison(p);
        e = n;
    }
    return e;
}

static AstNode *parse_logic_and(Parser *p) {
    AstNode *e = parse_equality(p);
    while (match(p, TOK_ANDAND)) {
        AstNode *n = new_node(EXPR_LOGICAL, previous(p)->line);
        n->as.logical.op = OP_AND; n->as.logical.left = e; n->as.logical.right = parse_equality(p);
        e = n;
    }
    return e;
}

static AstNode *parse_logic_or(Parser *p) {
    AstNode *e = parse_logic_and(p);
    while (match(p, TOK_OROR)) {
        AstNode *n = new_node(EXPR_LOGICAL, previous(p)->line);
        n->as.logical.op = OP_OR; n->as.logical.left = e; n->as.logical.right = parse_logic_and(p);
        e = n;
    }
    return e;
}

static AstNode *parse_assignment(Parser *p) {
    AstNode *target = parse_logic_or(p);
    if (match(p, TOK_EQ)) {
        int line = previous(p)->line;
        AstNode *value = parse_assignment(p);
        if (target->type != EXPR_IDENT && target->type != EXPR_INDEX && target->type != EXPR_FIELD) {
            perror_at(p, "invalid assignment target");
        }
        AstNode *n = new_node(EXPR_ASSIGN, line);
        n->as.assign.target = target;
        n->as.assign.value = value;
        return n;
    }
    return target;
}

static AstNode *parse_expr(Parser *p) { return parse_assignment(p); }

static AstNode *parse_block(Parser *p) {
    int line = peek(p)->line;
    expect(p, TOK_LBRACE, "'{'");
    AstNode *n = new_node(STMT_BLOCK, line);
    AstNode **stmts = NULL; int count = 0, cap = 0;
    while (!check(p, TOK_RBRACE) && !is_at_end(p)) {
        AstNode *s = parse_statement(p);
        if (count >= cap) { cap = cap?cap*2:8; stmts = realloc(stmts, sizeof(AstNode*)*cap); }
        stmts[count++] = s;
    }
    expect(p, TOK_RBRACE, "'}'");
    n->as.block.stmts = stmts;
    n->as.block.count = count;
    return n;
}

static AstNode *parse_statement(Parser *p) {
    int line = peek(p)->line;

    if (match(p, TOK_IMPORT)) {
        Token *pathTok = expect(p, TOK_STRING, "a file path string after 'import'");
        AstNode *n = new_node(STMT_IMPORT, line);
        n->as.importStmt.path = strdup(pathTok->text);
        expect(p, TOK_SEMI, "';' after import statement");
        return n;
    }

    if (match(p, TOK_LET)) {
        Token *name = expect(p, TOK_IDENT, "variable name");
        AstNode *n = new_node(STMT_LET, line);
        n->as.let.name = strdup(name->text);
        if (match(p, TOK_EQ)) n->as.let.init = parse_expr(p);
        else n->as.let.init = NULL;
        expect(p, TOK_SEMI, "';' after let statement");
        return n;
    }

    if (match(p, TOK_FN)) {
        Token *name = expect(p, TOK_IDENT, "function name");
        AstNode *n = new_node(STMT_FN, line);
        n->as.fn.name = strdup(name->text);
        n->as.fn.params = parse_param_list(p, &n->as.fn.paramCount);
        n->as.fn.body = parse_block(p);
        return n;
    }

    if (match(p, TOK_STRUCT)) {
        Token *name = expect(p, TOK_IDENT, "struct name");
        AstNode *n = new_node(STMT_STRUCT, line);
        n->as.structDecl.name = strdup(name->text);
        expect(p, TOK_LBRACE, "'{'");
        char **fields = NULL; int count = 0, cap = 0;
        if (!check(p, TOK_RBRACE)) {
            do {
                if (check(p, TOK_RBRACE)) break;
                Token *f = expect(p, TOK_IDENT, "field name");
                if (count >= cap) { cap = cap?cap*2:4; fields = realloc(fields, sizeof(char*)*cap); }
                fields[count++] = strdup(f->text);
            } while (match(p, TOK_COMMA));
        }
        expect(p, TOK_RBRACE, "'}'");
        n->as.structDecl.fields = fields;
        n->as.structDecl.fieldCount = count;
        return n;
    }

    if (match(p, TOK_IF)) {
        AstNode *n = new_node(STMT_IF, line);
        expect(p, TOK_LPAREN, "'(' after if");
        n->as.ifStmt.cond = parse_expr(p);
        expect(p, TOK_RPAREN, "')' after condition");
        n->as.ifStmt.thenBranch = parse_block(p);
        if (match(p, TOK_ELSE)) {
            if (check(p, TOK_IF)) n->as.ifStmt.elseBranch = parse_statement(p);
            else n->as.ifStmt.elseBranch = parse_block(p);
        } else n->as.ifStmt.elseBranch = NULL;
        return n;
    }

    if (match(p, TOK_WHILE)) {
        AstNode *n = new_node(STMT_WHILE, line);
        expect(p, TOK_LPAREN, "'(' after while");
        n->as.whileStmt.cond = parse_expr(p);
        expect(p, TOK_RPAREN, "')' after condition");
        n->as.whileStmt.body = parse_block(p);
        return n;
    }

    if (match(p, TOK_FOR)) {
        AstNode *n = new_node(STMT_FOR, line);
        Token *var = expect(p, TOK_IDENT, "loop variable");
        n->as.forStmt.varName = strdup(var->text);
        expect(p, TOK_IN, "'in'");
        bool saved = p->noStructLiteral;
        p->noStructLiteral = true;
        n->as.forStmt.iterable = parse_expr(p);
        p->noStructLiteral = saved;
        n->as.forStmt.body = parse_block(p);
        return n;
    }

    if (match(p, TOK_RETURN)) {
        AstNode *n = new_node(STMT_RETURN, line);
        if (!check(p, TOK_SEMI)) n->as.returnStmt.value = parse_expr(p);
        else n->as.returnStmt.value = NULL;
        expect(p, TOK_SEMI, "';' after return");
        return n;
    }

    if (match(p, TOK_BREAK)) {
        expect(p, TOK_SEMI, "';' after break");
        return new_node(STMT_BREAK, line);
    }
    if (match(p, TOK_CONTINUE)) {
        expect(p, TOK_SEMI, "';' after continue");
        return new_node(STMT_CONTINUE, line);
    }

    if (check(p, TOK_LBRACE)) return parse_block(p);

    AstNode *e = parse_expr(p);
    expect(p, TOK_SEMI, "';' after expression");
    AstNode *n = new_node(STMT_EXPR, line);
    n->as.exprStmt.expr = e;
    return n;
}

AstNode *parse(TokenList tokens, const char *filename) {
    Parser p = { tokens.tokens, tokens.count, 0, filename, false };
    AstNode *program = new_node(STMT_BLOCK, 1);
    AstNode **stmts = NULL; int count = 0, cap = 0;
    while (!is_at_end(&p)) {
        AstNode *s = parse_statement(&p);
        if (count >= cap) { cap = cap?cap*2:16; stmts = realloc(stmts, sizeof(AstNode*)*cap); }
        stmts[count++] = s;
    }
    program->as.block.stmts = stmts;
    program->as.block.count = count;
    return program;
}

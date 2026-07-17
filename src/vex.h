#ifndef VEX_H
#define VEX_H

#define _POSIX_C_SOURCE 200809L /* for strdup with -std=c11 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

/* ============================= Lexer ============================= */

typedef enum {
    TOK_LET, TOK_FN, TOK_STRUCT, TOK_IF, TOK_ELSE, TOK_WHILE, TOK_FOR, TOK_IN,
    TOK_RETURN, TOK_BREAK, TOK_CONTINUE, TOK_TRUE, TOK_FALSE, TOK_NIL, TOK_IMPORT,
    TOK_IDENT, TOK_NUMBER, TOK_STRING,
    TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH, TOK_PERCENT,
    TOK_EQ, TOK_EQEQ, TOK_BANG, TOK_BANGEQ,
    TOK_LT, TOK_LTE, TOK_GT, TOK_GTE,
    TOK_ANDAND, TOK_OROR,
    TOK_LPAREN, TOK_RPAREN, TOK_LBRACE, TOK_RBRACE, TOK_LBRACKET, TOK_RBRACKET,
    TOK_COMMA, TOK_DOT, TOK_SEMI, TOK_COLON,
    TOK_EOF
} TokenType;

typedef struct {
    TokenType type;
    char *text;      /* owned copy, used for IDENT / STRING literal contents */
    double number;
    int line;
} Token;

typedef struct {
    Token *tokens;
    int count;
    int cap;
} TokenList;

TokenList lex(const char *src);

/* ============================== AST =============================== */

typedef enum {
    EXPR_NUMBER, EXPR_STRING, EXPR_BOOL, EXPR_NIL, EXPR_IDENT, EXPR_ARRAY,
    EXPR_STRUCT_LIT, EXPR_UNARY, EXPR_BINARY, EXPR_LOGICAL, EXPR_ASSIGN,
    EXPR_CALL, EXPR_INDEX, EXPR_FIELD, EXPR_FUNC,
    STMT_EXPR, STMT_LET, STMT_FN, STMT_STRUCT, STMT_IF, STMT_WHILE, STMT_FOR,
    STMT_RETURN, STMT_BREAK, STMT_CONTINUE, STMT_BLOCK, STMT_IMPORT
} NodeType;

typedef enum {
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD,
    OP_EQ, OP_NEQ, OP_LT, OP_LTE, OP_GT, OP_GTE,
    OP_NEG, OP_NOT, OP_AND, OP_OR
} OpType;

typedef struct AstNode AstNode;

struct AstNode {
    NodeType type;
    int line;
    union {
        double number;
        char *string;   /* STRING literal text, or IDENT name */
        bool boolean;
        struct { AstNode **items; int count; } array;
        struct { char *structName; char **fieldNames; AstNode **fieldValues; int count; } structLit;
        struct { OpType op; AstNode *operand; } unary;
        struct { OpType op; AstNode *left; AstNode *right; } binary;
        struct { OpType op; AstNode *left; AstNode *right; } logical;
        struct { AstNode *target; AstNode *value; } assign;
        struct { AstNode *callee; AstNode **args; int argCount; } call;
        struct { AstNode *object; AstNode *index; } index;
        struct { AstNode *object; char *name; } field;
        struct { char **params; int paramCount; AstNode *body; } func;

        struct { AstNode *expr; } exprStmt;
        struct { char *name; AstNode *init; } let;
        struct { char *name; char **params; int paramCount; AstNode *body; } fn;
        struct { char *name; char **fields; int fieldCount; } structDecl;
        struct { AstNode *cond; AstNode *thenBranch; AstNode *elseBranch; } ifStmt;
        struct { AstNode *cond; AstNode *body; } whileStmt;
        struct { char *varName; AstNode *iterable; AstNode *body; } forStmt;
        struct { AstNode *value; } returnStmt;
        struct { AstNode **stmts; int count; } block;
        struct { char *path; } importStmt;
    } as;
};

AstNode *parse(TokenList tokens, const char *filename);

/* ============================= Values ============================= */

typedef enum {
    VAL_NIL, VAL_BOOL, VAL_NUMBER, VAL_STRING, VAL_ARRAY,
    VAL_STRUCT_DEF, VAL_INSTANCE, VAL_FUNCTION, VAL_NATIVE
} ValueType;

typedef struct Value Value;
typedef struct Env Env;
typedef struct ArrayObj ArrayObj;
typedef struct StructDef StructDef;
typedef struct InstanceObj InstanceObj;
typedef struct FunctionObj FunctionObj;
typedef Value (*NativeFn)(int argc, Value *argv, int line);

struct Value {
    ValueType type;
    union {
        bool boolean;
        double number;
        char *string;
        ArrayObj *array;
        StructDef *structDef;
        InstanceObj *instance;
        FunctionObj *function;
        NativeFn native;
    } as;
};

struct ArrayObj { Value *items; int count; int cap; };
struct StructDef { char *name; char **fields; int fieldCount; };
typedef struct { char *name; Value value; } FieldEntry;
struct InstanceObj { StructDef *def; FieldEntry *fields; int fieldCount; int cap; };
struct FunctionObj { char *name; char **params; int paramCount; AstNode *body; Env *closure; };

Value make_nil(void);
Value make_bool(bool b);
Value make_number(double n);
Value make_string(const char *s);
Value make_string_owned(char *s);
Value make_array(void);
bool value_truthy(Value v);
bool value_equals(Value a, Value b);
char *value_to_display_string(Value v); /* caller frees */
const char *value_type_name(Value v);
void array_push(ArrayObj *arr, Value v);

/* ============================ Environment =========================== */

typedef struct EnvEntry { char *name; Value value; struct EnvEntry *next; } EnvEntry;
struct Env {
    EnvEntry *entries;
    Env *parent;
};

Env *env_new(Env *parent);
void env_define(Env *env, const char *name, Value v);
bool env_get(Env *env, const char *name, Value *out);
bool env_set(Env *env, const char *name, Value v); /* assign to existing, walking parents */

/* =========================== Interpreter ============================ */

void interpret_program(AstNode *program, const char *scriptPath);

/* misc */
void vex_error(int line, const char *fmt, ...);
char *read_file_contents(const char *path);

#endif

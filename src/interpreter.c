#include "vex.h"
#include <stdarg.h>
#include <time.h>
#include <ctype.h>

static const char *g_filename = "script";

void vex_error(int line, const char *fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    fprintf(stderr, "%s:%d: error: %s\n", g_filename, line, buf);
    exit(70);
}

char *read_file_contents(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(size + 1);
    size_t n = fread(buf, 1, size, f);
    buf[n] = '\0';
    fclose(f);
    return buf;
}

typedef enum { SIG_NONE, SIG_BREAK, SIG_CONTINUE, SIG_RETURN } Signal;
typedef struct { Signal sig; Value value; } ExecResult;

/* ============================= Import support ========================= */

static char *g_current_dir = NULL;   /* directory used to resolve relative imports */
static char **g_imported_paths = NULL;
static int g_imported_count = 0, g_imported_cap = 0;

static char *dirname_of(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
    if (!slash) return strdup(".");
    int len = (int)(slash - path);
    char *r = malloc(len + 1);
    memcpy(r, path, len);
    r[len] = '\0';
    return r;
}

static bool is_absolute_path(const char *p) {
    if (p[0] == '/' || p[0] == '\\') return true;
    if (strlen(p) > 1 && p[1] == ':') return true; /* Windows drive letter */
    return false;
}

static char *resolve_import_path(const char *baseDir, const char *rel) {
    if (is_absolute_path(rel)) return strdup(rel);
    size_t blen = strlen(baseDir), rlen = strlen(rel);
    char *out = malloc(blen + 1 + rlen + 1);
    memcpy(out, baseDir, blen);
    out[blen] = '/';
    memcpy(out + blen + 1, rel, rlen + 1);
    return out;
}

static bool already_imported(const char *resolved) {
    for (int i = 0; i < g_imported_count; i++)
        if (strcmp(g_imported_paths[i], resolved) == 0) return true;
    return false;
}

static void mark_imported(const char *resolved) {
    if (g_imported_count >= g_imported_cap) {
        g_imported_cap = g_imported_cap ? g_imported_cap * 2 : 8;
        g_imported_paths = realloc(g_imported_paths, sizeof(char*) * g_imported_cap);
    }
    g_imported_paths[g_imported_count++] = strdup(resolved);
}

static Value eval_expr(AstNode *n, Env *env);
static ExecResult exec_stmt(AstNode *n, Env *env);

static ExecResult exec_block(AstNode *block, Env *env) {
    ExecResult r = { SIG_NONE, make_nil() };
    for (int i = 0; i < block->as.block.count; i++) {
        r = exec_stmt(block->as.block.stmts[i], env);
        if (r.sig != SIG_NONE) return r;
    }
    return r;
}

/* ============================= Native fns ============================ */

static Value native_print(int argc, Value *argv, int line) {
    (void)line;
    for (int i = 0; i < argc; i++) {
        char *s = value_to_display_string(argv[i]);
        fputs(s, stdout);
        free(s);
    }
    return make_nil();
}
static Value native_println(int argc, Value *argv, int line) {
    native_print(argc, argv, line);
    fputc('\n', stdout);
    return make_nil();
}
static Value native_len(int argc, Value *argv, int line) {
    if (argc != 1) vex_error(line, "len() expects 1 argument");
    Value v = argv[0];
    if (v.type == VAL_STRING) return make_number((double)strlen(v.as.string));
    if (v.type == VAL_ARRAY) return make_number((double)v.as.array->count);
    vex_error(line, "len() expects a string or array");
    return make_nil();
}
static Value native_type_of(int argc, Value *argv, int line) {
    if (argc != 1) vex_error(line, "type_of() expects 1 argument");
    return make_string(value_type_name(argv[0]));
}
static Value native_str(int argc, Value *argv, int line) {
    if (argc != 1) vex_error(line, "str() expects 1 argument");
    return make_string_owned(value_to_display_string(argv[0]));
}
static Value native_num(int argc, Value *argv, int line) {
    if (argc != 1) vex_error(line, "num() expects 1 argument");
    if (argv[0].type == VAL_NUMBER) return argv[0];
    if (argv[0].type == VAL_STRING) return make_number(atof(argv[0].as.string));
    if (argv[0].type == VAL_BOOL) return make_number(argv[0].as.boolean ? 1 : 0);
    vex_error(line, "cannot convert %s to number", value_type_name(argv[0]));
    return make_nil();
}
static Value native_input(int argc, Value *argv, int line) {
    (void)line;
    if (argc == 1) { char *s = value_to_display_string(argv[0]); fputs(s, stdout); free(s); }
    char buf[4096];
    if (!fgets(buf, sizeof(buf), stdin)) return make_string("");
    size_t l = strlen(buf);
    while (l > 0 && (buf[l-1] == '\n' || buf[l-1] == '\r')) buf[--l] = '\0';
    return make_string(buf);
}

#define NUM_ARG(i) (argv[i].type == VAL_NUMBER ? argv[i].as.number : (vex_error(line, "expected number argument"), 0.0))

static Value native_sqrt(int argc, Value *argv, int line) { if (argc != 1) vex_error(line, "sqrt() expects 1 argument"); return make_number(sqrt(NUM_ARG(0))); }
static Value native_floor(int argc, Value *argv, int line) { if (argc != 1) vex_error(line, "floor() expects 1 argument"); return make_number(floor(NUM_ARG(0))); }
static Value native_ceil(int argc, Value *argv, int line) { if (argc != 1) vex_error(line, "ceil() expects 1 argument"); return make_number(ceil(NUM_ARG(0))); }
static Value native_abs(int argc, Value *argv, int line) { if (argc != 1) vex_error(line, "abs() expects 1 argument"); return make_number(fabs(NUM_ARG(0))); }
static Value native_pow(int argc, Value *argv, int line) { if (argc != 2) vex_error(line, "pow() expects 2 arguments"); return make_number(pow(NUM_ARG(0), NUM_ARG(1))); }
static Value native_min(int argc, Value *argv, int line) { if (argc != 2) vex_error(line, "min() expects 2 arguments"); double a=NUM_ARG(0), b=NUM_ARG(1); return make_number(a<b?a:b); }
static Value native_max(int argc, Value *argv, int line) { if (argc != 2) vex_error(line, "max() expects 2 arguments"); double a=NUM_ARG(0), b=NUM_ARG(1); return make_number(a>b?a:b); }
static Value native_random(int argc, Value *argv, int line) { (void)argc; (void)argv; (void)line; return make_number((double)rand() / ((double)RAND_MAX + 1.0)); }

static Value native_push(int argc, Value *argv, int line) {
    if (argc != 2 || argv[0].type != VAL_ARRAY) vex_error(line, "push() expects (array, value)");
    array_push(argv[0].as.array, argv[1]);
    return argv[0];
}
static Value native_pop(int argc, Value *argv, int line) {
    if (argc != 1 || argv[0].type != VAL_ARRAY) vex_error(line, "pop() expects (array)");
    ArrayObj *a = argv[0].as.array;
    if (a->count == 0) vex_error(line, "pop() on empty array");
    return a->items[--a->count];
}
static Value native_range(int argc, Value *argv, int line) {
    double start = 0, end, step = 1;
    if (argc == 1) end = NUM_ARG(0);
    else if (argc == 2) { start = NUM_ARG(0); end = NUM_ARG(1); }
    else if (argc == 3) { start = NUM_ARG(0); end = NUM_ARG(1); step = NUM_ARG(2); }
    else { vex_error(line, "range() expects 1 to 3 arguments"); return make_nil(); }
    if (step == 0) vex_error(line, "range() step cannot be 0");
    Value arr = make_array();
    if (step > 0) for (double v = start; v < end; v += step) array_push(arr.as.array, make_number(v));
    else for (double v = start; v > end; v += step) array_push(arr.as.array, make_number(v));
    return arr;
}

static Value native_read_file(int argc, Value *argv, int line) {
    if (argc != 1 || argv[0].type != VAL_STRING) vex_error(line, "read_file() expects (path)");
    char *content = read_file_contents(argv[0].as.string);
    if (!content) return make_nil();
    return make_string_owned(content);
}
static Value native_write_file(int argc, Value *argv, int line) {
    if (argc != 2 || argv[0].type != VAL_STRING) vex_error(line, "write_file() expects (path, content)");
    FILE *f = fopen(argv[0].as.string, "wb");
    if (!f) return make_bool(false);
    char *s = value_to_display_string(argv[1]);
    fputs(s, f);
    free(s);
    fclose(f);
    return make_bool(true);
}
static Value native_append_file(int argc, Value *argv, int line) {
    if (argc != 2 || argv[0].type != VAL_STRING) vex_error(line, "append_file() expects (path, content)");
    FILE *f = fopen(argv[0].as.string, "ab");
    if (!f) return make_bool(false);
    char *s = value_to_display_string(argv[1]);
    fputs(s, f);
    free(s);
    fclose(f);
    return make_bool(true);
}
static Value native_file_exists(int argc, Value *argv, int line) {
    if (argc != 1 || argv[0].type != VAL_STRING) vex_error(line, "file_exists() expects (path)");
    FILE *f = fopen(argv[0].as.string, "rb");
    if (!f) return make_bool(false);
    fclose(f);
    return make_bool(true);
}

static Value native_upper(int argc, Value *argv, int line) {
    if (argc != 1 || argv[0].type != VAL_STRING) vex_error(line, "upper() expects (string)");
    char *s = strdup(argv[0].as.string);
    for (char *c = s; *c; c++) *c = (char)toupper((unsigned char)*c);
    return make_string_owned(s);
}
static Value native_lower(int argc, Value *argv, int line) {
    if (argc != 1 || argv[0].type != VAL_STRING) vex_error(line, "lower() expects (string)");
    char *s = strdup(argv[0].as.string);
    for (char *c = s; *c; c++) *c = (char)tolower((unsigned char)*c);
    return make_string_owned(s);
}
static Value native_split(int argc, Value *argv, int line) {
    if (argc != 2 || argv[0].type != VAL_STRING || argv[1].type != VAL_STRING) vex_error(line, "split() expects (string, sep)");
    Value arr = make_array();
    const char *sep = argv[1].as.string;
    if (sep[0] == '\0') {
        for (const char *c = argv[0].as.string; *c; c++) {
            char buf[2] = { *c, '\0' };
            array_push(arr.as.array, make_string(buf));
        }
        return arr;
    }
    char *copy = strdup(argv[0].as.string);
    char *tok = strtok(copy, sep);
    while (tok) { array_push(arr.as.array, make_string(tok)); tok = strtok(NULL, sep); }
    free(copy);
    return arr;
}
static Value native_join(int argc, Value *argv, int line) {
    if (argc != 2 || argv[0].type != VAL_ARRAY || argv[1].type != VAL_STRING) vex_error(line, "join() expects (array, sep)");
    char *buf = malloc(1); buf[0] = '\0'; int len = 0;
    for (int i = 0; i < argv[0].as.array->count; i++) {
        char *piece = value_to_display_string(argv[0].as.array->items[i]);
        int plen = (int)strlen(piece);
        int seplen = (i > 0) ? (int)strlen(argv[1].as.string) : 0;
        buf = realloc(buf, len + plen + seplen + 1);
        if (i > 0) { memcpy(buf + len, argv[1].as.string, seplen); len += seplen; }
        memcpy(buf + len, piece, plen); len += plen; buf[len] = '\0';
        free(piece);
    }
    return make_string_owned(buf);
}

typedef struct { const char *name; NativeFn fn; } NativeEntry;
static NativeEntry natives[] = {
    {"print", native_print}, {"println", native_println}, {"len", native_len},
    {"type_of", native_type_of}, {"str", native_str}, {"num", native_num},
    {"input", native_input}, {"sqrt", native_sqrt}, {"floor", native_floor},
    {"ceil", native_ceil}, {"abs", native_abs}, {"pow", native_pow},
    {"min", native_min}, {"max", native_max}, {"random", native_random},
    {"push", native_push}, {"pop", native_pop}, {"range", native_range},
    {"read_file", native_read_file}, {"write_file", native_write_file},
    {"append_file", native_append_file}, {"file_exists", native_file_exists},
    {"upper", native_upper}, {"lower", native_lower},
    {"split", native_split}, {"join", native_join},
    {NULL, NULL}
};

/* ============================== Eval ================================= */

static StructDef *lookup_struct(Env *env, const char *name, int line) {
    Value v;
    if (!env_get(env, name, &v) || v.type != VAL_STRUCT_DEF) {
        vex_error(line, "'%s' is not a struct type", name);
    }
    return v.as.structDef;
}

static InstanceObj *as_instance(Value v, int line) {
    if (v.type != VAL_INSTANCE) vex_error(line, "value is not a struct instance (got %s)", value_type_name(v));
    return v.as.instance;
}

static FieldEntry *instance_find_field(InstanceObj *inst, const char *name) {
    for (int i = 0; i < inst->fieldCount; i++)
        if (strcmp(inst->fields[i].name, name) == 0) return &inst->fields[i];
    return NULL;
}

static Value call_function(Value callee, AstNode **argNodes, int argCount, Value *preEvaledArgs, Env *callerEnv, int line);

static Value eval_binary(OpType op, Value l, Value r, int line) {
    if (op == OP_ADD && l.type == VAL_STRING && r.type == VAL_STRING) {
        size_t la = strlen(l.as.string), lb = strlen(r.as.string);
        char *s = malloc(la + lb + 1);
        memcpy(s, l.as.string, la);
        memcpy(s + la, r.as.string, lb + 1);
        return make_string_owned(s);
    }
    if (op == OP_ADD && l.type == VAL_STRING) {
        char *rs = value_to_display_string(r);
        char *out = malloc(strlen(l.as.string) + strlen(rs) + 1);
        strcpy(out, l.as.string); strcat(out, rs);
        free(rs);
        return make_string_owned(out);
    }
    if (op == OP_EQ) return make_bool(value_equals(l, r));
    if (op == OP_NEQ) return make_bool(!value_equals(l, r));

    if (l.type != VAL_NUMBER || r.type != VAL_NUMBER) {
        vex_error(line, "operands must be numbers (got %s and %s)", value_type_name(l), value_type_name(r));
    }
    double a = l.as.number, b = r.as.number;
    switch (op) {
        case OP_ADD: return make_number(a + b);
        case OP_SUB: return make_number(a - b);
        case OP_MUL: return make_number(a * b);
        case OP_DIV:
            if (b == 0) vex_error(line, "division by zero");
            return make_number(a / b);
        case OP_MOD:
            if (b == 0) vex_error(line, "modulo by zero");
            return make_number(fmod(a, b));
        case OP_LT: return make_bool(a < b);
        case OP_LTE: return make_bool(a <= b);
        case OP_GT: return make_bool(a > b);
        case OP_GTE: return make_bool(a >= b);
        default: break;
    }
    vex_error(line, "invalid binary operator");
    return make_nil();
}

static Value eval_expr(AstNode *n, Env *env) {
    switch (n->type) {
        case EXPR_NUMBER: return make_number(n->as.number);
        case EXPR_STRING: return make_string(n->as.string);
        case EXPR_BOOL: return make_bool(n->as.boolean);
        case EXPR_NIL: return make_nil();
        case EXPR_IDENT: {
            Value v;
            if (!env_get(env, n->as.string, &v)) vex_error(n->line, "undefined variable '%s'", n->as.string);
            return v;
        }
        case EXPR_ARRAY: {
            Value arr = make_array();
            for (int i = 0; i < n->as.array.count; i++)
                array_push(arr.as.array, eval_expr(n->as.array.items[i], env));
            return arr;
        }
        case EXPR_STRUCT_LIT: {
            StructDef *def = lookup_struct(env, n->as.structLit.structName, n->line);
            InstanceObj *inst = calloc(1, sizeof(InstanceObj));
            inst->def = def;
            inst->fieldCount = def->fieldCount;
            inst->cap = def->fieldCount;
            inst->fields = calloc(def->fieldCount, sizeof(FieldEntry));
            for (int i = 0; i < def->fieldCount; i++) {
                inst->fields[i].name = def->fields[i];
                inst->fields[i].value = make_nil();
            }
            for (int i = 0; i < n->as.structLit.count; i++) {
                const char *fname = n->as.structLit.fieldNames[i];
                FieldEntry *fe = instance_find_field(inst, fname);
                if (!fe) vex_error(n->line, "struct '%s' has no field '%s'", def->name, fname);
                fe->value = eval_expr(n->as.structLit.fieldValues[i], env);
            }
            Value v; v.type = VAL_INSTANCE; v.as.instance = inst;
            return v;
        }
        case EXPR_FUNC: {
            FunctionObj *fo = malloc(sizeof(FunctionObj));
            fo->name = NULL;
            fo->params = n->as.func.params;
            fo->paramCount = n->as.func.paramCount;
            fo->body = n->as.func.body;
            fo->closure = env;
            Value v; v.type = VAL_FUNCTION; v.as.function = fo;
            return v;
        }
        case EXPR_UNARY: {
            Value operand = eval_expr(n->as.unary.operand, env);
            if (n->as.unary.op == OP_NOT) return make_bool(!value_truthy(operand));
            if (n->as.unary.op == OP_NEG) {
                if (operand.type != VAL_NUMBER) vex_error(n->line, "unary '-' requires a number");
                return make_number(-operand.as.number);
            }
            vex_error(n->line, "invalid unary operator");
            return make_nil();
        }
        case EXPR_BINARY: {
            Value l = eval_expr(n->as.binary.left, env);
            Value r = eval_expr(n->as.binary.right, env);
            return eval_binary(n->as.binary.op, l, r, n->line);
        }
        case EXPR_LOGICAL: {
            Value l = eval_expr(n->as.logical.left, env);
            if (n->as.logical.op == OP_AND) {
                if (!value_truthy(l)) return l;
                return eval_expr(n->as.logical.right, env);
            } else {
                if (value_truthy(l)) return l;
                return eval_expr(n->as.logical.right, env);
            }
        }
        case EXPR_ASSIGN: {
            Value val = eval_expr(n->as.assign.value, env);
            AstNode *target = n->as.assign.target;
            if (target->type == EXPR_IDENT) {
                if (!env_set(env, target->as.string, val))
                    vex_error(n->line, "undefined variable '%s' (use 'let' to declare it)", target->as.string);
            } else if (target->type == EXPR_INDEX) {
                Value obj = eval_expr(target->as.index.object, env);
                Value idxv = eval_expr(target->as.index.index, env);
                if (obj.type != VAL_ARRAY) vex_error(n->line, "cannot index into %s", value_type_name(obj));
                if (idxv.type != VAL_NUMBER) vex_error(n->line, "array index must be a number");
                int idx = (int)idxv.as.number;
                ArrayObj *a = obj.as.array;
                if (idx == a->count) array_push(a, val);
                else if (idx >= 0 && idx < a->count) a->items[idx] = val;
                else vex_error(n->line, "array index %d out of bounds (len %d)", idx, a->count);
            } else if (target->type == EXPR_FIELD) {
                Value obj = eval_expr(target->as.field.object, env);
                InstanceObj *inst = as_instance(obj, n->line);
                FieldEntry *fe = instance_find_field(inst, target->as.field.name);
                if (!fe) vex_error(n->line, "struct '%s' has no field '%s'", inst->def->name, target->as.field.name);
                fe->value = val;
            } else {
                vex_error(n->line, "invalid assignment target");
            }
            return val;
        }
        case EXPR_CALL: {
            Value callee = eval_expr(n->as.call.callee, env);
            /* give named functions a friendlier name if unset (best-effort) */
            return call_function(callee, n->as.call.args, n->as.call.argCount, NULL, env, n->line);
        }
        case EXPR_INDEX: {
            Value obj = eval_expr(n->as.index.object, env);
            Value idxv = eval_expr(n->as.index.index, env);
            if (idxv.type != VAL_NUMBER) vex_error(n->line, "index must be a number");
            int idx = (int)idxv.as.number;
            if (obj.type == VAL_ARRAY) {
                if (idx < 0 || idx >= obj.as.array->count) vex_error(n->line, "array index %d out of bounds (len %d)", idx, obj.as.array->count);
                return obj.as.array->items[idx];
            }
            if (obj.type == VAL_STRING) {
                int slen = (int)strlen(obj.as.string);
                if (idx < 0 || idx >= slen) vex_error(n->line, "string index %d out of bounds (len %d)", idx, slen);
                char buf[2] = { obj.as.string[idx], '\0' };
                return make_string(buf);
            }
            vex_error(n->line, "cannot index into %s", value_type_name(obj));
            return make_nil();
        }
        case EXPR_FIELD: {
            Value obj = eval_expr(n->as.field.object, env);
            InstanceObj *inst = as_instance(obj, n->line);
            FieldEntry *fe = instance_find_field(inst, n->as.field.name);
            if (!fe) vex_error(n->line, "struct '%s' has no field '%s'", inst->def->name, n->as.field.name);
            return fe->value;
        }
        default:
            vex_error(n->line, "unhandled expression node");
            return make_nil();
    }
}

static Value call_function(Value callee, AstNode **argNodes, int argCount, Value *preEvaledArgs, Env *callerEnv, int line) {
    Value *args = malloc(sizeof(Value) * (argCount > 0 ? argCount : 1));
    for (int i = 0; i < argCount; i++)
        args[i] = preEvaledArgs ? preEvaledArgs[i] : eval_expr(argNodes[i], callerEnv);

    Value result = make_nil();
    if (callee.type == VAL_NATIVE) {
        result = callee.as.native(argCount, args, line);
    } else if (callee.type == VAL_FUNCTION) {
        FunctionObj *fo = callee.as.function;
        if (argCount != fo->paramCount)
            vex_error(line, "function '%s' expects %d argument(s), got %d",
                      fo->name ? fo->name : "<anonymous>", fo->paramCount, argCount);
        Env *callEnv = env_new(fo->closure);
        for (int i = 0; i < fo->paramCount; i++) env_define(callEnv, fo->params[i], args[i]);
        ExecResult r = exec_block(fo->body, callEnv);
        if (r.sig == SIG_RETURN) result = r.value;
        else result = make_nil();
    } else {
        vex_error(line, "value of type %s is not callable", value_type_name(callee));
    }
    free(args);
    return result;
}

/* ============================= Statements ============================= */

static ExecResult exec_stmt(AstNode *n, Env *env) {
    ExecResult none = { SIG_NONE, make_nil() };
    switch (n->type) {
        case STMT_EXPR:
            eval_expr(n->as.exprStmt.expr, env);
            return none;
        case STMT_LET: {
            Value v = n->as.let.init ? eval_expr(n->as.let.init, env) : make_nil();
            env_define(env, n->as.let.name, v);
            return none;
        }
        case STMT_FN: {
            FunctionObj *fo = malloc(sizeof(FunctionObj));
            fo->name = n->as.fn.name;
            fo->params = n->as.fn.params;
            fo->paramCount = n->as.fn.paramCount;
            fo->body = n->as.fn.body;
            fo->closure = env;
            Value v; v.type = VAL_FUNCTION; v.as.function = fo;
            env_define(env, n->as.fn.name, v);
            return none;
        }
        case STMT_STRUCT: {
            StructDef *def = malloc(sizeof(StructDef));
            def->name = n->as.structDecl.name;
            def->fields = n->as.structDecl.fields;
            def->fieldCount = n->as.structDecl.fieldCount;
            Value v; v.type = VAL_STRUCT_DEF; v.as.structDef = def;
            env_define(env, n->as.structDecl.name, v);
            return none;
        }
        case STMT_IF: {
            Value cond = eval_expr(n->as.ifStmt.cond, env);
            if (value_truthy(cond)) {
                Env *scope = env_new(env);
                return exec_block(n->as.ifStmt.thenBranch, scope);
            } else if (n->as.ifStmt.elseBranch) {
                if (n->as.ifStmt.elseBranch->type == STMT_BLOCK) {
                    Env *scope = env_new(env);
                    return exec_block(n->as.ifStmt.elseBranch, scope);
                }
                return exec_stmt(n->as.ifStmt.elseBranch, env);
            }
            return none;
        }
        case STMT_WHILE: {
            while (value_truthy(eval_expr(n->as.whileStmt.cond, env))) {
                Env *scope = env_new(env);
                ExecResult r = exec_block(n->as.whileStmt.body, scope);
                if (r.sig == SIG_BREAK) break;
                if (r.sig == SIG_RETURN) return r;
                /* SIG_CONTINUE and SIG_NONE just fall through to next iteration */
            }
            return none;
        }
        case STMT_FOR: {
            Value iterable = eval_expr(n->as.forStmt.iterable, env);
            if (iterable.type != VAL_ARRAY) vex_error(n->line, "for-in requires an array (got %s)", value_type_name(iterable));
            ArrayObj *arr = iterable.as.array;
            for (int i = 0; i < arr->count; i++) {
                Env *scope = env_new(env);
                env_define(scope, n->as.forStmt.varName, arr->items[i]);
                ExecResult r = exec_block(n->as.forStmt.body, scope);
                if (r.sig == SIG_BREAK) break;
                if (r.sig == SIG_RETURN) return r;
            }
            return none;
        }
        case STMT_RETURN: {
            ExecResult r = { SIG_RETURN, n->as.returnStmt.value ? eval_expr(n->as.returnStmt.value, env) : make_nil() };
            return r;
        }
        case STMT_BREAK: { ExecResult r = { SIG_BREAK, make_nil() }; return r; }
        case STMT_CONTINUE: { ExecResult r = { SIG_CONTINUE, make_nil() }; return r; }
        case STMT_BLOCK: {
            Env *scope = env_new(env);
            return exec_block(n, scope);
        }
        case STMT_IMPORT: {
            char *resolved = resolve_import_path(g_current_dir, n->as.importStmt.path);
            if (already_imported(resolved)) { free(resolved); return none; }
            mark_imported(resolved);

            char *content = read_file_contents(resolved);
            if (!content) vex_error(n->line, "cannot open imported file '%s'", resolved);

            TokenList toks = lex(content);
            AstNode *importedProgram = parse(toks, resolved);

            char *newDir = dirname_of(resolved);
            char *savedDir = g_current_dir;
            const char *savedFile = g_filename;
            g_current_dir = newDir;
            g_filename = resolved;

            /* Declarations from the imported file land directly in the
               importing scope (like a header include), not a child scope,
               so functions/structs defined in a .vh become visible here. */
            for (int i = 0; i < importedProgram->as.block.count; i++) {
                ExecResult r = exec_stmt(importedProgram->as.block.stmts[i], env);
                if (r.sig == SIG_RETURN) break;
            }

            g_current_dir = savedDir;
            g_filename = savedFile;
            free(newDir);
            free(content);
            return none;
        }
        default:
            vex_error(n->line, "unhandled statement node");
            return none;
    }
}

void interpret_program(AstNode *program, const char *scriptPath) {
    g_filename = scriptPath;
    g_current_dir = dirname_of(scriptPath);
    mark_imported(scriptPath); /* a script can't import itself */
    srand((unsigned)time(NULL));
    Env *global = env_new(NULL);
    for (int i = 0; natives[i].name; i++) {
        Value v; v.type = VAL_NATIVE; v.as.native = natives[i].fn;
        env_define(global, natives[i].name, v);
    }
    for (int i = 0; i < program->as.block.count; i++) {
        ExecResult r = exec_stmt(program->as.block.stmts[i], global);
        if (r.sig == SIG_RETURN) return; /* top-level return just ends the script */
    }
}

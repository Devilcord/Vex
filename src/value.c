#include "vex.h"

Value make_nil(void) { Value v; v.type = VAL_NIL; return v; }
Value make_bool(bool b) { Value v; v.type = VAL_BOOL; v.as.boolean = b; return v; }
Value make_number(double n) { Value v; v.type = VAL_NUMBER; v.as.number = n; return v; }

Value make_string(const char *s) {
    Value v; v.type = VAL_STRING; v.as.string = strdup(s ? s : "");
    return v;
}
Value make_string_owned(char *s) {
    Value v; v.type = VAL_STRING; v.as.string = s;
    return v;
}

Value make_array(void) {
    Value v; v.type = VAL_ARRAY;
    v.as.array = calloc(1, sizeof(ArrayObj));
    return v;
}

void array_push(ArrayObj *arr, Value val) {
    if (arr->count >= arr->cap) {
        arr->cap = arr->cap ? arr->cap * 2 : 4;
        arr->items = realloc(arr->items, sizeof(Value) * arr->cap);
    }
    arr->items[arr->count++] = val;
}

bool value_truthy(Value v) {
    switch (v.type) {
        case VAL_NIL: return false;
        case VAL_BOOL: return v.as.boolean;
        case VAL_NUMBER: return v.as.number != 0;
        case VAL_STRING: return v.as.string[0] != '\0';
        case VAL_ARRAY: return v.as.array->count != 0;
        default: return true;
    }
}

bool value_equals(Value a, Value b) {
    if (a.type != b.type) {
        if ((a.type == VAL_NIL && b.type == VAL_NIL)) return true;
        return false;
    }
    switch (a.type) {
        case VAL_NIL: return true;
        case VAL_BOOL: return a.as.boolean == b.as.boolean;
        case VAL_NUMBER: return a.as.number == b.as.number;
        case VAL_STRING: return strcmp(a.as.string, b.as.string) == 0;
        case VAL_ARRAY: return a.as.array == b.as.array;
        case VAL_INSTANCE: return a.as.instance == b.as.instance;
        case VAL_STRUCT_DEF: return a.as.structDef == b.as.structDef;
        case VAL_FUNCTION: return a.as.function == b.as.function;
        case VAL_NATIVE: return a.as.native == b.as.native;
        default: return false;
    }
}

const char *value_type_name(Value v) {
    switch (v.type) {
        case VAL_NIL: return "nil";
        case VAL_BOOL: return "bool";
        case VAL_NUMBER: return "number";
        case VAL_STRING: return "string";
        case VAL_ARRAY: return "array";
        case VAL_STRUCT_DEF: return "struct_def";
        case VAL_INSTANCE: return v.as.instance->def->name;
        case VAL_FUNCTION: return "function";
        case VAL_NATIVE: return "native_function";
    }
    return "unknown";
}

static void sb_append(char **buf, int *len, int *cap, const char *s) {
    int slen = (int)strlen(s);
    if (*len + slen + 1 > *cap) {
        *cap = (*len + slen + 1) * 2;
        *buf = realloc(*buf, *cap);
    }
    memcpy(*buf + *len, s, slen + 1);
    *len += slen;
}

static void value_to_display_inner(Value v, char **buf, int *len, int *cap) {
    char tmp[64];
    switch (v.type) {
        case VAL_NIL: sb_append(buf, len, cap, "nil"); break;
        case VAL_BOOL: sb_append(buf, len, cap, v.as.boolean ? "true" : "false"); break;
        case VAL_NUMBER: {
            double n = v.as.number;
            if (n == (long long)n && fabs(n) < 1e15) snprintf(tmp, sizeof(tmp), "%lld", (long long)n);
            else snprintf(tmp, sizeof(tmp), "%g", n);
            sb_append(buf, len, cap, tmp);
            break;
        }
        case VAL_STRING: sb_append(buf, len, cap, v.as.string); break;
        case VAL_ARRAY: {
            sb_append(buf, len, cap, "[");
            for (int i = 0; i < v.as.array->count; i++) {
                if (i > 0) sb_append(buf, len, cap, ", ");
                Value item = v.as.array->items[i];
                if (item.type == VAL_STRING) {
                    sb_append(buf, len, cap, "\"");
                    sb_append(buf, len, cap, item.as.string);
                    sb_append(buf, len, cap, "\"");
                } else {
                    value_to_display_inner(item, buf, len, cap);
                }
            }
            sb_append(buf, len, cap, "]");
            break;
        }
        case VAL_INSTANCE: {
            sb_append(buf, len, cap, v.as.instance->def->name);
            sb_append(buf, len, cap, " { ");
            for (int i = 0; i < v.as.instance->fieldCount; i++) {
                if (i > 0) sb_append(buf, len, cap, ", ");
                sb_append(buf, len, cap, v.as.instance->fields[i].name);
                sb_append(buf, len, cap, ": ");
                value_to_display_inner(v.as.instance->fields[i].value, buf, len, cap);
            }
            sb_append(buf, len, cap, " }");
            break;
        }
        case VAL_STRUCT_DEF: sb_append(buf, len, cap, "<struct "); sb_append(buf, len, cap, v.as.structDef->name); sb_append(buf, len, cap, ">"); break;
        case VAL_FUNCTION: sb_append(buf, len, cap, "<fn "); sb_append(buf, len, cap, v.as.function->name ? v.as.function->name : "anonymous"); sb_append(buf, len, cap, ">"); break;
        case VAL_NATIVE: sb_append(buf, len, cap, "<native fn>"); break;
    }
}

char *value_to_display_string(Value v) {
    char *buf = NULL; int len = 0, cap = 0;
    value_to_display_inner(v, &buf, &len, &cap);
    if (!buf) buf = strdup("");
    return buf;
}

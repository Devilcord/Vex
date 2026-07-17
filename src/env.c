#include "vex.h"

Env *env_new(Env *parent) {
    Env *e = malloc(sizeof(Env));
    e->entries = NULL;
    e->parent = parent;
    return e;
}

void env_define(Env *env, const char *name, Value v) {
    /* if already defined in THIS scope, overwrite (allows redeclare in same block) */
    for (EnvEntry *e = env->entries; e; e = e->next) {
        if (strcmp(e->name, name) == 0) { e->value = v; return; }
    }
    EnvEntry *entry = malloc(sizeof(EnvEntry));
    entry->name = strdup(name);
    entry->value = v;
    entry->next = env->entries;
    env->entries = entry;
}

bool env_get(Env *env, const char *name, Value *out) {
    for (Env *e = env; e; e = e->parent) {
        for (EnvEntry *entry = e->entries; entry; entry = entry->next) {
            if (strcmp(entry->name, name) == 0) { *out = entry->value; return true; }
        }
    }
    return false;
}

bool env_set(Env *env, const char *name, Value v) {
    for (Env *e = env; e; e = e->parent) {
        for (EnvEntry *entry = e->entries; entry; entry = entry->next) {
            if (strcmp(entry->name, name) == 0) { entry->value = v; return true; }
        }
    }
    return false;
}

#ifndef SVEN_CACHE_H
#define SVEN_CACHE_H

#include "ast.h"

typedef struct {
    const char *directory;
    const char *env_hash;
    int checked_functions, cached_functions;
} VerifyCache;

char *cache_env_hash(const Program *program);
char *cache_verify_key(const char *env_hash, const char *kind, const Func *func);
char *cache_named_key(const char *env_hash, const char *kind, const char *name);
char *cache_codegen_key(const char *env_hash, const Func *func, bool release);
char *cache_id(const char *text);
char *cache_subdir(const char *root, const char *name);
bool cache_verify_load(const char *dir, const char *key, int *refinement, int *separation);
void cache_verify_save(const char *dir, const char *key, int refinement, int separation);

#endif

#include "cache.h"

#include "common.h"
#include "package.h"

static void hash_text(Sha256 *ctx, const char *text) {
    if (!text) text = "";
    uint64_t len = strlen(text);
    sha256_update(ctx, &len, sizeof len);
    sha256_update(ctx, text, len);
}

static void hash_uint(Sha256 *ctx, uint64_t value) {
    char digits[32];
    snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    hash_text(ctx, digits);
}

static char *hash_finish(Sha256 *ctx) {
    char *hex = xalloc(65);
    sha256_hex(ctx, hex);
    return hex;
}

static void hash_type(Sha256 *ctx, const Type *type) {
    if (!type) {
        hash_text(ctx, "<null_type>");
        return;
    }
    hash_uint(ctx, (uint64_t)type->kind);
    hash_uint(ctx, (uint64_t)type->bits);
    hash_uint(ctx, type->len);
    hash_uint(ctx, type->nullable);
    hash_uint(ctx, type->is_const);
    if (type->sd) hash_text(ctx, type->sd->name);
    if (type->ed) hash_text(ctx, type->ed->name);
    if (type->refine) hash_text(ctx, type->refine->name);
    if (type->elem) hash_type(ctx, type->elem);
}

static void hash_expr(Sha256 *ctx, const Expr *e);

static void hash_expr_list(Sha256 *ctx, const Vec *items) {
    hash_uint(ctx, (uint64_t)items->len);
    for (int i = 0; i < items->len; i++) hash_expr(ctx, items->items[i]);
}

static void hash_string_list(Sha256 *ctx, const Vec *items) {
    hash_uint(ctx, (uint64_t)items->len);
    for (int i = 0; i < items->len; i++) hash_text(ctx, items->items[i]);
}

static void hash_expr(Sha256 *ctx, const Expr *e) {
    if (!e) {
        hash_text(ctx, "<null_expr>");
        return;
    }
    hash_uint(ctx, (uint64_t)e->kind);
    hash_uint(ctx, (uint64_t)e->op);
    hash_type(ctx, e->type);
    hash_uint(ctx, e->int_value);
    uint64_t float_bits;
    memcpy(&float_bits, &e->float_value, sizeof float_bits);
    hash_uint(ctx, float_bits);
    hash_uint(ctx, (uint64_t)e->str_len);
    hash_uint(ctx, (uint64_t)e->index);
    hash_uint(ctx, e->is_move);
    hash_uint(ctx, e->newline);
    hash_uint(ctx, e->is_char);
    hash_text(ctx, e->name);
    if (e->var) {
        hash_text(ctx, e->var->name);
        hash_uint(ctx, (uint64_t)e->var->id);
    }
    if (e->func) hash_text(ctx, e->func->full_name);
    if (e->variant) {
        hash_text(ctx, e->variant->name);
        hash_uint(ctx, (uint64_t)e->variant->value);
    }
    hash_expr(ctx, e->lhs);
    hash_expr(ctx, e->rhs);
    hash_expr(ctx, e->third);
    hash_expr_list(ctx, &e->args);
    hash_string_list(ctx, &e->names);
}

static void hash_stmt(Sha256 *ctx, const Stmt *s);

static void hash_stmt_list(Sha256 *ctx, const Vec *stmts) {
    hash_uint(ctx, (uint64_t)stmts->len);
    for (int i = 0; i < stmts->len; i++) hash_stmt(ctx, stmts->items[i]);
}

static void hash_stmt(Sha256 *ctx, const Stmt *s) {
    if (!s) {
        hash_text(ctx, "<null_stmt>");
        return;
    }
    hash_uint(ctx, (uint64_t)s->kind);
    hash_uint(ctx, (uint64_t)s->op);
    hash_expr(ctx, s->expr);
    hash_expr(ctx, s->target);
    hash_expr(ctx, s->upper);
    hash_stmt_list(ctx, &s->body);
    hash_stmt(ctx, s->then_branch);
    hash_stmt(ctx, s->else_branch);
    if (s->var) {
        hash_text(ctx, s->var->name);
        hash_uint(ctx, (uint64_t)s->var->id);
        hash_uint(ctx, s->var->by_ref);
        hash_uint(ctx, s->var->is_const);
        hash_type(ctx, s->var->type);
    }
    hash_expr_list(ctx, &s->invariants);
    hash_expr(ctx, s->decreases);
    hash_uint(ctx, (uint64_t)s->arms.len);
    for (int i = 0; i < s->arms.len; i++) {
        const Arm *arm = s->arms.items[i];
        hash_text(ctx, arm->pattern ? arm->pattern->name : NULL);
        hash_text(ctx, arm->variant ? arm->variant->name : NULL);
        hash_uint(ctx, (uint64_t)arm->value);
        hash_uint(ctx, arm->wildcard);
        hash_uint(ctx, (uint64_t)arm->binds.len);
        for (int j = 0; j < arm->binds.len; j++) {
            const Var *bind = arm->binds.items[j];
            hash_text(ctx, bind->name);
            hash_type(ctx, bind->type);
        }
        hash_stmt(ctx, arm->body);
    }
}

static void hash_func_params(Sha256 *ctx, const Func *func) {
    hash_uint(ctx, (uint64_t)func->params.len);
    for (int i = 0; i < func->params.len; i++) {
        const Var *param = func->params.items[i];
        hash_text(ctx, param->name);
        hash_uint(ctx, (uint64_t)param->id);
        hash_uint(ctx, param->by_ref);
        hash_uint(ctx, param->is_const);
        hash_type(ctx, param->type);
        hash_expr(ctx, param->where);
    }
}

static void hash_func_contract(Sha256 *ctx, const Func *func) {
    hash_text(ctx, func->name);
    hash_text(ctx, func->full_name);
    hash_uint(ctx, func->is_extern);
    hash_uint(ctx, func->is_static);
    hash_uint(ctx, func->const_method);
    hash_uint(ctx, func->is_predicate);
    hash_uint(ctx, func->diverges);
    hash_uint(ctx, (uint64_t)func->component);
    hash_text(ctx, func->owner ? func->owner->name : NULL);
    hash_type(ctx, func->ret);
    if (func->result) {
        hash_text(ctx, func->result->name);
        hash_uint(ctx, (uint64_t)func->result->id);
        hash_type(ctx, func->result->type);
    }
    hash_func_params(ctx, func);
    hash_expr_list(ctx, &func->preconds);
    hash_expr_list(ctx, &func->postconds);
    hash_expr(ctx, func->decreases);
    if (func->is_predicate) hash_expr(ctx, func->assertion);
}

static void hash_func_body(Sha256 *ctx, const Func *func) {
    hash_stmt(ctx, func->body);
}

static void hash_decl(Sha256 *ctx, const Decl *decl) {
    hash_uint(ctx, (uint64_t)decl->kind);
    hash_text(ctx, decl->name);
    hash_text(ctx, decl->full_name);
    hash_text(ctx, decl->ns);
    hash_uint(ctx, decl->is_private);
    hash_uint(ctx, (uint64_t)decl->generics.len);
    for (int i = 0; i < decl->generics.len; i++) hash_text(ctx, decl->generics.items[i]);
    if (decl->kind == DECL_STRUCT) {
        const StructDecl *sd = decl->node;
        hash_uint(ctx, (uint64_t)sd->fields.len);
        for (int i = 0; i < sd->fields.len; i++) {
            const Field *field = sd->fields.items[i];
            hash_text(ctx, field->name);
            hash_type(ctx, field->type);
            hash_expr(ctx, field->where);
        }
        hash_expr_list(ctx, &sd->invariants);
    } else if (decl->kind == DECL_ENUM) {
        const EnumDecl *ed = decl->node;
        hash_uint(ctx, (uint64_t)ed->variants.len);
        for (int i = 0; i < ed->variants.len; i++) {
            const Variant *variant = ed->variants.items[i];
            hash_text(ctx, variant->name);
            hash_uint(ctx, (uint64_t)variant->value);
            hash_expr(ctx, variant->value_expr);
            hash_uint(ctx, (uint64_t)variant->types.len);
            for (int j = 0; j < variant->types.len; j++) hash_type(ctx, variant->types.items[j]);
        }
    } else if (decl->kind == DECL_ALIAS) {
        hash_type(ctx, decl->type);
        hash_expr(ctx, decl->where);
    } else if (decl->kind == DECL_CONST) {
        hash_type(ctx, decl->type);
        hash_uint(ctx, (uint64_t)decl->const_value);
        hash_expr(ctx, decl->value);
    }
}

char *cache_env_hash(const Program *program) {
    Sha256 ctx;
    sha256_init(&ctx);
    hash_text(&ctx, "sven-cache-v1");
    hash_text(&ctx, SVEN_VERSION);
    hash_uint(&ctx, (uint64_t)program->modules.len);
    for (int i = 0; i < program->modules.len; i++) {
        const Module *module = program->modules.items[i];
        hash_text(&ctx, module->source.path);
        hash_text(&ctx, module->lib);
        hash_uint(&ctx, (uint64_t)module->granted.len);
        for (int j = 0; j < module->granted.len; j++) hash_text(&ctx, module->granted.items[j]);
    }
    hash_uint(&ctx, (uint64_t)program->decls.len);
    for (int i = 0; i < program->decls.len; i++) {
        const Decl *decl = program->decls.items[i];
        if (decl->kind != DECL_FUNC) hash_decl(&ctx, decl);
    }
    hash_uint(&ctx, (uint64_t)program->funcs.len);
    for (int i = 0; i < program->funcs.len; i++) hash_func_contract(&ctx, program->funcs.items[i]);
    return hash_finish(&ctx);
}

char *cache_verify_key(const char *env_hash, const char *kind, const Func *func) {
    Sha256 ctx;
    sha256_init(&ctx);
    hash_text(&ctx, env_hash);
    hash_text(&ctx, kind);
    hash_func_contract(&ctx, func);
    hash_func_body(&ctx, func);
    return hash_finish(&ctx);
}

char *cache_named_key(const char *env_hash, const char *kind, const char *name) {
    Sha256 ctx;
    sha256_init(&ctx);
    hash_text(&ctx, env_hash);
    hash_text(&ctx, kind);
    hash_text(&ctx, name);
    return hash_finish(&ctx);
}

char *cache_codegen_key(const char *env_hash, const Func *func, bool release) {
    Sha256 ctx;
    sha256_init(&ctx);
    hash_text(&ctx, env_hash);
    hash_text(&ctx, "codegen");
    hash_uint(&ctx, release);
    hash_func_contract(&ctx, func);
    hash_func_body(&ctx, func);
    return hash_finish(&ctx);
}

char *cache_id(const char *text) {
    Sha256 ctx;
    sha256_init(&ctx);
    hash_text(&ctx, text);
    return hash_finish(&ctx);
}

char *cache_subdir(const char *root, const char *name) {
    char *path = path_join(root, name);
    make_dirs(path);
    return path;
}

bool cache_verify_load(const char *dir, const char *key, int *refinement, int *separation) {
    char *path = str_format("%s/%s.ok", dir, key);
    char *text = read_text(path);
    if (!text) return false;
    int r = 0, s = 0;
    if (sscanf(text, "%d %d", &r, &s) != 2) return false;
    *refinement = r;
    *separation = s;
    return true;
}

void cache_verify_save(const char *dir, const char *key, int refinement, int separation) {
    make_dirs(dir);
    char *path = str_format("%s/%s.ok", dir, key);
    write_text(path, str_format("%d %d\n", refinement, separation));
}

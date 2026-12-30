#include <stdarg.h>

#include "verify.h"

Term type_bound(Type *type, bool upper) {
    __int128 one = 1;
    __int128 value = upper ? (one << (type->bits - type->is_signed)) - 1
                     : type->is_signed ? -(one << (type->bits - 1))
                                       : 0;
    bool negative = value < 0;
    unsigned __int128 rest = negative ? -value : value;
    char digits[48];
    int pos = sizeof digits - 1;
    digits[pos] = 0;
    do digits[--pos] = '0' + (int)(rest % 10);
    while (rest /= 10);
    Term term = term_number(digits + pos);
    return negative ? term_neg(term) : term;
}

static Term in_range(Term value, Type *type) {
    return t_and(t_le(type_bound(type, false), value), t_le(value, type_bound(type, true)));
}

static const char *op_text(Op op) {
    switch (op) {
    case OP_ADD: return "+";
    case OP_SUB: return "-";
    case OP_MUL: return "*";
    case OP_DIV: return "/";
    case OP_REM: return "%";
    case OP_WADD: return "+%";
    case OP_WSUB: return "-%";
    case OP_WMUL: return "*%";
    case OP_SHL: return "<<";
    case OP_SHR: return ">>";
    case OP_AND: return "&";
    case OP_OR: return "|";
    case OP_XOR: return "^";
    case OP_EQ: return "==";
    case OP_NE: return "!=";
    case OP_LT: return "<";
    case OP_LE: return "<=";
    case OP_GT: return ">";
    case OP_GE: return ">=";
    case OP_LAND: return "&&";
    case OP_LOR: return "||";
    case OP_IMPLIES: return "==>";
    case OP_NEG: return "-";
    case OP_NOT: return "!";
    case OP_BNOT: return "~";
    default: return "?";
    }
}

static int op_precedence(Op op) {
    switch (op) {
    case OP_IMPLIES: return 1;
    case OP_LOR: return 2;
    case OP_LAND: return 3;
    case OP_OR: return 4;
    case OP_XOR: return 5;
    case OP_AND: return 6;
    case OP_EQ:
    case OP_NE: return 7;
    case OP_LT:
    case OP_LE:
    case OP_GT:
    case OP_GE: return 8;
    case OP_SHL:
    case OP_SHR: return 9;
    case OP_ADD:
    case OP_SUB:
    case OP_WADD:
    case OP_WSUB: return 10;
    case OP_MUL:
    case OP_DIV:
    case OP_REM:
    case OP_WMUL: return 11;
    default: return 12;
    }
}

static char *expr_text_prec(const Expr *e, int parent);

static char *expr_list_text(const Vec *items) {
    char *text = str_format("");
    for (int i = 0; i < items->len; i++) {
        if (i) text = str_format("%s, ", text);
        text = str_format("%s%s", text, expr_text_prec(items->items[i], 0));
    }
    return text;
}

static char *expr_text_prec(const Expr *e, int parent) {
    if (!e) return str_format("value");
    switch (e->kind) {
    case EX_VAR: return str_format("%s", e->var ? e->var->name : "value");
    case EX_NAME: return str_format("%s", e->name ? e->name : "value");
    case EX_INT: return str_format("%lld", (long long)e->int_value);
    case EX_FLOAT: return str_format("%g", e->float_value);
    case EX_BOOL: return str_format("%s", e->int_value ? "true" : "false");
    case EX_NULL: return str_format("null");
    case EX_STR: return str_format("string");
    case EX_DEREF: {
        char *inner = expr_text_prec(e->lhs, 12);
        return str_format("*%s", inner);
    }
    case EX_ADDR: return str_format("&%s", expr_text_prec(e->lhs, 12));
    case EX_FIELD: {
        const Expr *base_expr = e->lhs;
        if (base_expr && base_expr->kind == EX_DEREF && base_expr->lhs && base_expr->lhs->type &&
            base_expr->lhs->type->kind == TY_RAW)
            base_expr = base_expr->lhs;
        char *base = expr_text_prec(base_expr, 13);
        return str_format("%s.%s", base, e->name);
    }
    case EX_LEN: {
        char *base = expr_text_prec(e->lhs, 13);
        return str_format("%s.len", base);
    }
    case EX_INDEX: {
        char *base = expr_text_prec(e->lhs, 13), *index = expr_text_prec(e->rhs, 0);
        return str_format("%s[%s]", base, index);
    }
    case EX_SLICE: {
        char *base = expr_text_prec(e->lhs, 13);
        char *lo = e->rhs ? expr_text_prec(e->rhs, 0) : str_format("");
        char *hi = e->third ? expr_text_prec(e->third, 0) : str_format("");
        return str_format("%s[%s..%s]", base, lo, hi);
    }
    case EX_BINARY: {
        int prec = op_precedence(e->op);
        bool right_assoc = e->op == OP_IMPLIES;
        char *lhs = expr_text_prec(e->lhs, prec + (right_assoc ? 1 : 0));
        char *rhs = expr_text_prec(e->rhs, prec + (right_assoc ? 0 : 1));
        char *text = str_format("%s %s %s", lhs, op_text(e->op), rhs);
        return prec < parent ? str_format("(%s)", text) : text;
    }
    case EX_UNARY: {
        char *inner = expr_text_prec(e->lhs, 12);
        char *text = str_format("%s%s", op_text(e->op), inner);
        return 12 < parent ? str_format("(%s)", text) : text;
    }
    case EX_CAST: return expr_text_prec(e->lhs, parent);
    case EX_TERNARY: {
        char *text = str_format("%s ? %s : %s", expr_text_prec(e->lhs, 0), expr_text_prec(e->rhs, 0),
                                expr_text_prec(e->third, 0));
        return 1 < parent ? str_format("(%s)", text) : text;
    }
    case EX_OLD: return str_format("old(%s)", expr_text_prec(e->lhs, 0));
    case EX_TAKE: return str_format("take(%s)", expr_text_prec(e->args.items[0], 0));
    case EX_CALL: {
        const char *name = e->func ? e->func->name : e->name ? e->name : "call";
        return str_format("%s(%s)", name, expr_list_text(&e->args));
    }
    case EX_METHOD: {
        char *base = expr_text_prec(e->lhs, 13);
        return str_format("%s.%s(%s)", base, e->name ? e->name : "method", expr_list_text(&e->args));
    }
    case EX_IS: {
        char *text = str_format("%s is %s", expr_text_prec(e->lhs, 8), e->variant ? e->variant->name : "variant");
        return 8 < parent ? str_format("(%s)", text) : text;
    }
    case EX_STRUCT_LIT: {
        char *text = str_format("%s{", e->name ? e->name : "struct");
        for (int i = 0; i < e->args.len; i++) {
            if (i) text = str_format("%s, ", text);
            const char *field = i < e->names.len ? e->names.items[i] : NULL;
            if (field) text = str_format("%s.%s = ", text, field);
            text = str_format("%s%s", text, expr_text_prec(e->args.items[i], 0));
        }
        return str_format("%s}", text);
    }
    case EX_ENUM_LIT: {
        const char *owner = e->variant && e->variant->owner ? e->variant->owner->name : NULL;
        const char *variant = e->variant ? e->variant->name : e->name ? e->name : "variant";
        char *name = owner ? str_format("%s.%s", owner, variant) : str_format("%s", variant);
        return e->args.len ? str_format("%s(%s)", name, expr_list_text(&e->args)) : name;
    }
    case EX_ARRAY_LIT:
    case EX_ARRAY_REPEAT: {
        if (e->kind == EX_ARRAY_REPEAT)
            return str_format("[%s; %s]", expr_text_prec(e->lhs, 0), expr_text_prec(e->rhs, 0));
        return str_format("[%s]", expr_list_text(&e->args));
    }
    case EX_NEW: {
        const char *name = e->texpr && e->texpr->name ? e->texpr->name : e->lhs ? e->lhs->name : "value";
        if (e->lhs && e->lhs->kind == EX_STRUCT_LIT) return str_format("new %s", expr_text_prec(e->lhs, 0));
        return str_format("new %s(%s)", name ? name : "value", e->lhs ? expr_text_prec(e->lhs, 0) : "");
    }
    case EX_NEW_SLICE:
        return str_format("new %s[%s](%s)", e->texpr && e->texpr->name ? e->texpr->name : "array",
                          e->rhs ? expr_text_prec(e->rhs, 0) : "", e->lhs ? expr_text_prec(e->lhs, 0) : "");
    case EX_PRINT: return str_format("print(%s)", expr_list_text(&e->args));
    case EX_FORALL:
    case EX_EXISTS:
        return str_format("%s(%s in %s..%s: %s)", e->kind == EX_FORALL ? "forall" : "exists",
                          e->var ? e->var->name : "i", e->lhs ? expr_text_prec(e->lhs, 0) : "",
                          e->rhs ? expr_text_prec(e->rhs, 0) : "", e->third ? expr_text_prec(e->third, 0) : "");
    case EX_ACC:
        return str_format("acc(%s)", e->lhs ? expr_text_prec(e->lhs, 0) : e->args.len ? expr_text_prec(e->args.items[0], 0) : "pointer");
    case EX_PRED: {
        const char *name = e->func ? e->func->name : e->name ? e->name : "predicate";
        return str_format("%s(%s)", name, expr_list_text(&e->args));
    }
    }
    return str_format("value");
}

char *expr_text(const Expr *e) { return expr_text_prec(e, 0); }
static bool readable(Verifier *v, const Expr *e) {
    switch (e->kind) {
    case EX_VAR:
        return e->var && e->var->id < v->st->nvars && v->st->vars[e->var->id] && !v->st->vars[e->var->id]->gone;
    case EX_INT:
    case EX_BOOL:
    case EX_NULL:
        return true;
    case EX_OLD:
        return e->lhs && e->lhs->type->kind != TY_RAW && readable(v, e->lhs);
    case EX_FIELD:
    case EX_LEN:
    case EX_DEREF:
        return e->lhs->type->kind != TY_RAW && readable(v, e->lhs);
    case EX_INDEX: return readable(v, e->lhs) && readable(v, e->rhs);
    default: return false;
    }
}

#define MAX_PROBES 24

static void collect_leaves(Expr *e, Vec *out) {
    if (!e || out->len >= MAX_PROBES) return;
    bool scalar = e->type && (e->type->kind == TY_INT || e->type->kind == TY_BOOL);
    bool leaf = e->kind == EX_VAR || e->kind == EX_FIELD || e->kind == EX_LEN || e->kind == EX_INDEX ||
                e->kind == EX_OLD;
    if (leaf && scalar) {
        for (int i = 0; i < out->len; i++)
            if (!strcmp(expr_text(out->items[i]), expr_text(e))) return;
        vec_push(out, e);
    }
    if (e->kind == EX_OLD) return;
    if (e->kind == EX_INDEX) collect_leaves(e->rhs, out);
    else if (e->kind != EX_FIELD && e->kind != EX_LEN && e->kind != EX_VAR && e->kind != EX_FORALL &&
             e->kind != EX_EXISTS) {
        collect_leaves(e->lhs, out);
        collect_leaves(e->rhs, out);
        collect_leaves(e->third, out);
        for (int i = 0; i < e->args.len; i++) collect_leaves(e->args.items[i], out);
    }
}

bool verify_explain;

void verify_configure(bool explain, const char *smt_path) {
    verify_explain = explain;
    solver_emit_file(smt_path);
}

static bool explain_active(const Verifier *v) {
    return verify_explain && !v->silent && !diag_muted && !v->spec && !v->assuming;
}

static bool obligation_active(const Verifier *v) {
    return !v->silent && !diag_muted && !v->spec && !v->assuming;
}

void explain_line(Verifier *v, int extra, const char *format, ...) {
    if (!explain_active(v)) return;
    for (int i = 0; i < 2 * (v->depth + extra); i++) putchar(' ');
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
}

static char *location_text(Loc loc) {
    return loc.source ? str_format("%s:%d:%d", loc.source->path, loc.line, loc.col) : str_format("-");
}

static char *counterexample_text(char **names, char **values, int count) {
    char *text = NULL;
    for (int i = 0; i < count; i++) {
        if (!values[i]) continue;
        char *item = str_format("%s = %s", names[i], values[i]);
        text = text ? str_format("%s, %s", text, item) : item;
    }
    return text;
}

static bool scalar_sval(const SVal *value) {
    return value && !value->gone && value->type &&
           (value->type->kind == TY_INT || value->type->kind == TY_BOOL);
}

static void add_probe(char **names, Term *probes, int *count, const char *name, Term term) {
    if (!name || *count >= MAX_PROBES) return;
    for (int i = 0; i < *count; i++)
        if (!strcmp(names[i], name)) return;
    names[*count] = str_format("%s", name);
    probes[*count] = term;
    (*count)++;
}

static void add_value_probes(Verifier *v, const char *prefix, SVal *value, char **names, Term *probes,
                             int *count, int depth) {
    if (!value || value->gone || depth > 2 || *count >= MAX_PROBES) return;
    if (value->kind == SV_PTR) {
        if (value->chunk < 0 || value->chunk >= v->st->nheap) return;
        add_value_probes(v, prefix, v->st->heap[value->chunk], names, probes, count, depth);
        return;
    }
    if (value->kind == SV_SCALAR && value->type && value->type->kind == TY_RAW) {
        for (int i = 0; i < v->st->nchunks && *count < MAX_PROBES; i++) {
            Chunk *chunk = v->st->chunks[i];
            if (chunk->pred || chunk->nargs < 1 || !term_same(chunk->args[0], value->term)) continue;
            add_value_probes(v, prefix, chunk->value, names, probes, count, depth);
            return;
        }
        return;
    }
    if (value->kind != SV_STRUCT || !value->type || value->type->kind != TY_STRUCT) return;
    StructDecl *sd = value->type->sd;
    for (int i = 0; i < sd->fields.len && i < value->nitems && *count < MAX_PROBES; i++) {
        Field *field = sd->fields.items[i];
        SVal *item = value->items[i];
        char *name = str_format("%s.%s", prefix, field->name);
        if (scalar_sval(item)) add_probe(names, probes, count, name, item->term);
        else if (item && item->kind == SV_STRUCT)
            add_value_probes(v, name, item, names, probes, count, depth + 1);
    }
}

static const char *probe_name(Verifier *v, Term term) {
    for (int i = 0; i < v->scope.len; i++) {
        Var *var = v->scope.items[i];
        if (var->id < 0 || var->id >= v->st->nvars) continue;
        SVal *value = v->st->vars[var->id];
        if (!value || value->gone || value->kind == SV_STRUCT || value->kind == SV_VIEW) continue;
        if (term_same(value->term, term)) return var->name;
    }
    if (v->frame) {
        for (int i = 0; i < v->frame->params.len; i++) {
            Var *param = v->frame->params.items[i];
            if (param->id < 0 || param->id >= v->st->nvars) continue;
            SVal *value = v->st->vars[param->id];
            if (!value || value->gone || value->kind == SV_STRUCT || value->kind == SV_VIEW) continue;
            if (term_same(value->term, term)) return param->name;
        }
    }
    return NULL;
}

static void add_chunk_probes(Verifier *v, char **names, Term *probes, int *count) {
    for (int i = 0; i < v->st->nchunks && *count < MAX_PROBES; i++) {
        Chunk *chunk = v->st->chunks[i];
        char *name;
        if (chunk->pred) {
            char *args = str_format("");
            for (int j = 0; j < chunk->nargs; j++) {
                if (j) args = str_format("%s, ", args);
                const char *known = probe_name(v, chunk->args[j]);
                args = str_format("%s%s", args, known ? known : term_text(chunk->args[j]));
            }
            name = str_format("held: %s(%s)", chunk->pred->name, args);
        } else {
            const char *known = chunk->nargs ? probe_name(v, chunk->args[0]) : NULL;
            name = str_format("held: acc(%s)", known ? known : chunk->nargs ? term_text(chunk->args[0]) : "memory");
        }
        add_probe(names, probes, count, name, chunk->guard ? chunk->guard : term_bool(true));
    }
}

bool prove(Verifier *v, Term goal, Loc loc, const char *category, Expr *context, const char *format, ...) {
    if (v->spec) return true;
    if (v->assuming || (v->silent && diag_suppressed != v->suppressed_before)) {
        state_assume(v->st, goal);
        return true;
    }
    char raw[512];
    va_list args;
    va_start(args, format);
    vsnprintf(raw, sizeof raw, format, args);
    va_end(args);
    char *message = context ? str_format("%s: %s", raw, expr_text(context)) : str_format("%s", raw);
    if (explain_active(v)) {
        explain_line(v, 0, "%s %s: %s", location_text(loc), category, message);
        explain_line(v, 1, "goal: %s", term_text(goal));
    }
    if (obligation_active(v)) {
        char *label = str_format("%s %s at %s", category, message, location_text(loc));
        solver_dump(v->st->facts, v->st->nfacts, goal, label);
    }
    Vec leaves = {0};
    collect_leaves(context, &leaves);
    Term probes[MAX_PROBES];
    char *values[MAX_PROBES] = {0}, *names[MAX_PROBES];
    int count = 0;
    for (int i = 0; i < leaves.len; i++) {
        Expr *leaf = leaves.items[i];
        if (!readable(v, leaf)) continue;
        add_probe(names, probes, &count, expr_text(leaf), spec_term(v, leaf));
    }
    if (v->frame) {
        for (int i = 0; i < v->frame->params.len; i++) {
            Var *param = v->frame->params.items[i];
            if (param->id < 0 || param->id >= v->st->nvars) continue;
            SVal *value = v->st->vars[param->id];
            if (scalar_sval(value)) add_probe(names, probes, &count, param->name, value->term);
            else add_value_probes(v, param->name, value, names, probes, &count, 0);
        }
        Var *result = v->frame->result;
        if (result && result->id >= 0 && result->id < v->st->nvars) {
            SVal *value = v->st->vars[result->id];
            if (scalar_sval(value)) add_probe(names, probes, &count, result->name, value->term);
            else add_value_probes(v, result->name, value, names, probes, &count, 0);
        }
    }
    if (v->frame == v->func) {
        for (int i = 0; i < v->scope.len; i++) {
            Var *var = v->scope.items[i];
            if (var->id < 0 || var->id >= v->st->nvars) continue;
            SVal *value = v->st->vars[var->id];
            if (scalar_sval(value)) add_probe(names, probes, &count, var->name, value->term);
            else add_value_probes(v, var->name, value, names, probes, &count, 0);
        }
    }
    add_chunk_probes(v, names, probes, &count);
    const char *unknown = NULL;
    SolverStatus status = solver_check(v->st->facts, v->st->nfacts, goal, probes, count, values, &unknown);
    bool ok = status == SOLVER_UNSAT;
    if (ok) {
        if (!strcmp(category, "separation")) v->separation_proofs++;
        else v->refinement_proofs++;
        if (explain_active(v)) explain_line(v, 1, "proved");
    } else {
        char *suffix = status == SOLVER_UNKNOWN ? str_format(" (solver returned unknown: %s)", unknown) : "";
        diag_error(loc, category, "%s%s", message, suffix);
        char *witness = counterexample_text(names, values, count);
        if (status == SOLVER_UNKNOWN) {
            if (explain_active(v)) explain_line(v, 1, "not proved: solver returned unknown (%s)", unknown);
        } else {
            if (witness && !diag_muted) fprintf(stderr, "      counterexample: %s\n", witness);
            if (explain_active(v))
                explain_line(v, 1, witness ? "not proved: counterexample: %s" : "not proved", witness);
        }
    }
    state_assume(v->st, goal);
    return ok;
}

void assume_type(Verifier *v, SVal *value, Type *type) {
    switch (type->kind) {
    case TY_INT: assume(v, in_range(value->term, type)); break;
    case TY_ENUM: {
        Term any = term_bool(false);
        for (int i = 0; i < type->ed->variants.len; i++)
            any = t_or(any, t_eq(value->term, term_int(((Variant *)type->ed->variants.items[i])->value)));
        assume(v, any);
        break;
    }
    case TY_PTR:
    case TY_REF:
        assume(v, type->nullable ? t_ge(value->term, term_int(0)) : t_gt(value->term, term_int(0)));
        break;
    case TY_SLICE:
    case TY_OWNSLICE:
    case TY_STR:
        assume(v, t_and(t_ge(value->len, term_int(0)), t_le(value->len, term_int(1LL << 40))));
        break;
    case TY_RAW: assume(v, t_ge(value->term, term_int(0))); break;
    case TY_STRUCT:
        for (int i = 0; i < type->sd->invariants.len; i++)
            assume(v, predicate_term(v, type->sd->invariants.items[i], value));
        break;
    default: break;
    }
    for (Refine *r = type->refine; r; r = r->next) assume(v, predicate_term(v, r->pred, value));
}

void check_type(Verifier *v, SVal *value, Type *type, Loc loc, Expr *context) {
    if (type->kind == TY_PTR && !type->nullable && !value->gone)
        prove(v, t_ne(value->term, term_int(0)), loc, "separation", context,
              "a null pointer may be stored in a non-null '%s'", type_name(type));
    for (Refine *r = type->refine; r; r = r->next)
        prove(v, predicate_term(v, r->pred, value), loc, "refinement", context,
              "value may violate the refinement of %s", r->name ? str_format("'%s'", r->name) : "this field");
}

void assume_invariants(Verifier *v, SVal *value, Term guard) {
    if (value->kind == SV_STRUCT) {
        StructDecl *sd = value->type->sd;
        for (int i = 0; i < sd->invariants.len; i++)
            state_assume_under(v->st, guard, predicate_term(v, sd->invariants.items[i], value));
        for (int i = 0; i < value->nitems; i++) assume_invariants(v, value->items[i], guard);
    } else if (value->kind == SV_PTR && value->chunk >= 0) {
        Term live = t_ne(value->term, term_int(0));
        assume_invariants(v, v->st->heap[value->chunk], guard ? t_and(guard, live) : live);
    }
}

void check_invariants(Verifier *v, SVal *value, Term guard, Loc loc, Expr *context) {
    if (value->kind == SV_STRUCT) {
        StructDecl *sd = value->type->sd;
        for (int i = 0; i < sd->invariants.len; i++) {
            Term holds = predicate_term(v, sd->invariants.items[i], value);
            prove(v, guard ? t_implies(guard, holds) : holds, loc, "refinement", context,
                  "invariant %d of struct '%s' may not hold", i + 1, sd->name);
        }
        for (int i = 0; i < value->nitems; i++) check_invariants(v, value->items[i], guard, loc, context);
    } else if (value->kind == SV_PTR && value->chunk >= 0 && !value->gone) {
        Term live = t_ne(value->term, term_int(0));
        check_invariants(v, v->st->heap[value->chunk], guard ? t_and(guard, live) : live, loc, context);
    }
}

static Term wrap_around(Term value, Type *type) {
    Term low = type_bound(type, false);
    Term span = t_add(t_sub(type_bound(type, true), low), term_int(1));
    return t_add(t_mod(t_sub(value, low), span), low);
}

static Term c_quotient(Term lhs, Term rhs) {
    return term_ite(t_ge(lhs, term_int(0)), t_div(lhs, rhs), term_neg(t_div(term_neg(lhs), rhs)));
}

static Term power_of_two(Verifier *v, Term exponent, const Expr *expr, int bits) {
    if (expr && expr->kind == EX_INT && expr->int_value < 64) {
        Term result = term_int(1);
        for (uint64_t i = 0; i < expr->int_value; i++) result = t_mul(result, term_int(2));
        return result;
    }
    static Term fun;
    if (!fun) fun = term_fun(1, false, "pow2");
    Term result = term_app(fun, exponent), power = term_int(1);
    for (int i = 0; i < bits; i++) {
        assume(v, t_implies(t_eq(exponent, term_int(i)), t_eq(result, power)));
        power = t_mul(power, term_int(2));
    }
    assume(v, t_gt(result, term_int(0)));
    return result;
}

static Term bitwise(Verifier *v, Op op, Type *type, Term lhs, Term rhs, const Expr *rhs_expr) {
    static Term funs[3];
    if (op == OP_AND && rhs_expr && rhs_expr->kind == EX_INT) {
        uint64_t mask = rhs_expr->int_value;
        if (mask < INT64_MAX && !(mask & (mask + 1))) return t_mod(lhs, term_int((int64_t)mask + 1));
    }
    int index = op == OP_AND ? 0 : op == OP_OR ? 1 : 2;
    if (!funs[index]) funs[index] = term_fun(2, false, "bits");
    Term result = term_app2(funs[index], lhs, rhs);
    Term positive = t_and(t_ge(lhs, term_int(0)), t_ge(rhs, term_int(0)));
    Term bounds;
    if (op == OP_AND) bounds = t_and(t_le(result, lhs), t_le(result, rhs));
    else if (op == OP_OR) bounds = t_and(t_and(t_ge(result, lhs), t_ge(result, rhs)), t_le(result, t_add(lhs, rhs)));
    else bounds = t_le(result, t_add(lhs, rhs));
    assume(v, in_range(result, type));
    assume(v, t_implies(positive, t_and(t_ge(result, term_int(0)), bounds)));
    return result;
}

Term arithmetic(Verifier *v, Op op, Type *type, Term lhs, Term rhs, const Expr *rhs_expr, Loc loc, Expr *context) {
    Term zero = term_int(0), result;
    switch (op) {
    case OP_ADD: result = t_add(lhs, rhs); break;
    case OP_SUB: result = t_sub(lhs, rhs); break;
    case OP_MUL: result = t_mul(lhs, rhs); break;
    case OP_DIV:
    case OP_REM: {
        prove(v, t_ne(rhs, zero), loc, "refinement", context, "possible division by zero");
        if (type->is_signed)
            prove(v, t_not(t_and(t_eq(lhs, type_bound(type, false)), t_eq(rhs, term_int(-1)))), loc, "refinement",
                  context, "possible overflow in division");
        Term quotient = c_quotient(lhs, rhs);
        return op == OP_DIV ? quotient : t_sub(lhs, t_mul(rhs, quotient));
    }
    case OP_WADD: return wrap_around(t_add(lhs, rhs), type);
    case OP_WSUB: return wrap_around(t_sub(lhs, rhs), type);
    case OP_WMUL: return wrap_around(t_mul(lhs, rhs), type);
    case OP_SHL:
    case OP_SHR: {
        prove(v, t_and(t_ge(rhs, zero), t_lt(rhs, term_int(type->bits))), loc, "refinement", context,
              "shift amount may be outside 0..%d", type->bits - 1);
        Term scale = power_of_two(v, rhs, rhs_expr, type->bits);
        return op == OP_SHL ? wrap_around(t_mul(lhs, scale), type) : t_div(lhs, scale);
    }
    default: return bitwise(v, op, type, lhs, rhs, rhs_expr);
    }
    prove(v, in_range(result, type), loc, "refinement", context, "integer overflow: result may not fit in %s",
          type_name(type));
    return result;
}

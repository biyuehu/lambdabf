#include "elaborator.h"
#include "ast.h"
#include "term.h"

typedef struct {
  Str name;
  LbfTerm *term;
  // bool trusted;
} DefEntry;

typedef struct {
  LbfTerm *root;
  DefEntry *defs;
  size_t defs_len;
  size_t defs_cap;
  Str *env;
  size_t env_len;
  size_t env_cap;
  bool enable_opt;
  size_t fold_gas;
  Arena *arena;
  bool has_err;
  LbfElabError err;
} LbfElab;

static bool local_lookup(const LbfElab *e, Str name, size_t *out_idx) {
  for (size_t i = e->env_len; i > 0; i--) {
    if (str_eq(e->env[i - 1], name)) {
      *out_idx = e->env_len - i;
      return true;
    }
  }
  return false;
}

static void lock_push(LbfElab *e, Str name) {
  if (e->env_len == e->env_cap) {
    size_t new_cap = e->env_cap == 0 ? 16 : e->env_cap * 2;
    Str *temp = realloc(e->env, new_cap * sizeof(Str));
    if (temp == nullptr) {
      fprintf(stderr, "Elaborator error: out of memory");
      exit(1);
    }
    e->env = temp;
    e->env_cap = new_cap;
  }
  e->env[e->env_len++] = name;
}

static LbfTerm *def_lookup(const LbfElab *e, Str name) {
  for (size_t i = 0; i < e->defs_len; i++)
    if (str_eq(e->defs[i].name, name))
      return e->defs[i].term;
  return nullptr;
}

static void def_set(LbfElab *e, Str name, LbfTerm *term) {
  for (size_t i = 0; i < e->defs_len; i++) {
    if (str_eq(e->defs[i].name, name)) {
      e->defs[i].term = term;
      return;
    }
  }
  if (e->defs_len == e->defs_cap) {
    size_t new_cap = e->defs_cap == 0 ? 16 : e->defs_cap * 2;
    DefEntry *temp = realloc(e->defs, new_cap * sizeof(DefEntry));
    if (temp == nullptr) {
      fprintf(stderr, "Elaborator error: out of memory");
      exit(1);
    }
    e->defs = temp;
    e->defs_cap = new_cap;
  }
  e->defs[e->defs_len++] = (DefEntry){.name = name, .term = term};
}

static void error(LbfElab *e, Str def_name, const char *msg) {
  if (e->has_err)
    return;
  e->has_err = true;
  e->err = (LbfElabError){.def_name = def_name, .msg = msg};
}

static LbfTerm *alloc_term(LbfElab *e, LbfTerm val) {
  LbfTerm *ptr = arena_alloc(e->arena, sizeof(LbfTerm));
  *ptr = val;
  return ptr;
}

static LbfTerm *elab_expr(LbfElab *e, const LbfExpr *expr) {
  switch (expr->tag) {
  case LBF_EXPR_PRIM:
    return alloc_term(e, (LbfTerm){.tag = LBF_TERM_PRIM, .prim = expr->prim});
  case LBF_EXPR_IDENT:
    size_t idx;
    if (local_lookup(e, expr->ident, &idx))
      return alloc_term(e, (LbfTerm){.tag = LBF_TERM_VAR, .var = idx});
    LbfTerm *def_term = def_lookup(e, expr->ident);
    if (def_term == nullptr)
      error(e, expr->ident, "undefined identifier");
    return def_term;
  case LBF_EXPR_LAM: {
    lock_push(e, expr->lam.param);
    auto body = elab_expr(e, expr->lam.body);
    e->env_len--;
    return alloc_term(e, (LbfTerm){.tag = LBF_TERM_LAM, .body = body});
  }
  case LBF_EXPR_APP:
    return alloc_term(e,
                      (LbfTerm){.tag = LBF_TERM_APP,
                                .app = {.fn = elab_expr(e, expr->app.fn),
                                        .arg = elab_expr(e, expr->app.arg)}});
  }
}

static void elab_def(LbfElab *e, const LbfDef *def) {
  e->env_len = 0;
  LbfTerm *term = elab_expr(e, def->expr);
  if (e->has_err)
    return;
  def_set(e, def->name, term);
  e->root = term;
}

LbfElabResult lbf_elaborate(const LbfProgram *program, bool enable_opt,
                            size_t fold_gas, Arena *arena) {
  LbfElab e = {.arena = arena, .enable_opt = enable_opt, .fold_gas = fold_gas};
  elab_def(&e, &program->data);
  for (size_t i = 0; i < program->datas.len; i++) {
    if (e.has_err)
      break;
    elab_def(&e, &program->datas.data[i]);
  }
  free(e.defs);
  free(e.env);
  if (e.has_err)
    return (LbfElabResult){.ok = false, .err = e.err};
  if (e.root == nullptr)
    return (LbfElabResult){
        .ok = false,
        .err = {.def_name = STR_LIT(""), .msg = "no definitions found"}};
  return (LbfElabResult){.ok = true, .root = e.root};
}

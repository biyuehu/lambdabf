#pragma once
#include "arena.h"
#include "ast.h"
#include "term.h"

typedef struct {
  Str def_name;
  const char *msg;
} LbfElabError;

typedef struct {
  bool ok;
  union {
    LbfTerm *root;
    LbfElabError err;
  };
} LbfElabResult;

LbfElabResult lbf_elaborate(const LbfProgram *program, bool enable_opt,
                            size_t fold_gas, Arena *arena);

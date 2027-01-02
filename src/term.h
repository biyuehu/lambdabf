#pragma once
#include "ast.h"
#include <stdint.h>

typedef enum : uint8_t {
  LBF_TERM_VAR,
  LBF_TERM_PRIM,
  LBF_TERM_LAM,
  LBF_TERM_APP,
} LbfTermTag;

typedef struct LbfTerm LbfTerm;

struct LbfTerm {
  LbfTermTag tag;
  bool no_prim;
  union {
    size_t var;
    LbfPrim prim;
    LbfTerm *body;
    struct {
      LbfTerm *fn;
      LbfTerm *arg;
    } app;
  };
};

#pragma once
#include "str.h"
#include <stdint.h>

typedef enum : uint8_t {
  LBF_PRIM_INC,
  LBF_PRIM_DEC,
  LBF_PRIM_RIGHT,
  LBF_PRIM_LEFT,
  LBF_PRIM_OUT,
  LBF_PRIM_IN,
  LBF_PRIM_ISZ,
  LBF_PRIM_INTRINSIC_PEEK,
  LBF_PRIM_INTRINSIC_CLEAR,
} LbfPrim;

typedef enum : uint8_t {
  LBF_EXPR_IDENT,
  LBF_EXPR_PRIM,
  LBF_EXPR_LAM,
  LBF_EXPR_APP,
} LbfExprTag;

typedef struct LbfExpr LbfExpr;

struct LbfExpr {
  LbfExprTag tag;
  union {
    Str ident;
    LbfPrim prim;
    struct {
      Str param;
      LbfExpr *body;
    } lam;
    struct {
      LbfExpr *fn;
      LbfExpr *arg;
    } app;
  };
};

typedef struct {
  Str name;
  LbfExpr *expr;
} LbfDef;

typedef struct {
  LbfDef *data;
  size_t len;
} LbfDefSlice;

typedef struct {
  LbfDef data;
  LbfDefSlice datas;
} LbfProgram;

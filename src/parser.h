#pragma once
#include "arena.h"
#include "ast.h"
#include "lexer.h"

typedef struct {
  Arena *arena;
  LbfLexer lexer;
  LbfToken cur;
  // LbfToken next;
  size_t err_line;
  Str err_lexeme;
  const char *err_msg;
} LbfParser;

typedef struct {
  bool ok;
  union {
    LbfProgram program;
    struct {
      size_t err_line;
      Str err_lexeme;
      const char *err_msg;
    } err;
  };
} LbfParserResult;

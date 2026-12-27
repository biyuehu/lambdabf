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
  enum { LBF_PARSER_RESULT_OK, LBF_PARSER_RESULT_ERR } tag;
  union {
    LbfProgram value;
    struct {
      size_t err_line;
      Str err_lexeme;
      const char *err_msg;
    } error;
  };
} LbfParserResult;

#pragma once
#include "str.h"
#include <stdint.h>

typedef enum : uint8_t {
  LBF_TOK_IDENT,
  LBF_TOK_BACKSLASH,
  LBF_TOK_PLUS,
  LBF_TOK_MINUS,
  LBF_TOK_GT,
  LBF_TOK_LT,
  LBF_TOK_DOT,
  LBF_TOK_COMMA,
  LBF_TOK_QUESTION,
  LBF_TOK_BANG,
  LBF_TOK_EQUAL,
  LBF_TOK_LPAREN,
  LBF_TOK_RPAREN,
  LBF_TOK_LOAD,
  LBF_TOK_STRING,
  LBF_TOK_IF,
  LBF_TOK_ELSE,
  LBF_TOK_END,
  LBF_TOK_EOF,
  LBF_TOK_ERROR
} LbfTokenTag;

typedef struct {
  LbfTokenTag tag;
  Str lexeme;
  size_t line;
} LbfToken;

typedef struct {
  const char *src;
  size_t len;
  size_t pos;
  size_t line;
} LbfLexer;

LbfLexer lbf_lexer_init(const char *src, size_t len);

LbfToken lbf_lexer_next(LbfLexer *l);

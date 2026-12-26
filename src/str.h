#pragma once
#include <stddef.h>
#include <string.h>

#define STR_LIT(s) ((Str){.ptr = (s), .len = sizeof(s) - 1})

typedef struct {
  const char *ptr;
  size_t len;
} Str;

static inline bool str_eq(Str a, Str b) {
  return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, a.len) == 0);
}

static inline bool str_eq_cstr(Str a, const char *b) {
  size_t len = strlen(b);
  return a.len == len && (a.len == 0 || memcmp(a.ptr, b, len) == 0);
}

static inline bool str_is_empty(Str a) { return a.len == 0; }

LbfLexer lbf_lexer_init(const char *src, size_t len);

LbfToken lbf_lexer_next(LbfLexer *l);

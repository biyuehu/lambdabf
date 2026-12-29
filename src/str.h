#pragma once
#include <stddef.h>
#include <string.h>

#define STR_LIT(s) ((Str){.ptr = (s), .len = sizeof(s) - 1})

typedef struct {
  const char *ptr;
  size_t len;
} Str;

static inline Str str_offset(Str a, size_t start) {
  if (start >= a.len)
    return (Str){};
  return (Str){.ptr = a.ptr + start, .len = a.len - start};
}

static inline Str str_substr(Str a, size_t start, size_t num) {
  if (start >= a.len)
    return (Str){};
  return (Str){.ptr = a.ptr + start,
               .len = num < a.len - start ? num : a.len - start};
}

static inline Str str_from_cstr(const char *s) {
  return (Str){.ptr = s, .len = strlen(s)};
}

static inline bool str_starts_with(Str a, Str prefix) {
  return a.len >= prefix.len &&
         (prefix.len == 0 || memcmp(a.ptr, prefix.ptr, prefix.len) == 0);
}

static inline Str str_trim_left(Str a) {
  size_t i = 0;
  while (i < a.len && (a.ptr[i] == ' ' || a.ptr[i] == '\t'))
    i++;
  return str_offset(a, i);
}

static inline bool str_eq(Str a, Str b) {
  return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, a.len) == 0);
}

static inline bool str_eq_cstr(Str a, const char *b) {
  size_t len = strlen(b);
  return a.len == len && (a.len == 0 || memcmp(a.ptr, b, len) == 0);
}

static inline bool str_is_empty(Str a) { return a.len == 0; }

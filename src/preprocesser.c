#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "preprocesser.h"
#include "arena.h"
#include "str.h"
#include "utils.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  bool parent_active;
  bool branch_taken;
  bool cur_active;
  bool seen_else;
} CondFrame;

typedef enum : uint8_t {
  BRANCH_EMPTY,
  BRANCH_PLACEHOLDER,
  BRANCH_SKIP,
  BRANCH_SELECT
} BranchStatus;

typedef struct {
  const Str *flags;
  size_t flag_count;
  Str *loaded;
  size_t loaded_len;
  size_t loaded_cap;
  CondFrame *cond;
  size_t cond_len;
  size_t cond_cap;
  char *out;
  size_t out_len;
  size_t out_cap;
  BranchStatus *status;
  size_t status_len;
  Arena *arena;
  bool has_err;
  LbfPPError err;
} LbfPP;

static Str dir_of(Str path) {
  for (size_t i = path.len; i > 0; i--)
    if (path.ptr[i - 1] == '/')
      return i == 1 ? STR_LIT("/") : (Str){.ptr = path.ptr, .len = i - 1};
  return STR_LIT(".");
}

static Str resolve_path(Str base_dir, Str rel_path, Arena *arena) {
  bool is_abs = (rel_path.len > 0 &&
                 (rel_path.ptr[0] == '/' || rel_path.ptr[0] == '\\')) ||
                (rel_path.len >= 2 && rel_path.ptr[1] == ':');
  size_t join_len = is_abs ? rel_path.len : base_dir.len + 1 + rel_path.len;
  char *joined = malloc(join_len + 1);
  if (joined == nullptr)
    return (Str){0};

  if (is_abs) {
    memcpy(joined, rel_path.ptr, rel_path.len);
  } else {
    memcpy(joined, base_dir.ptr, base_dir.len);
    joined[base_dir.len] = '/';
    memcpy(joined + base_dir.len + 1, rel_path.ptr, rel_path.len);
  }
  joined[join_len] = '\0';

#ifdef _WIN32
  char *abs = _fullpath(nullptr, joined, 0);
#else
  char *abs = realpath(joined, nullptr);
#endif
  free(joined);
  if (abs == nullptr)
    return (Str){0};

  size_t len = strlen(abs);
  char *copy = arena_alloc(arena, len + 1);
  memcpy(copy, abs, len + 1);
  free(abs);
#ifdef _WIN32
  for (size_t i = 0; i < len; i++)
    if (copy[i] == '\\')
      copy[i] = '/';
#endif
  return (Str){.ptr = copy, .len = len};
}

static void branch_push(LbfPP *pp, BranchStatus status) {
  pp->status = realloc(pp->status, (pp->status_len + 1) * sizeof(uint8_t));
  pp->status[pp->status_len++] = status;
}

static void branch_pop(LbfPP *pp) {
  if (pp->status_len == 0)
    return;
  pp->status_len--;
}

static BranchStatus branch_top(const LbfPP *pp) {
  if (pp->status_len == 0)
    return BRANCH_EMPTY;
  return pp->status[pp->status_len - 1];
}

static void error(LbfPP *pp, Str file, size_t line, const char *msg) {
  if (pp->has_err)
    return;
  pp->has_err = true;
  pp->err = (LbfPPError){.file = file, .line = line, .msg = msg};
}

static void emit_line(LbfPP *pp, Str line) {
  while (line.len + pp->out_len + 2 > pp->out_cap) {
    size_t cap = pp->out_cap == 0 ? 16 : pp->out_cap * 2;
    auto temp = realloc(pp->out, cap);
    if (temp == nullptr) {
      fprintf(stderr, "Preprocesser error: out of memory");
      exit(1);
    }
    pp->out = temp;
    pp->out_cap = cap;
  }
  if (line.len > 0)
    memcpy(pp->out + pp->out_len, line.ptr, line.len);
  pp->out_len += line.len;
  pp->out[pp->out_len++] = '\n';
  pp->out[pp->out_len] = '\0';
}

static bool is_mark_flag(LbfPP *pp, Str flag) {
  for (size_t i = 0; i < pp->flag_count; i++)
    if (str_eq(pp->flags[i], flag))
      return true;
  return false;
}

static bool review_loaded(LbfPP *pp, Str cannon_path) {
  for (size_t i = 0; i < pp->loaded_len; i++)
    if (str_eq(pp->loaded[i], cannon_path))
      return true;
  if (pp->loaded_len == pp->loaded_cap) {
    size_t new_cap = pp->loaded_cap == 0 ? 16 : pp->loaded_cap * 2;
    auto temp = realloc(pp->loaded, new_cap * sizeof(Str));
    if (temp == nullptr) {
      fprintf(stderr, "Preprocesser error: out of memory");
      exit(1);
    }
    pp->loaded_cap = new_cap;
    pp->loaded = temp;
  }
  pp->loaded[pp->loaded_len++] = cannon_path;
  return false;
}

static void process_file(LbfPP *pp, Str cannon_path);

static void handle_directive(LbfPP *pp, Str trimmed, Str file, Str dir,
                             size_t line, size_t base) {
  if (pp->has_err)
    return;
  if (str_eq_cstr(trimmed, "@else")) {
    if (pp->status_len <= base) {
      error(pp, file, line, "unexpected characters \"@else\"");
      return;
    }
    if (branch_top(pp) == BRANCH_SELECT) {
      branch_pop(pp);
      branch_push(pp, BRANCH_SKIP);
      return;
    }
    if (branch_top(pp) == BRANCH_SKIP) {
      branch_pop(pp);
      branch_push(pp, BRANCH_SELECT);
      return;
    }
    if (branch_top(pp) == BRANCH_PLACEHOLDER)
      return;
    error(pp, file, line, "unexpected characters \"@else\"");
    return;
  }
  if (str_eq_cstr(trimmed, "@end")) {
    if (pp->status_len > base) {
      branch_pop(pp);
      return;
    }
    error(pp, file, line, "unexpected chracters \"@end\"");
    return;
  }
  if (str_starts_with(trimmed, STR_LIT("@if"))) {
    if (branch_top(pp) == BRANCH_SKIP || branch_top(pp) == BRANCH_PLACEHOLDER) {
      branch_push(pp, BRANCH_PLACEHOLDER);
      return;
    }
    trimmed = str_trim_left(str_offset(trimmed, 3));
    if (trimmed.len == 0 || (trimmed.len == 1 && trimmed.ptr[0] == '!')) {
      error(pp, file, line, "expected character '!' or a flag");
      return;
    }
    bool isnot = false;
    if (trimmed.ptr[0] == '!') {
      isnot = true;
      trimmed = str_offset(trimmed, 1);
    }
    branch_push(pp, is_mark_flag(pp, trimmed) != isnot ? BRANCH_SELECT
                                                       : BRANCH_SKIP);
    return;
  }
  if (branch_top(pp) == BRANCH_SKIP || branch_top(pp) == BRANCH_PLACEHOLDER)
    return;
  if (str_starts_with(trimmed, STR_LIT("@load"))) {
    trimmed = str_trim_left(str_offset(trimmed, 5));
    if (trimmed.len <= 2 || trimmed.ptr[0] != '"') {
      error(pp, file, line, "expected a string");
      return;
    }
    trimmed = str_offset(trimmed, 1);
    size_t i = 0;
    while (i < trimmed.len && trimmed.ptr[i] != '"')
      i++;
    if (i >= trimmed.len || trimmed.ptr[i] != '"') {
      error(pp, file, line, "expected character '\"'");
      return;
    }
    Str target = str_substr(trimmed, 0, i);
    if (i + 1 < trimmed.len) {
      error(pp, file, line, "unexpected characters");
      return;
    }
    Str resolved = resolve_path(dir, target, pp->arena);
    if (resolved.ptr == nullptr) {
      error(pp, file, line, "cannot resolve path");
      return;
    }
    process_file(pp, resolved);
    return;
  }
  if (trimmed.len == 0)
    return;
  if (trimmed.ptr[0] == '@') {
    error(pp, file, line, "unexpected character '@'");
    return;
  }
  emit_line(pp, trimmed);
}

static void process_file(LbfPP *pp, Str cannon_path) {
  if (review_loaded(pp, cannon_path))
    return;
  size_t base = pp->status_len;
  size_t contents_len = 0;
  auto contents = lbf_read_file(cannon_path.ptr, &contents_len);
  if (contents == nullptr) {
    fprintf(stderr, "Preprocesser error: cannot read file at %s",
            cannon_path.ptr);
    exit(1);
  }
  size_t line = 1;
  size_t index = 0;
  while (index < contents_len) {
    if (pp->has_err) {
      free(contents);
      return;
    }
    size_t start = index;
    size_t end = index;
    while (end < contents_len && contents[end] != '\n')
      end++;
    index = end;
    handle_directive(
        pp, str_trim_left((Str){.ptr = contents + start, .len = end - start}),
        cannon_path, dir_of(cannon_path), line, base);
    if (contents[end] == '\n') {
      index++;
      line++;
    }
  }
  if (pp->status_len != base)
    error(pp, cannon_path, line, "unclosed @if");
  free(contents);
}

LbfPPResult lbf_preprocess(const char *entry_path, const Str *flags,
                           size_t flag_count, Arena *arena) {
  LbfPP pp = {.flags = flags, .flag_count = flag_count, .arena = arena};
  auto resolved = resolve_path(STR_LIT("."), str_from_cstr(entry_path), arena);
  if (resolved.ptr == nullptr)
    return (LbfPPResult){.ok = false,
                         .err = {.file = str_from_cstr(entry_path),
                                 .line = 1,
                                 .msg = "cannot resolve entry path"}};
  process_file(&pp, resolved);
  free(pp.loaded);
  free(pp.status);
  if (pp.has_err) {
    free(pp.out);
    return (LbfPPResult){.ok = false, .err = pp.err};
  }
  if (pp.out_len == 0) {
    free(pp.out);
    return (LbfPPResult){.ok = false,
                         .err = {.file = resolved,
                                 .line = 1,
                                 .msg = "empty program after preprocessing"}};
  }
  char *copy = arena_alloc(arena, pp.out_len + 1);
  memcpy(copy, pp.out, pp.out_len + 1);
  free(pp.out);
  return (LbfPPResult){.ok = true, .text = {.ptr = copy, .len = pp.out_len}};
}

#include "preprocesser.h"
#include "arena.h"
#include "str.h"
#include "utils.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
  bool parent_active;
  bool branch_taken;
  bool cur_active;
  bool seen_else;
} CondFrame;

typedef enum : uint8_t { BRANCH_SKIP, BRANCH_SELECT } BranchStatus;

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

static Str resolve_path(Str base_dir, Str rel_path);

static void branch_push(LbfPP *pp, BranchStatus status) {
  pp->status = realloc(pp->status, (pp->status_len + 1) * sizeof(uint8_t));
  pp->status[pp->status_len++] = status;
}

static void branch_pop(LbfPP *pp) {
  if (pp->status_len == 0)
    return;
  pp->status_len--;
  pp->status = realloc(pp->status, pp->status_len * sizeof(uint8_t));
}

static BranchStatus branch_top(const LbfPP *pp) {
  return pp->status[pp->status_len - 1];
}

static void error(LbfPP *pp, Str file, size_t line, const char *msg) {
  if (pp->has_err)
    return;
  pp->has_err = true;
  pp->err = (LbfPPError){.file = file, .line = line, .msg = msg};
}

static void emit_line(LbfPP *pp, Str line) {
  while (line.len + pp->out_len < pp->cond_cap) {
    pp->out = realloc(pp->out, pp->out_cap == 0 ? 16 : pp->out_cap * 2);
    if (pp->out == nullptr) {
      printf(stderr, "Preprocesser error: out of memory");
      exit(1);
    }
  }
  pp->out[pp->out_len++] = '\n';
  strncat(pp->out, line.ptr, line.len);
}

static bool is_mark_flag(LbfPP *pp, Str flag) {
  // TODO
}

static void process_file(LbfPP *pp, Str cannon_path);

static void handle_directive(LbfPP *pp, Str trimmed, Str file, Str dir,
                             size_t line) {
  if (pp->has_err)
    return;
  if (str_eq_cstr(trimmed, "@else")) {
    if (branch_top(pp) == BRANCH_SELECT) {
      branch_push(pp, BRANCH_SKIP);
      return;
    }
    if (branch_top(pp) == BRANCH_SKIP) {
      branch_push(pp, BRANCH_SELECT);
      return;
    }
    error(pp, file, line, "unexpected characters \"@else\"");
    return;
  }
  if (str_eq_cstr(trimmed, "@end")) {
    if (pp->status_len > 0) {
      branch_pop(pp);
      return;
    }
    error(pp, file, line, "unexpected chracters \"@end\"");
    return;
  }
  if (branch_top(pp) == BRANCH_SKIP)
    return;
  if (str_eq_cstr((Str){.ptr = trimmed.ptr, .len = 5}, "@load")) {
    trimmed = str_trim_left(str_offset(trimmed, 5));
    if (trimmed.len <= 2 || trimmed.ptr[0] != '"') {
      error(pp, file, line, "expected a string");
      return;
    }
    trimmed = str_offset(trimmed, 1);
    size_t i = 0;
    while (i < trimmed.len && trimmed.ptr[i] != '"')
      i++;
    if (trimmed.ptr[i] != '"') {
      error(pp, file, line, "expected character '\"'");
      return;
    }
    Str target = str_substr(trimmed, 0, i);
    if (i + 2 < trimmed.len) {
      error(pp, file, line, "unexpected characters");
      return;
    }
    process_file(pp, resolve_path(dir, target));
    return;
  }
  if (str_eq_cstr((Str){.ptr = trimmed.ptr, .len = 3}, "@if")) {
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
  if (trimmed.ptr[0] != '@') {
    emit_line(pp, trimmed);
    return;
  }
  error(pp, file, line, "unexpected character '@'");
  return;
}

static void process_file(LbfPP *pp, Str cannon_path) {
  size_t contents_len = 0;
  auto contents = lbf_read_file(cannon_path.ptr, &contents_len);
  if (contents == nullptr) {
    printf(stderr, "Preprocesser error: cannot read file at %s", cannon_path);
    exit(1);
  }
  size_t line = 0;
  size_t index = 0;
  while (index < contents_len) {
    if (pp->has_err)
      return;
    size_t start = index;
    size_t end = index + 1;
    while (end < contents_len && contents[end] != '\n')
      end++;
    index = end;
    if (contents[end] == '\n') {
      index++;
      line++;
    }
    handle_directive(
        pp, str_trim_left((Str){.ptr = contents + start, .len = end - start}),
        cannon_path, dir_of(cannon_path), line);
  }
}

LbfPPResult lbf_preprocess(const char *entry_path, const Str *flags,
                           size_t flag_count, Arena *arena) {
  LbfPP pp = {.flags = flags, .flag_count = flag_count, .arena = arena};
  process_file(&pp, str_from_cstr(entry_path));
}

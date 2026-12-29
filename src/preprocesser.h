#include "arena.h"
#include "str.h"

typedef struct {
  Str file;
  size_t line;
  const char *msg;
} LbfPPError;

typedef struct {
  bool ok;
  union {
    Str text;
    LbfPPError err;
  };
} LbfPPResult;

LbfPPResult lbf_preprocess(const char *entry_path, const Str *flags,
                           size_t flag_count, Arena *arena);

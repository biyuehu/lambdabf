#include "lexer.h"

static char peek(const LbfLexer *l) {
  return l->pos >= l->len ? '\0' : l->src[l->pos];
}

static char advance(LbfLexer *l) {
  if (l->pos >= l->len)
    return '\0';
  char c = l->src[l->pos++];
  if (c == '\n')
    l->line++;
  return c;
}

static void skip_whitespace(LbfLexer *l) {
  for (;;) {
    char c = peek(l);
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
      advance(l);
    else if (c == '#')
      while (l->pos < l->len && peek(l) != '\n')
        advance(l);
    else
      break;
  }
}

static bool is_ident_char(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
         (c >= 'A' && c <= 'Z') || c == '&' || c == '^' || c == '*' ||
         c == '/' || c == ':' || c == '`' || c == '_' || c == '~';
}

static void scan_ident_chars(LbfLexer *l) {
  while (is_ident_char(peek(l)))
    advance(l);
}

static LbfToken make_token(const LbfLexer *l, LbfTokenTag tag, size_t start,
                           size_t line) {
  return (LbfToken){
      .tag = tag,
      .lexeme = {.ptr = l->src + start, .len = l->pos - start},
      .line = line,
  };
}

LbfLexer lbf_lexer_init(const char *src, size_t len) {
  return (LbfLexer){.src = src, .len = len, .pos = 0, .line = 1};
}

LbfToken lbf_lexer_next(LbfLexer *l) {
  skip_whitespace(l);
  size_t start = l->pos;
  size_t line = l->line;

  if (l->pos >= l->len)
    return make_token(l, LBF_TOK_EOF, start, line);
  char c = advance(l);

  switch (c) {
  case '\\':
    return make_token(l, LBF_TOK_BACKSLASH, start, line);
  case '+':
    return make_token(l, LBF_TOK_PLUS, start, line);
  case '-':
    return make_token(l, LBF_TOK_MINUS, start, line);
  case '>':
    return make_token(l, LBF_TOK_GT, start, line);
  case '<':
    return make_token(l, LBF_TOK_LT, start, line);
  case '.':
    return make_token(l, LBF_TOK_DOT, start, line);
  case ',':
    return make_token(l, LBF_TOK_COMMA, start, line);
  case '?':
    return make_token(l, LBF_TOK_QUESTION, start, line);
  case '!':
    return make_token(l, LBF_TOK_BANG, start, line);
  case '=':
    return make_token(l, LBF_TOK_EQUAL, start, line);
  case '(':
    return make_token(l, LBF_TOK_LPAREN, start, line);
  case ')':
    return make_token(l, LBF_TOK_RPAREN, start, line);
  case '@': {
    scan_ident_chars(l);
    Str ident = (Str){.ptr = l->src + start, .len = l->pos - start};
    if (str_eq_cstr(ident, "@load"))
      return make_token(l, LBF_TOK_LOAD, start, line);
    if (str_eq_cstr(ident, "@if"))
      return make_token(l, LBF_TOK_IF, start, line);
    if (str_eq_cstr(ident, "@else"))
      return make_token(l, LBF_TOK_ELSE, start, line);
    if (str_eq_cstr(ident, "@end"))
      return make_token(l, LBF_TOK_END, start, line);
    return make_token(l, LBF_TOK_ERROR, start, line);
  }
  case '"': {
    while (l->pos < l->len && peek(l) != '\n' && peek(l) != '"')
      advance(l);
    if (peek(l) == '"') {
      auto tok = make_token(l, LBF_TOK_STRING, start + 1, line);
      advance(l);
      return tok;
    }
    return make_token(l, LBF_TOK_ERROR, start, line);
  }
  default: {
    if (is_ident_char(c)) {
      scan_ident_chars(l);
      return make_token(l, LBF_TOK_IDENT, start, line);
    }
    return make_token(l, LBF_TOK_ERROR, start, line);
  }
  }
}

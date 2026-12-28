#include "parser.h"
#include "arena.h"
#include "ast.h"
#include "lexer.h"
#include "str.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  LbfDef *data;
  size_t len;
  size_t cap;
} LbfDefVec;

static void def_vec_push(LbfDefVec *v, LbfDef item) {
  if (v->len == v->cap) {
    v->cap = v->cap == 0 ? 16 : v->cap * 2;
    LbfDef *new_data = realloc(v->data, v->cap * sizeof(LbfDef));
    if (!new_data) {
      fprintf(stderr, "Parser error: out of memory\n");
      exit(1);
    }
    v->data = new_data;
  }
  v->data[v->len++] = item;
}

static void def_vec_free(LbfDefVec *v) {
  free(v->data);
  *v = (LbfDefVec){0};
}

static LbfExpr *alloc_expr(LbfParser *p, LbfExpr val) {
  LbfExpr *e = arena_alloc(p->arena, sizeof(*e));
  *e = val;
  return e;
}

static LbfExpr *alloc_unit(LbfParser *p) {
  LbfExpr *body =
      alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_IDENT, .ident = STR_LIT("x")});
  return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_LAM,
                                 .lam = {.param = STR_LIT("x"), .body = body}});
}

static void error_at(LbfParser *p, LbfToken tok, const char *msg) {
  if (p->err_msg != nullptr)
    return;
  p->err_line = tok.line;
  p->err_lexeme = tok.lexeme;
  p->err_msg = msg;
}

static size_t find_expr_end_line(const LbfParser *p, size_t def_line) {
  LbfLexer tmp = p->lexer;
  auto t = p->cur;
  for (;;) {
    if (t.tag == LBF_TOK_EOF || t.tag == LBF_TOK_ERROR)
      return t.line;
    if (t.tag == LBF_TOK_EQUAL && t.line > def_line)
      return t.line - 1;
    t = lbf_lexer_next(&tmp);
  }
}

static void advance(LbfParser *p) {
  p->cur = /* p->next;
  p->next = */
      lbf_lexer_next(&p->lexer);
  if (p->cur.tag == LBF_TOK_ERROR)
    error_at(p, p->cur, "Lexer error: invalid token");
}

/* static LbfItem parse_item(LbfParser *p) {
  auto tok = p->cur;
  advance(p);
  if (tok.tag == LBF_TOK_LOAD) {
    if (p->cur.tag == LBF_TOK_STRING) {
      Str path = p->cur.lexeme;
      advance(p);
      return (LbfItem){.tag = LBF_ITEM_LOAD, .path = path};
    }
    error_at(p, p->cur, "expected a string");
    return (LbfItem){0};
  }
  if (tok.tag == LBF_TOK_IF) {
    bool not = false;
    if (p->cur.tag == LBF_TOK_BANG) {
      advance(p);
      not = true;
    }
    if (p->cur.tag == LBF_TOK_IDENT) {
      LbfItemSlice item = parse_items(p);
    }
    error_at(p, p->cur, "expected a \"@else\" or \"@end\"");
  }
  if (tok.tag == LBF_TOK_IDENT) {
  }
  error_at(p, tok, "expected a declaration");
  return (LbfItem){0};
}

static LbfItemSlice parse_items(LbfParser *p) {
  LbfItemSlice items = {0};
  LbfItem item = parse_item(p);
  while (p->err_line == 0 && p->cur.tag != LBF_TOK_EOF) {
    items.data[items.len++] = item;
    item = parse_item(p);
  }
  return items;
} */

static bool is_prim_atom(const LbfTokenTag t) {
  return t >= LBF_TOK_PLUS && t <= LBF_TOK_QUESTION;
}

static bool starts_atom(const LbfParser *p) {
  return p->cur.tag == LBF_TOK_IDENT || p->cur.tag == LBF_TOK_LPAREN ||
         p->cur.tag == LBF_TOK_BACKSLASH || is_prim_atom(p->cur.tag);
}

static LbfExpr *parse_expr(LbfParser *p, size_t end_line);

static LbfExpr *parse_atom(LbfParser *p, size_t end_line) {
  switch (p->cur.tag) {
  case LBF_TOK_IDENT: {
    Str name = p->cur.lexeme;
    advance(p);
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_IDENT, .ident = name});
  }
  case LBF_TOK_PLUS:
    advance(p);
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_PRIM, .prim = LBF_PRIM_INC});
  case LBF_TOK_MINUS:
    advance(p);
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_PRIM, .prim = LBF_PRIM_DEC});
  case LBF_TOK_LT:
    advance(p);
    return alloc_expr(p,
                      (LbfExpr){.tag = LBF_EXPR_PRIM, .prim = LBF_PRIM_LEFT});
  case LBF_TOK_GT:
    advance(p);
    return alloc_expr(p,
                      (LbfExpr){.tag = LBF_EXPR_PRIM, .prim = LBF_PRIM_RIGHT});
  case LBF_TOK_DOT:
    advance(p);
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_PRIM, .prim = LBF_PRIM_OUT});
  case LBF_TOK_COMMA:
    advance(p);
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_PRIM, .prim = LBF_PRIM_IN});
  case LBF_TOK_QUESTION:
    advance(p);
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_PRIM, .prim = LBF_PRIM_ISZ});
  case LBF_TOK_BACKSLASH: {
    advance(p);
    if (p->cur.tag != LBF_TOK_IDENT || p->cur.line > end_line) {
      error_at(p, p->cur, "expected an identifier");
      return nullptr;
    }
    auto param = p->cur.lexeme;
    advance(p);
    if (p->cur.tag != LBF_TOK_DOT || p->cur.line > end_line) {
      error_at(p, p->cur, "expected \".\"");
      return nullptr;
    }
    advance(p);
    auto body = parse_expr(p, end_line);
    if (p->err_msg != nullptr)
      return nullptr;
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_LAM,
                                   .lam = {.body = body, .param = param}});
  }
  case LBF_TOK_LPAREN: {
    advance(p);
    if (p->cur.tag == LBF_TOK_RPAREN && p->cur.line <= end_line) {
      advance(p);
      return alloc_unit(p);
    }
    auto expr = parse_expr(p, end_line);
    if (p->err_msg != nullptr)
      return nullptr;
    if (p->cur.tag != LBF_TOK_RPAREN || p->cur.line > end_line) {
      error_at(p, p->cur, "expected \")\"");
      return nullptr;
    }
    advance(p);
    return expr;
  }
  case LBF_TOK_ERROR:
    if (p->err_msg == nullptr)
      error_at(p, p->cur, "Lexer error: invalid token");
    return nullptr;

  default: {
    error_at(p, p->cur, "unexpected token");
    return nullptr;
  }
  }
}

static LbfExpr *parse_expr(LbfParser *p, size_t end_line) {
  if (p->cur.line > end_line || p->cur.tag == LBF_TOK_EOF) {
    error_at(p, p->cur, "expected an expression");
    return nullptr;
  }

  LbfExpr *fn = parse_atom(p, end_line);
  if (p->err_msg != nullptr)
    return nullptr;

  while (starts_atom(p) && p->cur.line <= end_line) {
    LbfExpr *arg = parse_atom(p, end_line);
    if (p->err_msg != nullptr)
      return nullptr;
    fn = alloc_expr(
        p, (LbfExpr){.tag = LBF_EXPR_APP, .app = {.fn = fn, .arg = arg}});
  }
  return fn;
}

static LbfExpr *parse_def_rhs(LbfParser *p, size_t def_line) {
  auto needeq = "expected an identifier or \"=\"";
  if (p->cur.line != def_line) {
    error_at(p, p->cur, needeq);
    return nullptr;
  }
  if (p->cur.tag == LBF_TOK_IDENT) {
    auto param = p->cur.lexeme;
    advance(p);
    auto body = parse_def_rhs(p, def_line);
    if (p->err_msg != nullptr)
      return nullptr;
    return alloc_expr(p, (LbfExpr){.tag = LBF_EXPR_LAM,
                                   .lam = {.body = body, .param = param}});
  }
  if (p->cur.tag != LBF_TOK_EQUAL) {
    error_at(p, p->cur, needeq);
    return nullptr;
  }
  advance(p);
  auto end_line = find_expr_end_line(p, def_line);
  auto expr = parse_expr(p, end_line);
  if (p->err_msg != nullptr)
    return nullptr;
  if (p->cur.tag != LBF_TOK_EOF && p->cur.line <= end_line) {
    error_at(p, p->cur, "unexpected token");
    return nullptr;
  }
  return expr;
}

static LbfDef parse_def(LbfParser *p) {
  if (p->cur.tag != LBF_TOK_IDENT) {
    error_at(p, p->cur, "expected an identifier");
    return (LbfDef){0};
  }
  auto name = p->cur.lexeme;
  auto def_line = p->cur.line;
  advance(p);
  auto expr = parse_def_rhs(p, def_line);
  if (p->err_msg != nullptr)
    return (LbfDef){0};
  return (LbfDef){.name = name, .expr = expr};
}

static LbfParser parser_init(const char *src, size_t len, Arena *arena) {
  LbfParser p = {
      .lexer = lbf_lexer_init(src, len), .err_msg = nullptr, .arena = arena};
  advance(&p);
  // p.next = lbf_lexer_next(&p.lexer);
  return p;
}

LbfParserResult lbf_parse_program(const char *src, size_t len, Arena *arena) {
  auto p = parser_init(src, len, arena);
  LbfDefVec defs = {0};
  for (;;) {
    if (p.cur.tag == LBF_TOK_EOF)
      break;
    auto def = parse_def(&p);
    if (p.err_msg != nullptr) {
      def_vec_free(&defs);
      return (LbfParserResult){.tag = LBF_PARSER_RESULT_ERR,
                               .error = {.err_line = p.err_line,
                                         .err_lexeme = p.err_lexeme,
                                         .err_msg = p.err_msg}};
    }
    def_vec_push(&defs, def);
  }
  if (defs.len == 0) {
    def_vec_free(&defs);
    return (LbfParserResult){
        .tag = LBF_PARSER_RESULT_ERR,
        .error = {.err_line = 1,
                  .err_lexeme = STR_LIT(""),
                  .err_msg = "expected at least one definition"}};
  }
  LbfDef *arr = arena_alloc(arena, defs.len * sizeof(LbfDef));
  memcpy(arr, defs.data, defs.len * sizeof(LbfDef));
  size_t total = defs.len;
  def_vec_free(&defs);
  return (LbfParserResult){
      .tag = LBF_PARSER_RESULT_OK,
      .value = (LbfProgram){
          .data = arr[0],
          .datas = (LbfDefSlice){.data = arr + 1, .len = total - 1}}};
}

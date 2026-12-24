#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#define BRAINFUCK_COMPILER_VERSION "0.1.0"
#define BRAINFUCK_ARRAY_SIZE 30000

typedef unsigned char BrainfuckArray[BRAINFUCK_ARRAY_SIZE];

typedef struct BrainfuckNode BrainfuckNode;

typedef struct {
  BrainfuckNode *nodes;
  size_t len;
} BrainfuckNodeList;

typedef enum {
  NodeInc,
  NodeDec,
  NodeLeft,
  NodeRight,
  NodeWrite,
  NodeRead,
  NodeLoop,
} BrainfuckNodeTag;

struct BrainfuckNode {
  BrainfuckNodeTag tag;
  union {
    int cout;
    BrainfuckNodeList body;
  } value;
};

typedef struct {
  BrainfuckNodeList list;
  size_t cap;
} BrainfuckNodeBuilder;

typedef struct {
  const char *code;
  size_t len;
  size_t pos;
} BrainfuckParser;

typedef struct {
  BrainfuckNodeTag last_op;
  bool is_empty;
  size_t cout;
} BrainfuckParserOpState;

typedef struct {
  BrainfuckArray array;
  size_t pos;
} BrainfuckEvaluatorState;

static void builder_push(BrainfuckNodeBuilder *builder, BrainfuckNode node) {
  if (builder->list.len == builder->cap) {
    builder->cap = builder->cap ? builder->cap * 2 : 16;
    BrainfuckNode *p = realloc(builder->list.nodes, builder->cap * sizeof(*p));
    if (!p) {
      fprintf(stderr, "Parser error: out of memory\n");
      exit(1);
    }
    builder->list.nodes = p;
  }
  builder->list.nodes[builder->list.len++] = node;
}

static void free_nodes(BrainfuckNodeList list) {
  for (size_t i = 0; i < list.len; i++)
    if (list.nodes[i].tag == NodeLoop)
      free_nodes(list.nodes[i].value.body);
  free(list.nodes);
}

static void state_flush(BrainfuckNodeBuilder *builder,
                        BrainfuckParserOpState *state) {
  if (!state->is_empty && state->cout > 0)
    builder_push(builder, (BrainfuckNode){.tag = state->last_op,
                                          .value.cout = state->cout});
  state->is_empty = true;
  state->cout = 0;
}

static void state_feed(BrainfuckNodeBuilder *builder,
                       BrainfuckParserOpState *state, BrainfuckNodeTag cur) {
  if (!state->is_empty && state->last_op == cur) {
    state->cout += 1;
    return;
  }
  state_flush(builder, state);
  state->last_op = cur;
  state->is_empty = false;
  state->cout = 1;
}

static void report_parser_error(BrainfuckParser *parser, const char *msg) {
  size_t line = 1, col = 1;
  for (size_t i = 0; i < parser->pos - 1 && i < parser->len; i += 1) {
    if (parser->code[i] == '\n') {
      line += 1;
      col = 1;
    } else {
      col += 1;
    }
  }
  fprintf(stderr, "Parser error: %s at %zu:%zu\n", msg, line, col);
}

static BrainfuckNodeList parse_nodes(BrainfuckParser *parser, bool isLoop) {
  BrainfuckNodeBuilder builder = {0};
  BrainfuckParserOpState state = (BrainfuckParserOpState){.is_empty = true};
  while (parser->pos < parser->len) {
    char ch = parser->code[parser->pos++];
    // if (ch == '!')
    //   break;
    switch (ch) {
    case '+':
    case '-':
    case '<':
    case '>':
      state_feed(&builder, &state,
                 ch == '+'   ? NodeInc
                 : ch == '-' ? NodeDec
                 : ch == '<' ? NodeLeft
                             : NodeRight);
      break;
    case '.':
      state_flush(&builder, &state);
      builder_push(&builder, (BrainfuckNode){.tag = NodeWrite});
      break;
    case ',':
      state_flush(&builder, &state);
      builder_push(&builder, (BrainfuckNode){.tag = NodeRead});
      break;
    case '[':
      state_flush(&builder, &state);
      builder_push(&builder,
                   (BrainfuckNode){.tag = NodeLoop,
                                   .value.body = parse_nodes(parser, true)});
      break;
    case ']':
      state_flush(&builder, &state);
      if (isLoop)
        return builder.list;
      report_parser_error(parser, "unexpected character \"]\"");
      exit(1);
    default:
      // comments characters
      continue;
    }
  }
  state_flush(&builder, &state);
  if (!isLoop)
    return builder.list;
  report_parser_error(parser, "unexpected EOF, expected \"]\"");
  exit(1);
}

BrainfuckNodeList brainfuck_parse(const char *code, size_t len) {
  BrainfuckParser parser =
      (BrainfuckParser){.code = code, .len = len, .pos = 0};
  return parse_nodes(&parser, false);
}

static void evaluate_body(BrainfuckEvaluatorState *state,
                          BrainfuckNodeList body, bool strict) {
  for (size_t i = 0; i < body.len; i++) {
    BrainfuckNode node = body.nodes[i];
    switch (node.tag) {
    case NodeInc:
      state->array[state->pos] += node.value.cout;
      break;
    case NodeDec:
      state->array[state->pos] -= node.value.cout;
      break;
    case NodeLeft:
      if (state->pos >= node.value.cout) {
        state->pos = state->pos - node.value.cout;
        break;
      }
      if (strict) {
        fprintf(stderr,
                "Runtime error: array out of bounds, accessing position < 0\n",
                state->pos);
        exit(1);
      }
      state->pos = 0;
      break;
    case NodeRight:
      state->pos += node.value.cout;
      if (state->pos < BRAINFUCK_ARRAY_SIZE)
        break;
      if (strict) {
        fprintf(stderr, "Runtime error: array out of bounds, accessing %zu\n",
                state->pos);
        exit(1);
      } else {
        state->pos = BRAINFUCK_ARRAY_SIZE - 1;
      }
      break;
    case NodeWrite:
      putchar(state->array[state->pos]);
      break;
    case NodeRead: {
      int ch = getchar();
      state->array[state->pos] = ch == EOF ? 0 : (unsigned char)ch;
      break;
    }
    case NodeLoop:
      while (state->array[state->pos] != 0)
        evaluate_body(state, node.value.body, strict);
      break;
    }
  }
}

void brainfuck_evaluate(BrainfuckNodeList program, bool strict) {
  BrainfuckEvaluatorState state = (BrainfuckEvaluatorState){0};
  evaluate_body(&state, program, strict);
}

static void translation_emit(FILE *out, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  vfprintf(out, fmt, args);
  va_end(args);
}

static void translation_body(FILE *out, BrainfuckNodeList body, bool strict) {
  for (size_t i = 0; i < body.len; i++) {
    BrainfuckNode node = body.nodes[i];
    switch (node.tag) {
    case NodeInc:
      translation_emit(out, "arr[p] += %d;\n", node.value.cout);
      break;
    case NodeDec:
      translation_emit(out, "arr[p] -= %d;\n", node.value.cout);
      break;
    case NodeLeft:
      if (strict)
        translation_emit(
            out,
            "if (p < %d) { fprintf(stderr, \"Bounds error\\n\"); exit(1); }\n"
            "p -= %d;\n",
            node.value.cout, node.value.cout);
      else
        translation_emit(out, "p -= %d;", node.value.cout);
      break;
    case NodeRight:
      if (strict)
        translation_emit(out,
                         "if (p + %d >= %d) { fprintf(stderr, \"Bounds "
                         "error\\n\"); exit(1); }\n"
                         "p += %d;\n",
                         node.value.cout, BRAINFUCK_ARRAY_SIZE,
                         node.value.cout);
      else
        translation_emit(out, "p += %d;\n", node.value.cout,
                         BRAINFUCK_ARRAY_SIZE, BRAINFUCK_ARRAY_SIZE - 1);
      break;
    case NodeWrite:
      translation_emit(out, "putchar(arr[p]);\n");
      break;
    case NodeRead:
      translation_emit(out, "{ int t = getchar(); arr[p] = t == EOF ? 0 : "
                            "(unsigned char)t; }\n");
      break;
    case NodeLoop:
      translation_emit(out, "while (arr[p] != 0) {\n");
      translation_body(out, node.value.body, strict);
      translation_emit(out, "}\n"); // loop end
      break;
    }
  }
}

void brainfuck_translate(BrainfuckNodeList program, bool strict, FILE *out) {
  translation_emit(out,
                   "#include <stdio.h>\n"
                   "#include <stdlib.h>\n\n"
                   "int main() {\n"
                   "unsigned char arr[%d] = {0};\n"
                   "int p = 0;\n",
                   BRAINFUCK_ARRAY_SIZE);
  translation_body(out, program, strict);
  translation_emit(out, "return 0;\n"
                        "}\n");
}

static char *read_all(FILE *in, size_t *out_len) {
  size_t cap = 4096, len = 0;
  char *buffer = malloc(cap);
  if (!buffer) {
    perror("Failed at malloc in read_from_in\n");
    exit(1);
  }
  size_t n;
  while ((n = fread(buffer + len, 1, cap - len, in)) > 0) {
    len += n;
    if (len == cap) {
      cap *= 2;
      buffer = realloc(buffer, cap);
      if (!buffer) {
        perror("Failed at realloc in read_all\n");
        exit(1);
      }
    }
  }
  if (ferror(in)) {
    perror("Failed at fread in read_all\n");
    free(buffer);
    exit(1);
  }
  *out_len = len;
  return buffer;
}

static char *read_line(FILE *in, size_t *out_len) {
  size_t cap = 128, len = 0;
  char *buffer = malloc(cap);
  if (!buffer) {
    perror("Failed at malloc in read_line\n");
    exit(1);
  }
  int ch;
  while ((ch = fgetc(in)) != EOF && ch != '\n') {
    if (len + 1 >= cap) {
      cap *= 2;
      buffer = realloc(buffer, cap);
      if (!buffer) {
        perror("Failed at realloc in read_line\n");
        free(buffer);
        exit(1);
      }
    }
    buffer[len++] = ch;
  }
  if (ch == EOF && len == 0) {
    free(buffer);
    return NULL;
  }
  buffer[len] = '\0';
  *out_len = len;
  return buffer;
}

#ifdef _WIN32
static int compile_c_to_exe(const char *c_file, const char *exe_file) {
  char abs_c[4096], abs_exe[4096];

  if (!_fullpath(abs_c, c_file, sizeof abs_c)) {
    perror("_fullpath");
    return -1;
  }
  if (!_fullpath(abs_exe, exe_file, sizeof abs_exe)) {
    perror("_fullpath");
    return -1;
  }

  char cmd[8192];
  snprintf(cmd, sizeof cmd, "gcc -x c -O2 %s -o \"%s.exe\"", abs_c, abs_exe);

  fprintf(stderr, "[cc] %s\n", cmd);
  int status = system(cmd);
  if (status != 0) {
    fprintf(stderr, "gcc failed (status %d)\n", status);
    return -1;
  }
  return 0;
}
#else
static int compile_c_to_exe(const char *c_file, const char *exe_file) {
  const char *cc = getenv("CC");
  if (!cc || !*cc)
    cc = "gcc";

  pid_t pid = fork();
  if (pid < 0) {
    perror("fork");
    return -1;
  }
  if (pid == 0) {
    execlp(cc, cc, "-O2", "-o", exe_file, c_file, (char *)NULL);
    perror("exec");
    _exit(127);
  }

  int status;
  if (waitpid(pid, &status, 0) < 0) {
    perror("waitpid");
    return -1;
  }
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
    return -1;
  return 0;
}
#endif

static void print_help(const char *prog) {
  printf("Usage:\n");
  printf("  %s                            REPL\n", prog);
  printf("  %s run  <file.bf>             interpret a program\n", prog);
  printf("  %s build <file.bf> <output>    translate to C\n", prog);
  printf("Options:\n");
  printf("      --no-strict      disable bounds checks\n");
  printf("  -h, --help           show this help\n");
  printf("  -v, --version        show version\n");
}

static void repl_mode(bool strict) {
  printf("Brainfuck version " BRAINFUCK_COMPILER_VERSION " By Arimura Sena");
  printf("Strict mode: %s\n", strict ? "on" : "off");
  printf("Type a Brainfuck program and press Enter.\n");
  printf("Press Ctrl+C or type \".exit\" to exit.\n");

  while (true) {
    printf(">>> ");
    size_t len;
    char *line = read_line(stdin, &len);
    if (!line || strcmp(line, ".exit") == 0)
      break;
    BrainfuckNodeList program = brainfuck_parse(line, len);
    brainfuck_evaluate(program, strict);
    free_nodes(program);
    free(line);
    putchar('\n');
  }
  return;
}

static void run_mode(bool strict, const char *input_file) {
  FILE *in = fopen(input_file, "r");
  if (!in) {
    perror("Failed to open input file");
    exit(1);
    return;
  }
  size_t len;
  char *code = read_all(in, &len);
  BrainfuckNodeList program = brainfuck_parse(code, len);
  fclose(in);
  brainfuck_evaluate(program, strict);
  free_nodes(program);
  free(code);
}

static void build_mode(bool strict, const char *input_file,
                       const char *output_file) {
  FILE *in = fopen(input_file, "r");
  if (!in) {
    perror("Failed to open input file");
    exit(1);
    return;
  }
  size_t len;
  char *code = read_all(in, &len);
  fclose(in);
  BrainfuckNodeList program = brainfuck_parse(code, len);
  FILE *out = fopen(output_file, "w");
  if (!out) {
    perror("Failed to open output file");
    exit(1);
    return;
  }
  brainfuck_translate(program, strict, out);
  fclose(out);
  compile_c_to_exe(output_file, output_file);
  printf("Brainfuck translation written to %s\n", output_file);
  free_nodes(program);
  free(code);
}

int main(int argc, char **argv) {
  enum { REPL, RUN, BUILD } mode = REPL;
  bool strict = true;
  const char *input_file = NULL;
  const char *output_file = NULL;

  for (int i = 1; i < argc; i += 1) {
    if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
      printf("Brainfuck version " BRAINFUCK_COMPILER_VERSION " By Arimura Sena"
             "\n");
      return 0;
    }
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      print_help(/* argv[0] */ "brainfuck");
      return 0;
    }
    if (strcmp(argv[i], "--no-strict") == 0) {
      strict = false;
      continue;
    }
    if (argv[i][0] == '-') {
      fprintf(stderr, "Unknown option: %s\n", argv[i]);
      return 1;
    }
    if (strcmp(argv[i], "run") == 0) {
      mode = RUN;
    } else if (strcmp(argv[i], "build") == 0) {
      mode = BUILD;
    } else if (mode == RUN && input_file == NULL) {
      input_file = argv[i];
    } else if (mode == BUILD && input_file == NULL) {
      input_file = argv[i];
    } else if (mode == BUILD && output_file == NULL) {
      output_file = argv[i];
    } else {
      fprintf(stderr, "Unknown argument: %s\n", argv[i]);
      return 1;
    }
  }

  switch (mode) {
  case REPL:
    repl_mode(strict);
    break;
  case RUN:
    if (input_file == NULL) {
      fprintf(stderr, "No input file specified\n");
      return 1;
    }
    run_mode(strict, input_file);
    break;
  case BUILD:
    if (input_file == NULL || output_file == NULL) {
      fprintf(stderr, "No input or output file specified\n");
      return 1;
    }
    build_mode(strict, input_file, output_file);
    break;
  default:
    fprintf(stderr, "Unknown mode: %d\n", mode);
    return 1;
  }
  return 0;
}

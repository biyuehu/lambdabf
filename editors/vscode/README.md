# Lambda-BF for Visual Studio Code

Syntax highlighting and basic language configuration for **Lambda-BF** (`.lbf`).

## Features

- Syntax highlighting for:
  - Line comments (`# ...`)
  - Preprocessor directives (`@load`, `@if`, `@else`, `@end`, and `!FLAG`)
  - Top-level curried definitions (`name p1 p2 = body`)
  - Lambda abstractions (`\x. body`) without confusing `.` with the output primitive
  - The 7 Brainfuck primitives (`+`, `-`, `>`, `<`, `.`, `,`, `?`)
  - Unit sugar (`()`)
  - Identifiers including `&`, `^`, `*`, `/`, `:`, `` ` ``, `_`, `~`
  - Illegal token highlighting
- Line comment toggling (`#`), bracket matching, and auto-closing pairs for `()`
- Default 2-space indentation for `.lbf` files

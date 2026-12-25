cc := env("clang", "cc")
bin := "build/lbf"
src := "src/*.c"
inc := "-Iinclude"

base_flags := "-std=c23 -Wall -Wextra -Wpedantic -Wshadow -Werror"
san_flags  := "-fno-omit-frame-pointer"

default: debug

debug:
  @mkdir -p build
  {{cc}} {{base_flags}} {{san_flags}} -g -O0 {{inc}} {{src}} -o {{bin}}

release:
  @mkdir -p build
  {{cc}} {{base_flags}} -O2 {{inc}} {{src}} -o {{bin}}

run *args: debug
  ./{{bin}} {{args}}

run-no-opt *args: debug
  ./{{bin}} --no-opt {{args}}

test: debug
  @if [ -d tests ]; then \
    for f in tests/*.lbf; do \
      [ -e "$$f" ] || continue; \
      echo "testing $$f..."; \
      ./{{bin}} "$$f" > /dev/null; \
    done; \
  fi

clean:
  rm -rf build

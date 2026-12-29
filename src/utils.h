#include <stdio.h>
#include <stdlib.h>

char *lbf_read_file(const char *path, size_t *out_len) {
  FILE *in = fopen(path, "rb");
  if (in == nullptr)
    return nullptr;
  size_t cap = 4096, len = 0;
  char *buffer = malloc(cap);
  if (buffer == nullptr) {
    fclose(in);
    return nullptr;
  }
  size_t n;
  while ((n = fread(buffer + len, 1, cap - len, in)) > 0) {
    len += n;
    if (len == cap) {
      cap *= 2;
      char *temp = realloc(buffer, cap);
      if (temp == nullptr) {
        free(buffer);
        fclose(in);
        return nullptr;
      }
      buffer = temp;
    }
  }
  if (ferror(in)) {
    free(buffer);
    fclose(in);
    return nullptr;
  }
  buffer[len] = '\0';
  fclose(in);
  *out_len = len;
  return buffer;
}
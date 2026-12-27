#pragma once
#include <stdalign.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>


typedef struct ArenaChunk ArenaChunk;

struct ArenaChunk {
  struct ArenaChunk *next;
  size_t used;
  size_t cap;
  unsigned char data[];
};

typedef struct {
  ArenaChunk *head;
  size_t default_cap;
} Arena;

static inline size_t arena_align_up(size_t n, size_t align) {
  return (n + align - 1) & ~(align - 1);
}

static inline void arena_init(Arena *a, size_t default_cap) {
  a->head = nullptr;
  a->default_cap = default_cap ? default_cap : 4096;
}

static inline void *arena_alloc(Arena *a, size_t size) {
  size_t aligned_used =
      a->head ? arena_align_up(a->head->used, alignof(max_align_t)) : 0;
  if (!a->head || aligned_used + size > a->head->cap) {
    size_t cap = size > a->default_cap ? size : a->default_cap;
    ArenaChunk *chunk = (ArenaChunk *)malloc(sizeof(ArenaChunk) + cap);
    if (!chunk) {
      fprintf(stderr, "Arena error: out of memory\n");
      exit(1);
    }
    chunk->next = a->head;
    chunk->used = 0;
    chunk->cap = cap;
    a->head = chunk;
    aligned_used = 0;
  }
  void *ptr = a->head->data + aligned_used;
  a->head->used = aligned_used + size;
  return ptr;
}

static inline void arena_free(Arena *a) {
  ArenaChunk *c = a->head;
  while (c) {
    ArenaChunk *next = c->next;
    free(c);
    c = next;
  }
  a->head = nullptr;
}
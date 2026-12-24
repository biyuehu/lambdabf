typedef enum {
  Nothing,
  Just,
} MaybeTag;

#define DefineMaybe(T)                                                         \
  typedef struct {                                                             \
    MaybeTag tag;                                                              \
    T value;                                                                   \
  } Maybe##T;                                                                  \
                                                                               \
  static inline Maybe##T Just##T(T value) {                                    \
    return (Maybe##T){.tag = Just, .value = value};                            \
  }                                                                            \
                                                                               \
  static inline Maybe##T Nothing##T() { return (Maybe##T){.tag = Nothing}; }   \
                                                                               \
  static inline T unwrap##T(Maybe##T maybe) {                                  \
    assert(maybe.tag == Just);                                                 \
    return maybe.value;                                                        \
  }                                                                            \
                                                                               \
  static inline T unwrapOr##T(Maybe##T maybe, T default_value) {               \
    return maybe.tag == Just ? maybe.value : default_value;                    \
  }                                                                            \
                                                                               \
  static inline bool isJust##T(Maybe##T maybe) { return maybe.tag == Just; }   \
                                                                               \
  static inline bool isNothing##T(Maybe##T maybe) {                            \
    return maybe.tag == Nothing;                                               \
  }

// #define Just(ptr)                                                              \
//   ((Maybe){.tag = Just, .value = (ptr)}) #define Nothing(                      \
//       (Maybe){.tag = Nothing, .value = NULL})\

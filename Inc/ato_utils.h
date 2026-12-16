#ifndef ATO_UTILS_H
#define ATO_UTILS_H

#include <stdint.h>

// True if `a` is an array (false for a pointer). GCC builtin, compile time.
#define IS_ARRAY(a)                                                            \
  (!__builtin_types_compatible_p(__typeof__(a), __typeof__(&(a)[0])))

// Number of elements of an array, as a constant expression. Fails to compile
// if given a pointer (where sizeof would silently give a wrong count).
// Can be replaced by C2y _Countof(a) once the toolchain is GCC >= 16.
#define COUNT_OF(a)                                                            \
  (sizeof(a) / sizeof((a)[0]) + 0 * sizeof(char[IS_ARRAY(a) ? 1 : -1]))

#define FOR_EACH(table, iterator) \
  for (__typeof(&(table)[0]) iterator = &(table)[0]; iterator < &(table)[COUNT_OF(table)]; iterator++)

static inline uint32_t nb_bits_set_32(uint32_t a) {
  uint32_t b = (a & 0x55555555) + ((a & 0xaAaAaAaA) >> 1);
  uint32_t c = (b & 0x33333333) + ((b & 0xCcCcCcCc) >> 2);
  uint32_t d = (c & 0x0f0f0f0f) + ((c & 0xf0f0f0f0) >> 4);
  uint32_t e = (d & 0x00ff00ff) + ((d & 0xff00ff00) >> 8);
  return (e & 0x0000ffFF) + ((e & 0xffFF0000) >> 16);
}

static inline uint32_t nb_bits_set_4(uint32_t a) {
  uint32_t b = (a & 0x5) + ((a & 0xa) >> 1);
  return  (b & 0x3) + ((b & 0xC) >> 2);
}

#endif /* ATO_UTILS_H */
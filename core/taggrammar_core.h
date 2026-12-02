#ifndef TAGGRAMMAR_CORE_H
#define TAGGRAMMAR_CORE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum tg_status { TG_OK = 0, TG_INVALID = 1, TG_NO_SPACE = 2, TG_INTERNAL = 3 };
enum tg_class { TG_LETTERS = 1, TG_DIGITS = 2, TG_SEPARATOR = 3 };
typedef struct tg_piece { size_t offset; size_t length; int kind; } tg_piece;

/* Offsets and lengths are bytes. A valid UTF-8 non-ASCII scalar is a letter.
   ASCII punctuation and whitespace are separators. count receives required
   capacity even when TG_NO_SPACE is returned. Empty names are invalid. */
int tg_tokenize(const char *name, size_t length, tg_piece *pieces,
                size_t capacity, size_t *count);
/* Compare class, Unicode scalar count and separator bytes against a pattern. */
int tg_check_shape(const char *name, size_t length, const char *pattern,
                   size_t pattern_length, int *matches);
/* ASCII case-fold and map confusables O/0, I/l/1, S/5, B/8, Z/2.
   Non-ASCII UTF-8 bytes are preserved. out_length excludes the NUL byte. */
int tg_skeleton(const char *name, size_t length, char *out, size_t capacity,
                size_t *out_length);
/* Bounded optimal-string-alignment distance over Unicode scalar values.
   workspace needs 3 * (b_length + 1) size_t entries; result is bound + 1
   when distance exceeds bound. */
int tg_distance(const char *a, size_t a_length, const char *b, size_t b_length,
                size_t bound, size_t *workspace, size_t workspace_length,
                size_t *distance);

#ifdef __cplusplus
}
#endif
#endif

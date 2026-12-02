#ifndef TAGGRAMMAR_ML_H
#define TAGGRAMMAR_ML_H
#include <stddef.h>
#include <stdint.h>
#include "../core/taggrammar_core.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct tg_text { const char *data; size_t length; } tg_text;
enum tg_finding_kind { TG_NONE=0, TG_RARE_SHAPE=1, TG_RARE_WORD=2, TG_CONFUSABLE=3, TG_DUPLICATE=4, TG_WHITESPACE=5, TG_UNUSUAL=6 };
typedef struct tg_result { int kind; double confidence; double surprise; size_t correction_offset; size_t correction_length; size_t family_example_index; size_t surprise_rank; } tg_result;
/* surprise_rank is 1-based in descending surprise among names with no other
   finding; zero means another finding. Equal scores retain input order. Up to
   candidates with a unique trigram and a rare shape are TG_UNUSUAL.
   Each result corresponds to an input name. Corrections are concatenated in the
   caller's byte buffer, not NUL terminated. required receives the total size.
   Results are committed only on success. Invalid names return TG_INVALID.
   Returns 3 on resource exhaustion or another internal failure. */
int tg_learn_score(const tg_text *names, size_t count, tg_result *results, size_t result_capacity, char *corrections, size_t correction_capacity, size_t *required);
/* Family examples refer to the input array. Gaps describe inclusive missing
   integer ranges in names identical outside one digit segment. */
typedef struct tg_family { size_t example_index; size_t count; } tg_family;
typedef struct tg_gap { size_t example_index; size_t digit_offset; size_t digit_length; uint64_t first; uint64_t last; } tg_gap;
int tg_summarize(const tg_text *names, size_t count, tg_family *families, size_t family_capacity, size_t *family_count, tg_gap *gaps, size_t gap_capacity, size_t *gap_count);
/* partner is -1 for no match; confidence measures similarity after rewriting. */
typedef struct tg_match_result { ptrdiff_t partner; double confidence; int needs_human; } tg_match_result;
int tg_match(const tg_text *old_names, size_t old_count, const tg_text *new_names, size_t new_count, tg_match_result *results, size_t capacity);
#ifdef __cplusplus
}
#endif
#endif

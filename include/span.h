#ifndef __SPAN_H__
#define __SPAN_H__

#include <stdint.h>

#include "core/collection/vec.h"
#include "core/string/slice.h"
#include "core/string/string.h"

#define span_invalid ((span_t){.offset = UINT32_MAX, .len = UINT16_MAX})
#define span_eq(a, b) ((a).offset == (b).offset && (a).len == (b).len)
#define span_is_invalid(span)                                                  \
    (span.offset == UINT32_MAX && span.len == UINT16_MAX)

typedef struct
{
    uint32_t offset;
    uint16_t len;
} span_t;

span_t span_merge(span_t self, span_t other);

typedef struct
{
    uint32_t row, col;
} pos_t;

typedef struct
{
    pos_t from, to;
} pos_range_t;

pos_range_t span_to_pos_range(span_t span, string_t *src);
pos_range_t span_to_pos_range_with(span_t span, vec(string_slice_t) * lines);

#endif

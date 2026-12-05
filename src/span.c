#include "span.h"
#include "core/collection/vec.h"
#include "core/string/slice.h"
#include "utils/drop.h"
#include "utils/numeric.h"

span_t span_merge(span_t self, span_t other)
{
    uint32_t start = min(self.offset, other.offset),
             end = max(self.offset + self.len, other.offset + other.len);
    return (span_t){.offset = start, .len = (end - start) + 1};
}

static void offset_to_pos(vec(string_slice_t) const *lines, uint32_t offset,
                          uint32_t *row, uint32_t *col)
{
    uint32_t line_no = 0, last_len = 0;

    for (size_t i = 0; i < lines->len; ++i)
    {
        ++line_no;
        uint32_t len = (uint32_t)lines->data[i].n;

        if (offset <= len)
        {
            *row = line_no;
            *col = offset + 1;
            return;
        }

        offset -= len + 1;
        last_len = len;
    }

    *row = line_no ? line_no : 1;
    *col = last_len ? last_len : 1;
}

pos_range_t span_to_pos_range(span_t span, string_t *src)
{
    drop(vec_free(string_slice_t)) vec(string_slice_t) lines;
    string_lines(src, &lines);

    return span_to_pos_range_with(span, &lines);
}

pos_range_t span_to_pos_range_with(span_t span, vec(string_slice_t) * lines)
{
    pos_range_t range = {0};

    offset_to_pos(lines, span.offset, &range.from.row, &range.from.col);
    offset_to_pos(lines, span.offset + span.len, &range.to.row, &range.to.col);

    return range;
}

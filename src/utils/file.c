#include "utils/file.h"
#include "core/string/string.h"
#include "utils/drop.h"
#include "utils/numeric.h"

static int is_sep(char c) { return c == '/' || c == '\\'; }

int path_common(const char *a, const char *b, char *out, size_t size)
{
    size_t i = 0, last = 0; /* last = length of the common prefix so far */

    while (a[i] && b[i])
    {
        if (is_sep(a[i]) && is_sep(b[i]))
        {
            last = i; /* a full component matched */
        }
        else if (!CHAR_EQ(a[i], b[i]))
        {
            break; /* mismatch inside a component */
        }
        i++;
    }

    /* One or both paths ended: the shorter one may itself be the common
     * directory */
    if (!a[i] && !b[i])
        last = i; /* identical */
    else if (!a[i] && is_sep(b[i]))
        last = i; /* a is a parent of b */
    else if (!b[i] && is_sep(a[i]))
        last = i; /* b is a parent of a */

    /* Keep the root: "/" on Unix, "C:\" on Windows */
    size_t len = last;
    if (len == 0 && is_sep(a[0]) && is_sep(b[0]))
        len = 1;
    if (len == 2 && a[1] == ':')
        len = 3;

    if (len >= size)
        return -1;
    memcpy(out, a, len);
    out[len] = '\0';
    return 0;
}

void path_slice_common(string_t *out, string_slice_t base, string_slice_t other)
{
    drop(string_free) string_t common;
    string_init_wcap(&common, max(base.n, other.n));

    if (path_common(base.data, other.data, common.data, common.cap) != 0)
        return;

    common.len = strlen(common.data);
    string_from(out, base.data + common.len + 1);
}

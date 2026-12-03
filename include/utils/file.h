#ifndef __UTILS_FILE_H__
#define __UTILS_FILE_H__

#include "core/string/slice.h"
#include "core/string/string.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define CHAR_EQ(a, b)                                                          \
    (tolower((unsigned char)(a)) == tolower((unsigned char)(b)))
#else
#define CHAR_EQ(a, b) ((a) == (b))
#endif

#ifdef _WIN32
#include <direct.h>
#define GETCWD(buffer, size) _getcwd(buffer, (int)(size))
#else
#include <unistd.h>
#define GETCWD(buffer, size) getcwd(buffer, size)
#endif

/* Writes the common leading directory of a and b into out.
   Returns 0 on success, -1 if out is too small. Result is "" if nothing is
   shared. */
int path_common(const char *a, const char *b, char *out, size_t size);

void path_slice_common(string_t *out, string_slice_t base,
                       string_slice_t other);

#endif

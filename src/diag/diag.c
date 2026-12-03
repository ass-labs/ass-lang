#include <stdarg.h>
#include <stdlib.h>

#include "core/collection/vec.h"
#include "core/string/string.h"
#include "diag/diag.h"
#include "utils/control.h"
#include "utils/drop.h"
#include "utils/file.h"
#include "utils/text.h"

define_vec(diag_detail_t);

void diag_detail_new(diag_detail_t *det, diag_detail_kind_t kind, span_t span)
{
    det->kind = kind;
    det->span = span;
    string_init_wcap(&det->message, 16);
}

void diag_detail_free(diag_detail_t *det) { string_free(&det->message); }

define_vec(diag_t);

void diag_new(diag_t *diag, span_t span, diag_severity_t sev)
{
    diag->span = span;
    diag->severity = sev;

    string_init_wcap(&diag->message, 16);
    vec_new(diag_detail_t)(&diag->details, diag_detail_free, 2);
    vec_new(diag_t)(&diag->subdiagnostics, diag_free, 2);
}

void diag_free(diag_t *diag)
{
    string_free(&diag->message);
    vec_free(diag_detail_t)(&diag->details);
    vec_free(diag_t)(&diag->subdiagnostics);
}

void diag_note(diag_t *diag, diag_detail_kind_t kind, span_t span,
               char const *fmt, ...)
{
    diag_detail_t *det = vec_expand(diag_detail_t)(&diag->details);

    det->kind = kind;
    det->span = span;

    va_list args;
    va_start(args, fmt);
    bool ok = string_vformat(&det->message, fmt, args);
    va_end(args);

    if (!ok)
        panic("failed to format message string for diagnostic note");
}

void diag_ctx_new(diag_ctx_t *dctx, string_slice_t file_path)
{
    dctx->file_path = file_path;
    dctx->count[0] = dctx->count[1] = 0;
    vec_new(diag_t)(&dctx->list, NULL, 8);
}

void diag_ctx_free(diag_ctx_t *dctx) { vec_free(diag_t)(&dctx->list); }

diag_t *diag_ctx_add(diag_ctx_t *dctx, diag_severity_t severity, span_t span,
                     char const *fmt, ...)
{
    diag_t *diag = vec_expand(diag_t)(&dctx->list);
    diag_new(diag, span, severity);

    va_list args;
    va_start(args, fmt);
    bool ok = string_vformat(&diag->message, fmt, args);
    va_end(args);

    if (!ok)
        panic("failed to format message string for diagnostic");

    if (severity == DIAG_ERROR)
        ++dctx->count[1];
    else
        ++dctx->count[0];

    return diag;
}

// void diag_note(diag_t *diag, uint32_t row, uint32_t col, char const *fmt,
// ...)
// {
//     // diag->has_note = true;
//     // diag->note_row = row;
//     // diag->note_col = col;

//     // va_list args;
//     // va_start(args, fmt);
//     // vsnprintf(diag->note, sizeof(diag->note), fmt, args);
//     // va_end(args);
// }

static int diag_cmp(void const *a, void const *b)
{
    diag_t const *x = a, *y = b;
    return (x->span.offset != y->span.offset)
               ? x->span.offset < y->span.offset ? -1 : 1
               : 0;
}

void diag_snippet_print(char const *file, uint32_t row, uint32_t col,
                        char const *msg)
{
    (void)row, (void)col, (void)msg;
    (void)file;
    // println("%s: %s", file, msg);
}

void diag_ctx_print(diag_ctx_t *dctx, FILE *out)
{
    (void)out;
    qsort(dctx->list.data, dctx->list.len, sizeof(diag_t), diag_cmp);

    drop(string_free) string_t buf;
    string_init_wcap(&buf, dctx->file_path.n);

    for (size_t i = 0; i < dctx->list.len; ++i)
    {
        // diag_t const *d = &dctx->list.data[i];
        if (buf.len == 0)
        {
            if (GETCWD(buf.data, buf.cap) == NULL)
                panic("failed to retrieve the current working directory.");
        }

        drop(string_free) string_t common;
        string_init_wcap(&common, buf.cap);

        path_common(buf.data, dctx->file_path.data, common.data, common.cap);
        common.len = strlen(common.data);

        // fprintf(out, "%s:%u:%u: %s: %s\n",
        //         dctx->file_path.data + common.len + 1, d->row, d->col,
        //         d->severity == DIAG_ERROR ? RED "error" RESET
        //                                   : YELLOW "warning" RESET,
        //         d->msg);
        // diag_snippet_print(dctx->file_path, d->row, d->col, d->msg);

        // if (d->has_note)
        // {
        //     fprintf(out, "%s:%u:%u: " CYAN "note" RESET ": %s\n",
        //             dctx->file_path + common.len + 1, d->note_row,
        //             d->note_col, d->note);
        //     diag_snippet_print(dctx->file_path, d->note_row, d->note_col,
        //                        d->note);
        // }
    }
}

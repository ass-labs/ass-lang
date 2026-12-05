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

#ifndef __CORE_DIAGNOSTIC_H__
#define __CORE_DIAGNOSTIC_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "core/collection/vec.h"
#include "core/string/slice.h"
#include "span.h"

typedef enum : uint8_t
{
    DIAG_ERROR,
    DIAG_WARNING,
} diag_severity_t;

#define DIAG_MSG_MAX 256

typedef enum : uint8_t
{
    DIAG_DET_NOTE,
    DIAG_DET_HELP,
} diag_detail_kind_t;

typedef struct
{
    string_t message;
    span_t span;
    diag_detail_kind_t kind;
} diag_detail_t;

void diag_detail_new(diag_detail_t *det, diag_detail_kind_t kind, span_t span);
void diag_detail_free(diag_detail_t *det);

declare_vec(diag_detail_t);

typedef struct diag_t diag_t;
declare_vec(diag_t);

/// One error or warning, with an optional note pointing at a related place
/// (e.g. the previous declaration of a redefined variable).
struct diag_t
{
    vec(diag_detail_t) details;
    vec(diag_t) subdiagnostics;
    string_t message;
    span_t span;
    diag_severity_t severity;

    // char msg[DIAG_MSG_MAX];
    // char note[DIAG_MSG_MAX];
    // uint32_t row, col, note_row, note_col;
    // /// Order of reporting, keeps diagnostics at the same position in order.
    // size_t seq;
    // diag_severity_t severity;
    // bool has_note;
};

void diag_new(diag_t *diag, span_t span, diag_severity_t sev);
void diag_free(diag_t *diag);

__attribute__((format(printf, 4, 5))) void diag_note(diag_t *diag,
                                                     diag_detail_kind_t kind,
                                                     span_t span,
                                                     char const *fmt, ...);

/// Collects diagnostics so they can be printed sorted by position: some are
/// only found late (e.g. unused variables, at the end of their scope).
typedef struct
{
    vec(diag_t) list;
    string_slice_t file_path;
    size_t count[2]; // 0 - Warning, 1 - Error
} diag_ctx_t;

void diag_ctx_new(diag_ctx_t *dctx, string_slice_t file_path);
void diag_ctx_free(diag_ctx_t *dctx);

/// Adds a diagnostic and returns it, so a note can be attached with
/// `diag_note`.
__attribute__((format(printf, 4, 5))) diag_t *
diag_ctx_add(diag_ctx_t *list, diag_severity_t severity, span_t span,
             char const *fmt, ...);

// __attribute__((format(printf, 4, 5))) void
// diag_note(diag_t *diag, uint32_t row, uint32_t col, char const *fmt, ...);

/// Prints the snippet of the diagnostic
void diag_snippet_print(char const *file, uint32_t row, uint32_t col,
                        char const *msg);

/// Prints the diagnostics sorted by position.
void diag_ctx_print(diag_ctx_t *list, FILE *out);

#endif

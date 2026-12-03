#ifndef __LEXICAL_ANALYZER_H__
#define __LEXICAL_ANALYZER_H__

#include <stdbool.h>
#include <stddef.h>

#include "core/string/slice.h"
#include "diag/diag.h"
#include "lexical/token.h"

typedef struct
{
    vec(token_t) tokens;
    string_slice_t file_path, src;

    /// Position of the next character to analyze
    size_t offset, row, col;
    diag_ctx_t *dctx;
} lexer_t;

/// `file_path` is only used for error messages.
void lexer_new(lexer_t *lexer, diag_ctx_t *dctx, string_slice_t file_path,
               string_slice_t src);
void lexer_free(lexer_t *lexer);

bool lexer_eof(lexer_t *lexer);

/// Tokenizes the whole source into `lexer->tokens`, skipping whitespace.
/// Lexical errors are reported via diagnostics, counted in `lexer->err_count`
/// for backwards compatibility, and emitted as `TOK_UNKNOWN` tokens so
/// analysis can continue past them.
void lexer_analyze(lexer_t *lexer);

#endif

#ifndef __SYNTAX_ANALYZER_H__
#define __SYNTAX_ANALYZER_H__

#include <stdbool.h>

#include "ast/program.h"
#include "core/collection/vec.h"
#include "lexical/analyzer.h"
#include "syntax/parse_tree.h"

typedef token_t const *token_ref_t;
declare_vec(token_ref_t);

typedef struct
{
    parse_tree_t tree;
    vec(token_ref_t) toks;

    /// The tokens of the lexer without comments, ended by `eof`.
    token_t eof;

    string_slice_t file_path;
    diag_ctx_t *dctx;
} parser_t;

/// `lexer` must outlive the parser, the parse trees point to its tokens.
void parser_new(parser_t *parser, lexer_t const *lexer);
void parser_free(parser_t *parser);

/// Runs the parsers enabled in `CONFIG.p_conf` and builds the AST of the
/// program into `program` (which must be initialized). Syntax errors are
/// reported to stderr and make it return `false`.
bool parser_parse(parser_t *parser, program_node_t *program);

#endif

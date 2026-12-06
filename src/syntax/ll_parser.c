#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "diag/diag.h"
#include "syntax/ll_parser.h"
#include "utils/log.h"

#define NO_KIND ((token_kind_t) - 1)

/// What kind of thing the parser was looking for when it failed. Used to pick
/// a pre-determined hint for common mistakes.
typedef enum
{
    CTX_TOKEN,       // a specific token (`want` says which)
    CTX_EXPR,        // an expression operand
    CTX_STMT,        // the start of a statement
    CTX_TYPE,        // a type name in a declaration
    CTX_ASSIGN_OP,   // an assignment operator after an lvalue
    CTX_DECL_SUFFIX, // something unexpected after a declared name
} err_ctx_t;

typedef struct
{
    string_slice_t file_path;

    parse_tree_t *tree;
    diag_ctx_t *dctx;
    token_t const *const *toks;

    size_t n, pos;

    /// Innermost active recovery point. A syntax error unwinds the recursion
    /// to here; whoever installed it then resynchronizes and carries on.
    jmp_buf *on_error;

    bool had_error;
    size_t last_err_pos; // avoids reporting twice at the same token
} ll_parser_t;

static token_kind_t peek(ll_parser_t *p) { return p->toks[p->pos]->kind; }

/* ------------------------------------------------------------------------- */
/* Token classes                                                             */
/* ------------------------------------------------------------------------- */

static bool is_base_type(token_kind_t kind)
{
    return kind == TOK_RW_WNUM || kind == TOK_RW_DNUM || kind == TOK_RW_BOOL ||
           kind == TOK_RW_CHAR;
}

// Every type starts with a base type keyword, so `T[N]` in a declaration can
// never be confused with indexing in an expression.
static bool is_stmt_start(token_kind_t kind)
{
    return kind == TOK_RW_READ || kind == TOK_RW_WRITE || kind == TOK_KW_IF ||
           kind == TOK_KW_WHILE || kind == TOK_NW_LET || kind == TOK_IDENT ||
           is_base_type(kind);
}

static bool is_assign_op(token_kind_t kind)
{
    return kind == TOK_EQ || kind == TOK_PLUS_EQ || kind == TOK_MINUS_EQ ||
           kind == TOK_STAR_EQ || kind == TOK_SLASH_EQ ||
           kind == TOK_SLASH_SLASH_EQ;
}

static bool is_relational_op(token_kind_t kind)
{
    return kind == TOK_GT || kind == TOK_LT || kind == TOK_GT_EQ ||
           kind == TOK_LT_EQ || kind == TOK_EQ_EQ || kind == TOK_BANG_EQ;
}

static bool is_mul_op(token_kind_t kind)
{
    return kind == TOK_STAR || kind == TOK_SLASH || kind == TOK_PERCENT ||
           kind == TOK_SLASH_SLASH;
}

static bool is_literal(token_kind_t kind)
{
    return kind == TOK_INT || kind == TOK_FLOAT || kind == TOK_KW_TRUE ||
           kind == TOK_KW_FALSE || kind == TOK_CHAR || kind == TOK_STR;
}

/* ------------------------------------------------------------------------- */
/* Pre-determined hints for common mistakes                                  */
/* ------------------------------------------------------------------------- */

// Identifiers people type out of habit from other languages.
static char const *const FOREIGN_TYPES[] = {
    "int", "integer", "long",    "short",  "float", "double",
    "var", "auto",    "boolean", "string", "str",   NULL};
static char const *const FOREIGN_OUTPUT[] = {
    "print", "printf", "println", "puts", "cout", "echo", NULL};
static char const *const FOREIGN_INPUT[] = {"scanf", "scan",   "input",
                                            "cin",   "readln", NULL};
static char const *const FOREIGN_ELIF[] = {"elif", "elsif", "elseif", NULL};
static char const *const FOREIGN_LOOPS[] = {"for", "foreach", "until", "do",
                                            NULL};

static bool lexeme_in(token_t const *tok, char const *const *words)
{
    if (tok == NULL)
        return false;
    for (; *words; ++words)
        if (strlen(*words) == tok->lexeme.n &&
            memcmp(tok->lexeme.data, *words, tok->lexeme.n) == 0)
            return true;
    return false;
}

/// Returns a hint for the mistake at the current token, or NULL if the
/// error doesn't match any known pattern.
static char const *hint_for(ll_parser_t *p, err_ctx_t ctx, token_kind_t want)
{
    token_t const *tok = p->toks[p->pos];
    token_t const *prev = p->pos > 0 ? p->toks[p->pos - 1] : NULL;
    token_kind_t got = tok->kind;

    if (got == TOK_EOF)
        return "unexpected end of file; look for an unclosed `{`, `(` or `[`";

    switch (ctx)
    {
        case CTX_TOKEN:
            if (want == TOK_RPAREN && got == TOK_EQ)
                return "`=` is assignment; did you mean `==`?";
            if (want == TOK_RPAREN && got == TOK_LBRACE)
                return "possibly a missing `)` before `{`";
            if (want == TOK_RBRACKET)
                return "possibly a missing `]`";
            if (want == TOK_LPAREN)
                return "conditions and `read`/`write` arguments must be "
                       "wrapped in parentheses";
            if (want == TOK_LBRACE && is_stmt_start(got))
                return "the body of `if`, `else` and `while` must be a "
                       "`{ }` block";
            if (want == TOK_IDENT && (got == TOK_COMMA || got == TOK_RPAREN))
                return "doubled or trailing comma?";
            break;

        case CTX_EXPR:
            if (got == TOK_RPAREN || got == TOK_RBRACE || got == TOK_COMMA ||
                got == TOK_RBRACKET)
                return "empty or incomplete expression";
            if (is_mul_op(got) || is_relational_op(got) || got == TOK_CARET ||
                got == TOK_KW_AND || got == TOK_KW_OR)
                return "two operators in a row, or an operand is missing";
            break;

        case CTX_STMT:
            if (got == TOK_KW_ELSE)
                return "`else` has no matching `if`";
            if (got == TOK_RBRACE)
                return "unmatched `}`";
            if (got == TOK_RBRACKET)
                return "unmatched `]`";
            if (got == TOK_LBRACE)
                return "blocks are only allowed after `if`, `else` and "
                       "`while`";
            if (got == TOK_LBRACKET)
                return "a statement cannot start with an array literal";
            if (is_literal(got))
                return "a statement cannot start with a literal";
            break;

        case CTX_TYPE:
            if (lexeme_in(tok, FOREIGN_TYPES))
                return "no such type; use `wnum`, `dnum`, `bool` or `char`";
            if (got == TOK_IDENT)
                return "declarations need a type before the name, e.g. "
                       "`let wnum x = 0`";
            break;

        case CTX_ASSIGN_OP:
            if (got == TOK_EQ_EQ)
                return "`==` is comparison; did you mean `=`?";
            if (lexeme_in(prev, FOREIGN_TYPES))
                return "no such type; use `wnum`, `dnum`, `bool` or `char`";
            if (lexeme_in(prev, FOREIGN_OUTPUT))
                return "to print, use `write(...)`";
            if (lexeme_in(prev, FOREIGN_INPUT))
                return "to read input, use `read(...)`";
            if (lexeme_in(prev, FOREIGN_ELIF))
                return "use `else if`";
            if (lexeme_in(prev, FOREIGN_LOOPS))
                return "the only loop is `while (...) { ... }`";
            if (got == TOK_IDENT)
                return "two identifiers in a row; missing type or operator?";
            break;

        case CTX_DECL_SUFFIX:
            // C-style `wnum x[10]`
            if (got == TOK_LBRACKET)
                return "put the brackets on the type: `wnum[10] x` "
                       "(or `wnum[] x` for a dynamic array)";
            break;
    }

    return NULL;
}

/* ------------------------------------------------------------------------- */
/* Error reporting                                                           */
/* ------------------------------------------------------------------------- */

/// Reports an error at the current token. Does not unwind.
static void syntax_error(ll_parser_t *p, err_ctx_t ctx, token_kind_t want,
                         char const *expected)
{
    // Only one report per token, so a failed recovery can't cascade.
    bool dup = p->had_error && p->last_err_pos == p->pos;
    p->had_error = true;
    p->last_err_pos = p->pos;
    if (dup)
        return;

    token_t const *tok = p->toks[p->pos];

    char found[96];
    if (tok->kind == TOK_EOF)
        snprintf(found, sizeof(found), "end of file");
    else
        snprintf(found, sizeof(found), "`%.*s`", (int)tok->lexeme.n,
                 tok->lexeme.data);

    diag_t *d = diag_ctx_add(p->dctx, DIAG_ERROR, tok->span,
                             "expected %s, found %s", expected, found);

    char const *hint = hint_for(p, ctx, want);
    if (d != NULL && hint != NULL)
        diag_note(d, DIAG_DET_HELP, tok->span, "%s", hint);
}

/// Reports an error and unwinds to the innermost recovery point.
_Noreturn static void syntax_error_fatal(ll_parser_t *p, err_ctx_t ctx,
                                         token_kind_t want,
                                         char const *expected)
{
    syntax_error(p, ctx, want, expected);
    longjmp(*p->on_error, 1);
}

/// Consumes the current token as a leaf of `parent`.
static void shift(ll_parser_t *p, pt_node_t *parent)
{
    pt_add_child(parent, pt_new_leaf(p->tree, p->toks[p->pos]));
    if (p->toks[p->pos]->kind != TOK_EOF)
        ++p->pos;
}

static void expect(ll_parser_t *p, pt_node_t *parent, token_kind_t kind)
{
    if (peek(p) != kind)
    {
        char expected[64];
        terminal_desc(expected, sizeof(expected), kind);
        syntax_error_fatal(p, CTX_TOKEN, kind, expected);
    }

    shift(p, parent);
}

/// Parses a nonterminal deriving a single token, e.g. `<add_op> ::= "+"`.
static pt_node_t *token_rule(ll_parser_t *p, gsym_t nt)
{
    pt_node_t *node = pt_new_node(p->tree, nt);
    shift(p, node);
    return node;
}

/* ------------------------------------------------------------------------- */
/* Panic-mode recovery                                                       */
/* ------------------------------------------------------------------------- */

/// True if the current IDENT begins `<ident> { "[" ... "]" } <assign_op>`.
/// Balanced `[...]` groups are skipped. Gives up at EOF or at a brace, since
/// brackets never legitimately span a block boundary.
static bool ident_then_assign(ll_parser_t *p)
{
    size_t i = p->pos + 1;

    while (p->toks[i]->kind == TOK_LBRACKET)
    {
        int depth = 0;
        for (;; ++i)
        {
            token_kind_t k = p->toks[i]->kind;
            if (k == TOK_EOF || k == TOK_LBRACE || k == TOK_RBRACE)
                return false;
            if (k == TOK_LBRACKET)
                ++depth;
            else if (k == TOK_RBRACKET && --depth == 0)
                break;
        }
        ++i; // past the matching `]`
    }

    return is_assign_op(p->toks[i]->kind);
}

/// A token that very likely begins a fresh statement. A bare identifier only
/// counts when it's followed by an assignment operator (possibly after index
/// brackets), since identifiers also show up in the middle of expressions.
static bool is_sync_start(ll_parser_t *p)
{
    token_kind_t k = peek(p);

    // `else if` is part of the previous statement, not a new one.
    if (k == TOK_KW_IF && p->pos > 0 &&
        p->toks[p->pos - 1]->kind == TOK_KW_ELSE)
        return false;

    if (k == TOK_IDENT)
        return ident_then_assign(p);

    return is_stmt_start(k);
}

/// Discards tokens until a safe place to resume: the start of a statement,
/// the `}` closing the current block, or EOF. Nested `{ ... }` and `[ ... ]`
/// groups are skipped whole. Always consumes at least the token at `start` if
/// the parser hasn't moved past it, so the caller can't loop forever.
static void synchronize(ll_parser_t *p, size_t start)
{
    int braces = 0, brackets = 0;

    while (peek(p) != TOK_EOF)
    {
        token_kind_t k = peek(p);

        if (k == TOK_LBRACE)
            ++braces;
        else if (k == TOK_RBRACE)
        {
            if (braces == 0)
                break; // belongs to the enclosing block
            --braces;
            brackets = 0; // an unclosed `[` must not swallow a block end
        }
        else if (k == TOK_LBRACKET)
            ++brackets;
        else if (k == TOK_RBRACKET)
        {
            if (brackets > 0)
                --brackets;
        }
        else if (braces == 0 && brackets == 0 && p->pos > start &&
                 is_sync_start(p))
            break;

        ++p->pos;
    }
}

/// Reports a token that can't start a statement and skips past it.
static void skip_unexpected(ll_parser_t *p)
{
    size_t start = p->pos;
    syntax_error(p, CTX_STMT, NO_KIND, "a statement");

    if (peek(p) == TOK_RBRACE) // stray `}` at top level
        ++p->pos;
    else
        synchronize(p, start);
}

static pt_node_t *stmt(ll_parser_t *p);
static pt_node_t *expr(ll_parser_t *p);
static pt_node_t *unary_expr(ll_parser_t *p);

/// Parses one statement. On a syntax error the diagnostic has already been
/// recorded; this skips to the next statement boundary and returns NULL so
/// the caller can simply drop the broken statement and keep going.
///
/// Note: the half-built subtree is not attached anywhere. This assumes
/// `pt_new_*` allocates from `p->tree` (arena), so nothing leaks.
static pt_node_t *stmt_or_recover(ll_parser_t *p)
{
    jmp_buf *saved = p->on_error;
    jmp_buf here;
    size_t start = p->pos;
    pt_node_t *volatile node = NULL;

    p->on_error = &here;
    if (setjmp(here) == 0)
        node = stmt(p);
    else
        synchronize(p, start);
    p->on_error = saved;

    return node;
}

/* ------------------------------------------------------------------------- */
/* Grammar                                                                   */
/* ------------------------------------------------------------------------- */

// <ident> ::= IDENT
static pt_node_t *ident(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_IDENT);
    expect(p, node, TOK_IDENT);
    return node;
}

// <literal> ::= <wnum_lit> | <dnum_lit> | <bool_lit> | <char_lit>
//             | <string_lit>
static pt_node_t *literal(ll_parser_t *p)
{
    gsym_t lit;
    switch (peek(p))
    {
        case TOK_INT:
            lit = NT_WNUM_LIT;
            break;
        case TOK_FLOAT:
            lit = NT_DNUM_LIT;
            break;
        case TOK_KW_TRUE:
        case TOK_KW_FALSE:
            lit = NT_BOOL_LIT;
            break;
        case TOK_CHAR:
            lit = NT_CHAR_LIT;
            break;
        case TOK_STR:
            lit = NT_STRING_LIT;
            break;
        default:
            syntax_error_fatal(p, CTX_EXPR, NO_KIND, "a literal");
    }

    pt_node_t *node = pt_new_node(p->tree, NT_LITERAL);
    pt_add_child(node, token_rule(p, lit));
    return node;
}

// <array_lit> ::= "[" [ <expr> { "," <expr> } ] "]"
//
// Flat children: "[", then exprs separated by "," leaves, then "]".
static pt_node_t *array_lit(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_ARRAY_LIT);
    expect(p, node, TOK_LBRACKET);

    if (peek(p) != TOK_RBRACKET)
    {
        pt_add_child(node, expr(p));
        while (peek(p) == TOK_COMMA)
        {
            shift(p, node);
            pt_add_child(node, expr(p));
        }
    }

    expect(p, node, TOK_RBRACKET);
    return node;
}

// <primary> ::= <ident> | <literal> | <array_lit> | "(" <expr> ")"
static pt_node_t *primary(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_PRIMARY);

    switch (peek(p))
    {
        case TOK_IDENT:
            pt_add_child(node, ident(p));
            break;
        case TOK_INT:
        case TOK_FLOAT:
        case TOK_KW_TRUE:
        case TOK_KW_FALSE:
        case TOK_CHAR:
        case TOK_STR:
            pt_add_child(node, literal(p));
            break;
        case TOK_LBRACKET:
            pt_add_child(node, array_lit(p));
            break;
        case TOK_LPAREN:
            shift(p, node);
            pt_add_child(node, expr(p));
            expect(p, node, TOK_RPAREN);
            break;
        default:
            syntax_error_fatal(p, CTX_EXPR, NO_KIND, "an expression");
    }

    return node;
}

/// Parses `{ "[" <expr> "]" }` into `node` as flat children
/// ("[", expr, "]") triples.
static void index_suffixes(ll_parser_t *p, pt_node_t *node)
{
    while (peek(p) == TOK_LBRACKET)
    {
        shift(p, node);
        pt_add_child(node, expr(p));
        expect(p, node, TOK_RBRACKET);
    }
}

// <postfix_expr> ::= <primary> { "[" <expr> "]" }
static pt_node_t *postfix_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_POSTFIX_EXPR);
    pt_add_child(node, primary(p));
    index_suffixes(p, node);
    return node;
}

// <lvalue> ::= <ident> { "[" <expr> "]" }
static pt_node_t *lvalue(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_LVALUE);
    pt_add_child(node, ident(p));
    index_suffixes(p, node);
    return node;
}

// <pow_expr> ::= <postfix_expr> [ <pow_op> <unary_expr> ]
static pt_node_t *pow_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_POW_EXPR);
    pt_add_child(node, postfix_expr(p));

    if (peek(p) == TOK_CARET)
    {
        pt_add_child(node, token_rule(p, NT_POW_OP));
        pt_add_child(node, unary_expr(p));
    }

    return node;
}

// <unary_expr> ::= <unary_op> <pow_expr> | <pow_expr>
static pt_node_t *unary_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_UNARY_EXPR);

    if (peek(p) == TOK_PLUS || peek(p) == TOK_MINUS)
        pt_add_child(node, token_rule(p, NT_UNARY_OP));
    pt_add_child(node, pow_expr(p));

    return node;
}

// <mul_expr> ::= <unary_expr> { <mul_op> <unary_expr> }
static pt_node_t *mul_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_MUL_EXPR);
    pt_add_child(node, unary_expr(p));

    while (is_mul_op(peek(p)))
    {
        pt_add_child(node, token_rule(p, NT_MUL_OP));
        pt_add_child(node, unary_expr(p));
    }

    return node;
}

// <add_expr> ::= <mul_expr> { <add_op> <mul_expr> }
static pt_node_t *add_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_ADD_EXPR);
    pt_add_child(node, mul_expr(p));

    while (peek(p) == TOK_PLUS || peek(p) == TOK_MINUS)
    {
        pt_add_child(node, token_rule(p, NT_ADD_OP));
        pt_add_child(node, mul_expr(p));
    }

    return node;
}

// <rel_expr> ::= <add_expr> [ <relational_op> <add_expr> ]
static pt_node_t *rel_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_REL_EXPR);
    pt_add_child(node, add_expr(p));

    if (is_relational_op(peek(p)))
    {
        pt_add_child(node, token_rule(p, NT_RELATIONAL_OP));
        pt_add_child(node, add_expr(p));
    }

    return node;
}

// <not_expr> ::= <not_op> <not_expr> | <rel_expr>
static pt_node_t *not_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_NOT_EXPR);

    if (peek(p) == TOK_KW_NOT)
    {
        pt_add_child(node, token_rule(p, NT_NOT_OP));
        pt_add_child(node, not_expr(p));
    }
    else
        pt_add_child(node, rel_expr(p));

    return node;
}

// <and_expr> ::= <not_expr> { <and_op> <not_expr> }
static pt_node_t *and_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_AND_EXPR);
    pt_add_child(node, not_expr(p));

    while (peek(p) == TOK_KW_AND)
    {
        pt_add_child(node, token_rule(p, NT_AND_OP));
        pt_add_child(node, not_expr(p));
    }

    return node;
}

// <or_expr> ::= <and_expr> { <or_op> <and_expr> }
static pt_node_t *or_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_OR_EXPR);
    pt_add_child(node, and_expr(p));

    while (peek(p) == TOK_KW_OR)
    {
        pt_add_child(node, token_rule(p, NT_OR_OP));
        pt_add_child(node, and_expr(p));
    }

    return node;
}

// <expr> ::= <or_expr>
static pt_node_t *expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_EXPR);
    pt_add_child(node, or_expr(p));
    return node;
}

// <bool_expr> ::= <expr>
static pt_node_t *bool_expr(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_BOOL_EXPR);
    pt_add_child(node, expr(p));
    return node;
}

// <blk> ::= "{" { <stmt> } "}"
//
// Recovers per statement: a broken statement is dropped and parsing resumes
// at the next one, so several errors in one block are all reported.
static pt_node_t *blk(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_BLK);
    expect(p, node, TOK_LBRACE);

    while (peek(p) != TOK_RBRACE && peek(p) != TOK_EOF)
    {
        if (is_stmt_start(peek(p)))
        {
            pt_node_t *s = stmt_or_recover(p);
            if (s != NULL)
                pt_add_child(node, s);
        }
        else
            skip_unexpected(p);
    }

    expect(p, node, TOK_RBRACE); // fatal at EOF: "unclosed `{`" hint
    return node;
}

// <input_stmt> ::= "read" "(" <input_list> ")"
// <input_list> ::= <lvalue> { "," <lvalue> }
static pt_node_t *input_stmt(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_INPUT_STMT);
    expect(p, node, TOK_RW_READ);
    expect(p, node, TOK_LPAREN);

    pt_node_t *list = pt_new_node(p->tree, NT_INPUT_LIST);
    pt_add_child(list, lvalue(p));
    while (peek(p) == TOK_COMMA)
    {
        shift(p, list);
        pt_add_child(list, lvalue(p));
    }
    pt_add_child(node, list);

    expect(p, node, TOK_RPAREN);
    return node;
}

// <output_item> ::= <expr>
static pt_node_t *output_item(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_OUTPUT_ITEM);
    pt_add_child(node, expr(p));
    return node;
}

// <output_stmt> ::= "write" "(" <output_list> ")"
// <output_list> ::= <output_item> { "," <output_item> }
static pt_node_t *output_stmt(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_OUTPUT_STMT);
    expect(p, node, TOK_RW_WRITE);
    expect(p, node, TOK_LPAREN);

    pt_node_t *list = pt_new_node(p->tree, NT_OUTPUT_LIST);
    pt_add_child(list, output_item(p));
    while (peek(p) == TOK_COMMA)
    {
        shift(p, list);
        pt_add_child(list, output_item(p));
    }
    pt_add_child(node, list);

    expect(p, node, TOK_RPAREN);
    return node;
}

// <cond_stmt> ::= "if" "(" <bool_expr> ")" <blk>
//                 [ "else" ( <cond_stmt> | <blk> ) ]
static pt_node_t *cond_stmt(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_COND_STMT);
    expect(p, node, TOK_KW_IF);
    expect(p, node, TOK_LPAREN);
    pt_add_child(node, bool_expr(p));
    expect(p, node, TOK_RPAREN);
    pt_add_child(node, blk(p));

    if (peek(p) != TOK_KW_ELSE)
        return node;

    shift(p, node);
    if (peek(p) == TOK_KW_IF)
        pt_add_child(node, cond_stmt(p));
    else if (peek(p) == TOK_LBRACE)
        pt_add_child(node, blk(p));
    else
        syntax_error_fatal(p, CTX_TOKEN, NO_KIND, "`if` or `{`");

    return node;
}

// <iter_stmt> ::= "while" "(" <bool_expr> ")" <blk>
static pt_node_t *iter_stmt(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_ITER_STMT);
    expect(p, node, TOK_KW_WHILE);
    expect(p, node, TOK_LPAREN);
    pt_add_child(node, bool_expr(p));
    expect(p, node, TOK_RPAREN);
    pt_add_child(node, blk(p));
    return node;
}

// <array_suffix> ::= "[" [ <expr> ] "]"      // empty = dynamic, expr = static
static pt_node_t *array_suffix(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_ARRAY_SUFFIX);
    expect(p, node, TOK_LBRACKET);
    if (peek(p) != TOK_RBRACKET) // T[N]; otherwise T[]
        pt_add_child(node, expr(p));
    expect(p, node, TOK_RBRACKET);
    return node;
}

// <type>      ::= <base_type> { <array_suffix> }
// <base_type> ::= "wnum" | "dnum" | "bool" | "char"
static pt_node_t *type_spec(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_TYPE);

    if (!is_base_type(peek(p)))
        syntax_error_fatal(p, CTX_TYPE, NO_KIND,
                           "a type (`wnum`, `dnum`, `bool` or `char`)");
    pt_add_child(node, token_rule(p, NT_BASE_TYPE));

    while (peek(p) == TOK_LBRACKET)
        pt_add_child(node, array_suffix(p));

    return node;
}

// <decl_assign> ::= <ident> [ "=" <expr> ]
static pt_node_t *decl_assign(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_DECL_ASSIGN);
    pt_add_child(node, ident(p));

    // C-style `wnum x[10]`: catch it here for a targeted hint.
    if (peek(p) == TOK_LBRACKET)
        syntax_error_fatal(p, CTX_DECL_SUFFIX, NO_KIND,
                           "`=`, `,` or the end of the declaration");

    if (peek(p) == TOK_EQ)
    {
        shift(p, node);
        pt_add_child(node, expr(p));
    }

    return node;
}

// <decl_stmt> ::= [ "let" ] <type> <decl_assign> { "," <decl_assign> }
static pt_node_t *decl_stmt(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_DECL_STMT);
    if (peek(p) == TOK_NW_LET)
        shift(p, node);

    pt_add_child(node, type_spec(p));

    pt_add_child(node, decl_assign(p));
    while (peek(p) == TOK_COMMA)
    {
        shift(p, node);
        pt_add_child(node, decl_assign(p));
    }

    return node;
}

// <assign_stmt> ::= <lvalue> <assign_op> <expr>
static pt_node_t *assign_stmt(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_ASSIGN_STMT);
    pt_add_child(node, lvalue(p));

    if (!is_assign_op(peek(p)))
        syntax_error_fatal(p, CTX_ASSIGN_OP, NO_KIND,
                           "an assignment operator (`=`, `+=`, `-=`, `*=`, "
                           "`/=` or `//=`)");
    pt_add_child(node, token_rule(p, NT_ASSIGN_OP));
    pt_add_child(node, expr(p));

    return node;
}

// <stmt> ::= <input_stmt> | <output_stmt> | <cond_stmt> | <iter_stmt>
//          | <decl_stmt> | <assign_stmt>
static pt_node_t *stmt(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_STMT);
    token_kind_t kind = peek(p);

    if (kind == TOK_RW_READ)
        pt_add_child(node, input_stmt(p));
    else if (kind == TOK_RW_WRITE)
        pt_add_child(node, output_stmt(p));
    else if (kind == TOK_KW_IF)
        pt_add_child(node, cond_stmt(p));
    else if (kind == TOK_KW_WHILE)
        pt_add_child(node, iter_stmt(p));
    else if (kind == TOK_NW_LET || is_base_type(kind))
        pt_add_child(node, decl_stmt(p));
    else if (kind == TOK_IDENT)
        pt_add_child(node, assign_stmt(p));
    else
        syntax_error_fatal(p, CTX_STMT, NO_KIND, "a statement");

    return node;
}

// <program>   ::= <stmt_list>
// <stmt_list> ::= { <stmt> }
static pt_node_t *program(ll_parser_t *p)
{
    pt_node_t *node = pt_new_node(p->tree, NT_PROGRAM);

    pt_node_t *list = pt_new_node(p->tree, NT_STMT_LIST);
    while (peek(p) != TOK_EOF)
    {
        if (is_stmt_start(peek(p)))
        {
            pt_node_t *s = stmt_or_recover(p);
            if (s != NULL)
                pt_add_child(list, s);
        }
        else
            skip_unexpected(p);
    }
    pt_add_child(node, list);

    return node;
}

/// Returns true if the program parsed without any syntax error. On false,
/// every error found has been reported to `dctx`, and `tree->root` (if set)
/// is incomplete and must not be used for later phases.
bool ll_parse(diag_ctx_t *dctx, parse_tree_t *tree, string_slice_t file_path,
              token_t const *const *toks, size_t n)
{
    jmp_buf top;
    ll_parser_t p = {.dctx = dctx,
                     .tree = tree,
                     .file_path = file_path,
                     .toks = toks,
                     .n = n,
                     .pos = 0,
                     .on_error = &top,
                     .had_error = false,
                     .last_err_pos = (size_t)-1};

    // Safety net: every statement has its own recovery point, so this should
    // only fire for an error outside any statement.
    if (setjmp(top) != 0)
        return false;

    tree->root = program(&p);

    return !p.had_error;
}

#ifndef __AST_EXPR_H__
#define __AST_EXPR_H__

#include <stdbool.h>
#include <stdint.h>

#include "core/collection/vec.h"
#include "lexical/token.h"

typedef struct expr_t expr_t;

// Declared before `struct expr_t` because the array literal stores a
// `vec(expr_ptr_t)` by value, which needs the vec type to be complete. This
// is fine: `expr_ptr_t` is just a pointer to a forward-declared struct.
typedef expr_t *expr_ptr_t;
declare_vec(expr_ptr_t);

struct expr_t
{
    union expr_data_t
    {
        /// `123`, `1.5`, `True`, `'a'`, `"text"`
        token_t literal;
        /// `x`
        token_t ident;
        // TODO: maybe add postfix unary operation support
        /// `-x`, `NOT p`
        struct unary_expr_t
        {
            token_t op;
            expr_t *operand;
        } unary;
        /// `a + b`, `x < 3`, `p AND q`
        struct binary_expr_t
        {
            token_t op;
            expr_t *lhs, *rhs;
        } binary;
        /// `xs[i]`, `grid[i][j]` (nests to the left: index(index(grid, i), j)).
        /// `lbracket` is the `[`, where diagnostics should point.
        struct index_expr_t
        {
            token_t lbracket;
            expr_t *base, *index;
        } index;
        /// `[1, 2, 3]`, `[]`. `lbracket` is the opening `[`.
        struct array_lit_expr_t
        {
            token_t lbracket;
            vec(expr_ptr_t) elems;
        } array_lit;
    } data;

    enum expr_kind_t : uint8_t
    {
        EXPR_LITERAL,
        EXPR_IDENT,
        EXPR_UNARY,
        EXPR_BINARY,
        EXPR_INDEX,
        EXPR_ARRAY_LIT,
    } kind;

    span_t span;
};

typedef enum expr_kind_t expr_kind_t;

expr_t *expr_new_literal(token_t literal);
expr_t *expr_new_ident(token_t ident);
expr_t *expr_new_unary(token_t op, expr_t *operand);
expr_t *expr_new_binary(token_t op, expr_t *lhs, expr_t *rhs);
expr_t *expr_new_index(token_t lbracket, expr_t *base, expr_t *index);

/// Creates an array literal with no elements. The caller pushes elements into
/// `data.array_lit.elems`; the vector owns them.
expr_t *expr_new_array_lit(token_t lbracket);

/// Frees `expr` and its sub-expressions.
void expr_free(expr_t *expr);
/// `expr_free` for vectors of `expr_ptr_t`.
void expr_ptr_free(expr_ptr_t *expr);

/// An lvalue is an identifier, or an index chain rooted at one. The grammar
/// already guarantees this for assignment and `read` targets.
static inline bool expr_is_lvalue(expr_t const *expr)
{
    while (expr->kind == EXPR_INDEX)
        expr = expr->data.index.base;
    return expr->kind == EXPR_IDENT;
}

#endif

#ifndef __AST_STMT_H__
#define __AST_STMT_H__

#include "ast/expr.h"
#include "ast/ty.h"
#include "core/collection/vec.h"

struct block_t;

/// One declared variable of a declaration, `x` or `x = <val>`.
typedef struct
{
    token_t name;
    /// `NULL` when the variable is declared without a value.
    expr_t *val;
} decl_item_t;

static inline span_t decl_item_span(decl_item_t const *item)
{
    return item->val != NULL ? span_merge(item->name.span, item->val->span)
                             : item->name.span;
}

declare_vec(decl_item_t);

void decl_item_free(decl_item_t *item);

typedef struct
{
    union stmt_data_t
    {
        /// `[let] <ty> a = 1, b`, where `<ty>` may be an array type such as
        /// `wnum[]` or `wnum[3][4]`. The declaration owns `ty` (release it
        /// with `ty_free`).
        struct decl_stmt_t
        {
            n_ty_t ty;
            vec(decl_item_t) items;
        } decl;

        /// `x = <val>`, `xs[i] += <val>`, ...
        struct assign_stmt_t
        {
            /// An lvalue: an identifier, or an index chain rooted at one
            /// (`expr_is_lvalue`).
            expr_t *target;
            token_t op;
            expr_t *val;
        } assign;

        /// `if (<cond>) { ... } [else { ... }]`. An `else if` is an
        /// `alternate` block holding the nested `if` statement alone.
        struct if_stmt_t
        {
            expr_t *cond;
            struct block_t *consequent;
            /// `NULL` without an `else` branch.
            struct block_t *alternate;
        } _if;

        /// `while (<cond>) { ... }`
        struct while_stmt_t
        {
            expr_t *cond;
            struct block_t *body;
        } _while;

        /// `read(a, xs[i])`. Every target is an lvalue.
        struct input_stmt_t
        {
            vec(expr_ptr_t) targets;
        } input;

        /// `write("x = ", x)`
        struct output_stmt_t
        {
            vec(expr_ptr_t) vals;
        } output;
    } data;

    enum stmt_kind_t : uint8_t
    {
        STMT_DECL,
        STMT_ASSIGN,
        STMT_IF,
        STMT_WHILE,
        STMT_INPUT,
        STMT_OUTPUT,
    } kind;

    span_t span;
} stmt_t;

typedef enum stmt_kind_t stmt_kind_t;

declare_vec(stmt_t);

/// Frees the contents of `stmt` (statements are stored by value).
void stmt_free(stmt_t *stmt);

#endif

#include <stdlib.h>

#include "ast/expr.h"
#include "utils/control.h"

define_vec(expr_ptr_t);

static expr_t *expr_alloc(expr_kind_t kind)
{
    expr_t *expr = malloc(sizeof(expr_t));
    if (expr == NULL)
        panic("failed to allocate expr");

    expr->kind = kind;
    return expr;
}

expr_t *expr_new_literal(token_t literal)
{
    expr_t *expr = expr_alloc(EXPR_LITERAL);
    expr->data.literal = literal;
    expr->span = expr->data.literal.span;
    return expr;
}

expr_t *expr_new_ident(token_t ident)
{
    expr_t *expr = expr_alloc(EXPR_IDENT);
    expr->data.ident = ident;
    expr->span = expr->data.ident.span;
    return expr;
}

expr_t *expr_new_unary(token_t op, expr_t *operand)
{
    expr_t *expr = expr_alloc(EXPR_UNARY);
    expr->data.unary = (struct unary_expr_t){op, operand};
    // TODO
    expr->span =
        span_merge(expr->data.unary.op.span, expr->data.unary.operand->span);
    return expr;
}

expr_t *expr_new_binary(token_t op, expr_t *lhs, expr_t *rhs)
{
    expr_t *expr = expr_alloc(EXPR_BINARY);
    expr->data.binary = (struct binary_expr_t){op, lhs, rhs};
    expr->span =
        span_merge(expr->data.binary.lhs->span, expr->data.binary.rhs->span);
    return expr;
}

expr_t *expr_new_index(token_t lbracket, expr_t *base, expr_t *index)
{
    expr_t *expr = expr_alloc(EXPR_INDEX);
    expr->data.index = (struct index_expr_t){lbracket, base, index};
    return expr;
}

expr_t *expr_new_array_lit(token_t lbracket)
{
    expr_t *expr = expr_alloc(EXPR_ARRAY_LIT);
    expr->data.array_lit.lbracket = lbracket;
    vec_new(expr_ptr_t)(&expr->data.array_lit.elems, expr_ptr_free, 4);
    return expr;
}

void expr_free(expr_t *expr)
{
    if (expr == NULL)
        return;

    switch (expr->kind)
    {
        case EXPR_UNARY:
            expr_free(expr->data.unary.operand);
            break;
        case EXPR_BINARY:
            expr_free(expr->data.binary.lhs);
            expr_free(expr->data.binary.rhs);
            break;
        case EXPR_INDEX:
            expr_free(expr->data.index.base);
            expr_free(expr->data.index.index);
            break;
        case EXPR_ARRAY_LIT:
            // the vector's element destructor (expr_ptr_free) frees each
            // element; rename `vec_free` if your vec API calls it otherwise
            vec_free(expr_ptr_t)(&expr->data.array_lit.elems);
            break;
        default:
            break;
    }

    free(expr);
}

void expr_ptr_free(expr_ptr_t *expr) { expr_free(*expr); }

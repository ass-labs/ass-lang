#include "syntax/lower.h"
#include "ast/block.h"
#include "syntax/parse_tree.h"
#include "utils/guard.h"

static pt_node_t const *child(pt_node_t const *node, size_t i)
{
    return node->children.data[i];
}

/// Token of a nonterminal deriving a single token, e.g. `<add_op> => +`.
static token_t leaf_tok(pt_node_t const *node) { return *child(node, 0)->tok; }

/// Token of a leaf node itself, e.g. the `[` shifted straight into a parent.
static token_t tok_of(pt_node_t const *leaf) { return *leaf->tok; }

static expr_t *lower_expr(pt_node_t const *node);

// <ident> { "[" <expr> "]" }   or   <primary> { "[" <expr> "]" }
//
// Children are the base followed by ("[", expr, "]") triples. Folded to the
// left, so `a[i][j]` is index(index(a, i), j).
static expr_t *lower_indexed(pt_node_t const *node)
{
    size_t len = node->children.len;
    expr_t *base = lower_expr(child(node, 0));

    for (size_t i = 1; i + 2 < len; i += 3)
    {
        span_t prev_span = base->span;
        base = expr_new_index(tok_of(child(node, i)), base,
                              lower_expr(child(node, i + 1)));
        base->span = span_merge(prev_span, child(node, i + 2)->tok->span);
    }

    return base;
}

// "[" [ <expr> { "," <expr> } ] "]"
static expr_t *lower_array_lit(pt_node_t const *node)
{
    size_t len = node->children.len;
    expr_t *arr = expr_new_array_lit(tok_of(child(node, 0)));

    // elements sit at 1, 3, 5, ...; commas between them; "]" is last
    for (size_t i = 1; i + 1 < len; i += 2)
        vec_push(expr_ptr_t)(&arr->data.array_lit.elems,
                             lower_expr(child(node, i)));

    arr->span = span_merge(arr->data.array_lit.lbracket.span,
                           child(node, node->children.len - 1)->tok->span);

    return arr;
}

static expr_t *lower_expr(pt_node_t const *node)
{
    size_t len = node->children.len;

    switch (node->sym)
    {
        case NT_BOOL_EXPR:
        case NT_EXPR:
        case NT_OUTPUT_ITEM:
            return lower_expr(child(node, 0));

        // <x> { <op> <x> }, folded to the left
        case NT_OR_EXPR:
        case NT_AND_EXPR:
        case NT_REL_EXPR:
        case NT_ADD_EXPR:
        case NT_MUL_EXPR:
        {
            expr_t *lhs = lower_expr(child(node, 0));
            for (size_t i = 1; i + 1 < len; i += 2)
                lhs = expr_new_binary(leaf_tok(child(node, i)), lhs,
                                      lower_expr(child(node, i + 1)));
            return lhs;
        }

        // [ <op> ] <x>
        case NT_NOT_EXPR:
        case NT_UNARY_EXPR:
            if (len == 1)
                return lower_expr(child(node, 0));
            return expr_new_unary(leaf_tok(child(node, 0)),
                                  lower_expr(child(node, 1)));

        // <postfix_expr> [ "^" <unary_expr> ]
        case NT_POW_EXPR:
            if (len == 1)
                return lower_expr(child(node, 0));
            return expr_new_binary(leaf_tok(child(node, 1)),
                                   lower_expr(child(node, 0)),
                                   lower_expr(child(node, 2)));

        // <primary> { "[" <expr> "]" }
        // <ident> { "[" <expr> "]" }      (lvalue)
        case NT_POSTFIX_EXPR:
        case NT_LVALUE:
            return lower_indexed(node);

        // <ident> | <literal> | <array_lit> | "(" <expr> ")"
        case NT_PRIMARY:
            if (len == 3)
                return lower_expr(child(node, 1));
            return lower_expr(child(node, 0));

        case NT_IDENT:
            return expr_new_ident(leaf_tok(node));

        // <wnum_lit> | <dnum_lit> | <bool_lit> | <char_lit> | <string_lit>
        case NT_LITERAL:
            return expr_new_literal(leaf_tok(child(node, 0)));

        case NT_ARRAY_LIT:
            return lower_array_lit(node);

        default:
            panic("unexpected " slice_fmt " in an expression",
                  use(gsym_name(node->sym)));
    }
}

// <base_type> { "[" [ <expr> ] "]" }
//
// Suffixes are applied right to left, so `wnum[3][4]` is an array of 3
// elements, each an array of 4 wnums (C-style reading).
static n_ty_t lower_ty(pt_node_t const *node)
{
    n_ty_t ty = ty_new_nominal(leaf_tok(child(node, 0)));
    ty.span = ty.data.nominal.span;

    for (size_t i = node->children.len; i-- > 1;)
    {
        pt_node_t const *suffix = child(node, i);
        bool is_static = suffix->children.len == 3;

        // "[" "]" is dynamic, "[" <expr> "]" is static. The size stays an
        // unevaluated expression; sema checks it is a positive constant.
        expr_t *size = is_static ? lower_expr(child(suffix, 1)) : NULL;

        span_t prev_span = ty.span;
        ty = ty_new_array(tok_of(child(suffix, 0)), ty, size);
        ty.span =
            span_merge(prev_span, child(suffix, is_static + 1)->tok->span);
    }

    return ty;
}

static void lower_stmt(pt_node_t const *node, stmt_t *out);

// "{" { <stmt> } "}"
static block_t *lower_blk(pt_node_t const *node)
{
    block_t *block = block_new();
    for (size_t i = 1; i + 1 < node->children.len; ++i)
        lower_stmt(child(node, i), vec_expand(stmt_t)(&block->stmts));

    return block;
}

// "if" "(" <bool_expr> ")" <blk> [ "else" ( <cond_stmt> | <blk> ) ]
static void lower_if(pt_node_t const *node, stmt_t *out)
{
    out->kind = STMT_IF;
    out->data._if.cond = lower_expr(child(node, 2));
    out->data._if.consequent = lower_blk(child(node, 4));
    out->data._if.alternate = NULL;

    if (node->children.len < 7)
        return;

    pt_node_t const *alt = child(node, 6);
    if (alt->sym == NT_BLK)
    {
        out->data._if.alternate = lower_blk(alt);
        return;
    }

    block_t *block = block_new();
    lower_if(alt, vec_expand(stmt_t)(&block->stmts));
    out->data._if.alternate = block;
}

// [ "let" ] <type> <decl_assign> { "," <decl_assign> }
static void lower_decl(pt_node_t const *node, stmt_t *out)
{
    struct decl_stmt_t *decl = &out->data.decl;
    out->kind = STMT_DECL;

    size_t i = child(node, 0)->sym == TOK_NW_LET ? 1 : 0;
    decl->ty = lower_ty(child(node, i));

    vec_new(decl_item_t)(&decl->items, decl_item_free, 4);
    for (size_t j = i + 1; j < node->children.len; j += 2)
    {
        // <ident> [ "=" <expr> ]
        pt_node_t const *assign = child(node, j);
        decl_item_t *item = vec_expand(decl_item_t)(&decl->items);

        item->name = leaf_tok(child(assign, 0));
        item->val =
            assign->children.len == 3 ? lower_expr(child(assign, 2)) : NULL;

        span_t a_span = item->val != NULL
                            ? span_merge(item->name.span, item->val->span)
                            : item->name.span;
        if (i == j - 1)
            out->span = span_merge(out->span, a_span);
    }
}

static void lower_stmt(pt_node_t const *node, stmt_t *out)
{
    pt_node_t const *stmt = child(node, 0);

    switch (stmt->sym)
    {
        // "read" "(" <lvalue> { "," <lvalue> } ")"
        case NT_INPUT_STMT:
        {
            span_t span = child(stmt, 0)->tok->span;
            pt_node_t const *list = child(stmt, 2);
            out->kind = STMT_INPUT;
            vec_new(expr_ptr_t)(&out->data.input.targets, expr_ptr_free, 4);

            for (size_t i = 0; i < list->children.len; i += 2)
                vec_push(expr_ptr_t)(&out->data.input.targets,
                                     lower_expr(child(list, i)));
            out->span = span_merge(
                span, child(stmt, stmt->children.len - 1)->tok->span);
            break;
        }

        // "write" "(" <output_item> { "," <output_item> } ")"
        case NT_OUTPUT_STMT:
        {
            span_t span = child(stmt, 0)->tok->span;
            pt_node_t const *list = child(stmt, 2);
            out->kind = STMT_OUTPUT;
            vec_new(expr_ptr_t)(&out->data.output.vals, expr_ptr_free, 4);

            for (size_t i = 0; i < list->children.len; i += 2)
                vec_push(expr_ptr_t)(&out->data.output.vals,
                                     lower_expr(child(list, i)));
            out->span = span_merge(
                span, child(stmt, stmt->children.len - 1)->tok->span);
            break;
        }

        case NT_COND_STMT:
            lower_if(stmt, out);
            break;

        // "while" "(" <bool_expr> ")" <blk>
        case NT_ITER_STMT:
            out->kind = STMT_WHILE;
            out->data._while.cond = lower_expr(child(stmt, 2));
            out->data._while.body = lower_blk(child(stmt, 4));
            // TODO: out->span
            break;

        case NT_DECL_STMT:
            lower_decl(stmt, out);
            break;

        // <lvalue> <assign_op> <expr>
        case NT_ASSIGN_STMT:
            out->kind = STMT_ASSIGN;
            out->data.assign.target = lower_expr(child(stmt, 0));
            out->data.assign.op = leaf_tok(child(stmt, 1));
            out->data.assign.val = lower_expr(child(stmt, 2));
            out->span = span_merge(out->data.assign.target->span,
                                   out->data.assign.val->span);
            break;

        default:
            panic("unexpected " slice_fmt " in a statement",
                  use(gsym_name(stmt->sym)));
    }
}

void lower_program(pt_node_t const *root, program_node_t *program)
{
    pt_node_t const *list = child(root, 0);
    for (size_t i = 0; i < list->children.len; ++i)
        lower_stmt(child(list, i), vec_expand(stmt_t)(&program->stmts));
}

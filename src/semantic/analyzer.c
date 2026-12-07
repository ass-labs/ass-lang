#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "ast/block.h"
#include "ast/expr.h"
#include "ast/stmt.h"
#include "core/collection/hash_map.h"
#include "core/collection/vec.h"
#include "diag/diag.h"
#include "semantic/analyzer.h"
#include "semantic/scope.h"
#include "semantic/symbol.h"
#include "semantic/ty.h"
#include "span.h"
#include "utils/control.h"
#include "utils/drop.h"
#include "utils/guard.h"

define_vec(symbol_t);

// static bool same_name(string_slice_t a, string_slice_t b)
// {
//     return a.n == b.n && memcmp(a.data, b.data, a.n) == 0;
// }

/// Innermost visible variable named `name`, or `NULL`.
// static symbol_t *lookup(sema_t *sema, string_slice_t name)
// {
//     // for (size_t i = sema->syms.len; i-- > 0;)
//     //     if (same_name(sema->syms.data[i].name.lexeme, name))
//     //         return &sema->syms.data[i];
//     return NULL;
// }

/// Variable named `name` declared in the current scope, or `NULL`.
// static symbol_t *lookup_current_scope(sema_t *sema, string_slice_t name)
// {
//     // for (size_t i = sema->syms.len; i-- > 0;)
//     // {
//     //     symbol_t *sym = &sema->syms.data[i];
//     //     if (sym->depth != sema->depth)
//     //         break;
//     //     if (same_name(sym->name.lexeme, name))
//     //         return sym;
//     // }
//     return NULL;
// }

// static void warn_if_unused(sema_t *sema, symbol_t const *sym)
// {
//     (void)sema;
//     // `_x` marks a variable as intentionally unused.
//     if (sym->read ||
//         (sym->name.lexeme.n > 0 && sym->name.lexeme.data[0] == '_'))
//         return;

//     // TODO
//     // if (sym->assigned)
//     //     report(sema, DIAG_WARNING, &sym->name,
//     //            "variable `" slice_fmt
//     //            "` is assigned but its value is never read",
//     //            use(sym->name.lexeme));
//     // else
//     //     report(sema, DIAG_WARNING, &sym->name,
//     //            "unused variable `" slice_fmt "`", use(sym->name.lexeme));
// }

// static void scope_enter(sema_t *sema)
// {
//     // ++sema->depth ;
// }

/// Drops the variables of the current scope, warning about the unused ones.
// static void scope_exit(sema_t *sema)
// {
//     // while (sema->syms.len > 0 &&
//     //        sema->syms.data[sema->syms.len - 1].depth == sema->depth)
//     // {
//     //     warn_if_unused(sema, &sema->syms.data[sema->syms.len - 1]);
//     //     --sema->syms.len;
//     // }

//     // if (sema->depth > 0)
//     //     --sema->depth;
// }

// ---------------------------------------------------------------------------
// Initialization state, saved and merged around branches and loops
// ---------------------------------------------------------------------------

typedef struct
{
    /// One entry per variable alive when the state was saved.
    bool *def, *maybe;
    size_t len;
} init_state_t;

// static void init_state_save(sema_t const *sema, init_state_t *state)
// {
//     // state->len = sema->syms.len;
//     // state->def = malloc(state->len * sizeof(bool) + 1);
//     // state->maybe = malloc(state->len * sizeof(bool) + 1);
//     // if (state->def == NULL || state->maybe == NULL)
//     //     panic("failed to allocate initialization state");

//     // for (size_t i = 0; i < state->len; ++i)
//     // {
//     //     state->def[i] = sema->syms.data[i].def_init;
//     //     state->maybe[i] = sema->syms.data[i].maybe_init;
//     // }
// }

// static void init_state_restore(sema_t *sema, init_state_t const *state)
// {
//     // for (size_t i = 0; i < state->len; ++i)
//     // {
//     //     sema->syms.data[i].def_init = state->def[i];
//     //     sema->syms.data[i].maybe_init = state->maybe[i];
//     // }
// }

// static void init_state_free(init_state_t *state)
// {
//     free(state->def);
//     free(state->maybe);
// }

/// Checks that `sym` holds a value before it is read at `at`.
// static void check_initialized(sema_t *sema, symbol_t *sym, token_t const *at)
// {
//     (void)sema, (void)at;
//     if (sym->def_init || sym->uninit_reported)
//         return;

//     // TODO
//     // diag_t *diag;
//     // if (sym->maybe_init)
//     //     diag = report(sema, DIAG_WARNING, at,
//     //                   "`" slice_fmt "` may be used before being
//     initialized "
//     //                   "(it is not assigned on every path reaching here)",
//     //                   use(at->lexeme));
//     // else
//     //     diag = report(sema, DIAG_ERROR, at,
//     //                   "`" slice_fmt "` is used before being initialized",
//     //                   use(at->lexeme));

//     // note_decl(diag, sym, "`" slice_fmt "` is declared here without a
//     value");

//     // // Report each variable once, but only once it was actually reported
//     // // (not during the silent pass over a loop body).
//     // if (diag != NULL)
//     //     sym->uninit_reported = true;
// }

// static bool is_arith_op(token_kind_t op)
// {
//     switch (op)
//     {
//         case TOK_PLUS:
//         case TOK_MINUS:
//         case TOK_STAR:
//         case TOK_SLASH:
//         case TOK_SLASH_SLASH:
//         case TOK_PERCENT:
//         case TOK_CARET:
//             return true;
//         default:
//             return false;
//     }
// }

// /// Type of `lhs <op> rhs` for an arithmetic operator on numeric operands.
// /// `/` is true division, so it always gives a `dnum`; `//` is floor
// division.
// // static ty_t arith_result(token_kind_t op, ty_t lhs, ty_t rhs)
// // {
// //     if (op == TOK_SLASH)
// //         return TY_DNUM;
// //     return lhs == TY_DNUM || rhs == TY_DNUM ? TY_DNUM : TY_WNUM;
// // }

typedef struct
{
    ty_id_t ty_id; // Type of the provided expression
    diag_t *diag;  // Diagnostic generated by the expression analysis, `NULL` if
                   // it did not provide any error
} expr_analysis_res_t;

static expr_analysis_res_t check_expr(sema_t *sema, expr_t const *expr,
                                      ty_inst_t const *expected);

static ty_id_t check_unary(sema_t *sema, expr_t const *expr)
{
    assert(expr->kind == EXPR_UNARY, "expr must be unary");
    struct unary_expr_t const *unary = &expr->data.unary;

    ty_id_t *req_op_ty = NULL;
    switch (unary->op.kind)
    {
        case TOK_KW_NOT:
            req_op_ty = &sema->tctx.builtin_tys._bool;
            break;

        default:
            break;
    }

    expr_analysis_res_t res = check_expr(
        sema, unary->operand,
        req_op_ty != NULL ? &(ty_inst_t){.id = *req_op_ty, .span = span_invalid}
                          : NULL);

    if (res.diag != NULL)
    {
        drop(string_free) string_t req_ty;
        ty_ctx_ty_fmt(&sema->tctx, &req_ty, *req_op_ty);

        diag_note(res.diag, DIAG_DET_HELP, unary->operand->span,
                  "`" slice_fmt "` expects [article] `%s` operand.",
                  use(unary->op.lexeme), req_ty.data);

        return *req_op_ty;
    }

    return res.ty_id;
}

static ty_id_t check_binary(sema_t *sema, expr_t const *expr)
{
    assert(expr->kind == EXPR_BINARY, "expr must be binary");
    struct binary_expr_t const *binary = &expr->data.binary;

    ty_id_t l_ty = check_expr(sema, binary->lhs, NULL).ty_id,
            r_ty = check_expr(sema, binary->rhs, NULL).ty_id;

    bool errored = ty_ctx_is_error(&sema->tctx, l_ty) ||
                   ty_ctx_is_error(&sema->tctx, r_ty);

    if (errored)
        return sema->tctx.builtin_tys._error;

    bin_op_t candidate;
    if (!ty_ctx_find_candidate_bin_op(&sema->tctx, &candidate, binary->op.kind,
                                      l_ty, r_ty))
    {
        drop(string_free) string_t left_ty, right_ty;
        ty_ctx_ty_fmt(&sema->tctx, &left_ty, l_ty);
        ty_ctx_ty_fmt(&sema->tctx, &right_ty, r_ty);

        diag_ctx_add(sema->dctx, DIAG_ERROR, expr->span,
                     "unrecognized operation `" slice_fmt
                     "` between `%s` and `%s`.",
                     use(binary->op.lexeme), left_ty.data, right_ty.data);

        return sema->tctx.builtin_tys._error;
    }

    // TODO: provide additional note
    // switch (op->kind)
    // {
    //     case TOK_KW_AND:
    //     case TOK_KW_OR:
    //         // TODO
    //         // if (lhs != TY_BOOL || rhs != TY_BOOL)
    //         //     report(sema, DIAG_ERROR, op,
    //         //            "`" slice_fmt "` expects `bool` operands, found
    //         `%s` "
    //         //            "and `%s`",
    //         //            use(op->lexeme), sem_ty_name(lhs),
    //         sem_ty_name(rhs)); todo(); break;

    //     case TOK_EQ_EQ:
    //     case TOK_BANG_EQ:
    //         // TODO
    //         // if (lhs == TY_STR || rhs == TY_STR)
    //         //     report(sema, DIAG_ERROR, op,
    //         //            "string literals cannot be compared, they can only
    //         be
    //         //            " "written");
    //         // else if (lhs != rhs &&
    //         //          !(sem_ty_is_numeric(lhs) && sem_ty_is_numeric(rhs)))
    //         //     report(sema, DIAG_ERROR, op,
    //         //            "cannot compare a `%s` with a `%s` using `"
    //         slice_fmt
    //         //            "`",
    //         //            sem_ty_name(lhs), sem_ty_name(rhs),
    //         use(op->lexeme)); todo(); break;

    //     case TOK_LT:
    //     case TOK_GT:
    //     case TOK_LT_EQ:
    //     case TOK_GT_EQ:
    //         // TODO
    //         // if (!(sem_ty_is_numeric(lhs) && sem_ty_is_numeric(rhs)) &&
    //         //     !(lhs == TY_CHAR && rhs == TY_CHAR))
    //         //     report(sema, DIAG_ERROR, op,
    //         //            "cannot compare a `%s` with a `%s` using `"
    //         slice_fmt
    //         //            "` (it needs two numbers or two `char`s)",
    //         //            sem_ty_name(lhs), sem_ty_name(rhs),
    //         use(op->lexeme)); todo(); break;

    //     default:
    //         panic("unexpected binary operator %s",
    //         token_kind_name(op->kind));
    // }

    return candidate.result;
}

/// Type of `base[index]`, given the already-computed type of `base`. Shared by
/// reading (`check_expr`) and writing (`resolve_place`) so the rules agree.
static ty_id_t check_index(sema_t *sema, ty_id_t base_ty_id, expr_t const *expr)
{
    assert(expr->kind == EXPR_INDEX, "expr must be an index expression");
    struct index_expr_t const *ix = &expr->data.index;

    check_expr(
        sema, ix->index,
        &(ty_inst_t){.id = sema->tctx.builtin_tys._wnum, .span = span_invalid});

    if (ty_ctx_is_error(&sema->tctx, base_ty_id))
        return sema->tctx.builtin_tys._error;

    struct ty_array_t data;
    if (!ty_ctx_as_array_ty(&sema->tctx, base_ty_id, &data))
    {
        drop(string_free) string_t base_str;
        ty_ctx_ty_fmt(&sema->tctx, &base_str, base_ty_id);

        diag_t *diag =
            diag_ctx_add(sema->dctx, DIAG_ERROR, ix->base->span,
                         "cannot index a value of type `%s`.", base_str.data);
        diag_note(diag, DIAG_DET_HELP, ix->base->span,
                  "only arrays can be indexed.");

        return sema->tctx.builtin_tys._error;
    }

    // TODO (optional): when `ix->index` is a constant and `len >= 0`, report
    // an out-of-bounds index here. It needs a small constant evaluator.
    // (void)len;

    return data.ty;
}

static void check_initialized(sema_t *sema, sym_t const *sym,
                              sym_state_t const *state, span_t usage_span)
{
    switch (state->init)
    {
        case INIT_NONE:
        {
            diag_t *diag =
                diag_ctx_add(sema->dctx, DIAG_ERROR, usage_span,
                             "variable `" slice_fmt "` is uninitialized.",
                             use(sym->name.lexeme));
            diag_note(diag, DIAG_DET_HELP, sym->name.span,
                      "no control path in the scope initializes `" slice_fmt
                      "`.",
                      use(sym->name.lexeme));
            break;
        }

        case INIT_PARTIAL:
        {
            diag_t *diag =
                diag_ctx_add(sema->dctx, DIAG_WARNING, usage_span,
                             "variable `" slice_fmt "` may not be initialized.",
                             use(sym->name.lexeme));
            diag_note(diag, DIAG_DET_HELP, sym->name.span,
                      "some control path in the scope may not fully "
                      "initialize `" slice_fmt "`.",
                      use(sym->name.lexeme));
            break;
        }

        default:
            break;
    }
}

static expr_analysis_res_t check_expr(sema_t *sema, expr_t const *expr,
                                      ty_inst_t const *expected)
{
    ty_id_t ty_id;
    switch (expr->kind)
    {
        case EXPR_LITERAL:
        {
            switch (expr->data.literal.kind)
            {
                case TOK_INT:
                    ty_id = sema->tctx.builtin_tys._wnum;
                    break;
                case TOK_FLOAT:
                    ty_id = sema->tctx.builtin_tys._dnum;
                    break;
                case TOK_KW_TRUE:
                case TOK_KW_FALSE:
                    ty_id = sema->tctx.builtin_tys._bool;
                    break;
                case TOK_CHAR:
                    ty_id = sema->tctx.builtin_tys._char;
                    break;
                case TOK_STR:
                    ty_id = sema->tctx.builtin_tys._str;
                    break;

                default:
                    panic("invalid literal expressions");
            }

            break;
        }

        case EXPR_IDENT:
        {
            place_res_t res = sema_resolve_place(sema, expr);
            if (res.root == NULL)
            {
                ty_id = sema->tctx.builtin_tys._error;
                break;
            }

            sym_t const *sym = sym_table_get(&sema->sym_table, *res.root);
            sym_state_t *state =
                sym_table_get_mut_state(&sema->sym_table, *res.root);

            state->used = true;
            check_initialized(sema, sym, state, expr->span);

            ty_id = sym->ty;
            break;
        }

        case EXPR_UNARY:
            ty_id = check_unary(sema, expr);
            break;

        case EXPR_BINARY:
            ty_id = check_binary(sema, expr);
            break;

        case EXPR_INDEX:
        {
            place_res_t res = sema_resolve_place(sema, expr);
            if (res.root == NULL)
            {
                ty_id = sema->tctx.builtin_tys._error;
                break;
            }

            sym_t const *sym = sym_table_get(&sema->sym_table, *res.root);
            sym_state_t *state =
                sym_table_get_mut_state(&sema->sym_table, *res.root);

            state->used = true;
            check_initialized(sema, sym, state, expr->span);

            ty_id = res.ty_id;
            break;
        }

        case EXPR_ARRAY_LIT:
        {
            todo();
            // TODO
            // ty_id_t el_ty_id;
            // vec_for_each(expr_ptr_t, el, expr->data.array_lit.elems, {
            //     if (ty_ctx_is_error(&sema->tctx,
            //                         check_expr(sema, (*el),
            //                         expected).ty_id))
            //         continue;
            // });

            // ty_id = expr->data.array_lit.elems.len == 0
            //             ? expected->id
            //             : ty_ctx_make_array_ty(&sema->tctx, el_ty_id,
            //                                    expr->data.array_lit.elems.len);
            break;
        }

        default:
            ty_id = sema->tctx.builtin_tys._error;
            break;
    }

    diag_t *diag =
        expected != NULL
            ? sema_ty_check(sema, *expected,
                            (ty_inst_t){.id = ty_id, .span = expr->span})
            : NULL;

    return (expr_analysis_res_t){
        .ty_id = diag == NULL ? expected != NULL ? expected->id : ty_id
                              : sema->tctx.builtin_tys._error,
        .diag = diag};
}

typedef enum : uint8_t
{
    COND_IF,
    COND_WHILE,
} cond_kind_t;

static char const *cond_str(cond_kind_t kind)
{
    switch (kind)
    {
        case COND_IF:
            return "if";
        case COND_WHILE:
            return "while";
    }

    return "UNKNOWN";
}

/// Checks the condition of an `if` or `while`, which must be a `bool`.
static void check_cond(sema_t *sema, expr_t const *cond, cond_kind_t kind)
{
    expr_analysis_res_t res = check_expr(
        sema, cond,
        &(ty_inst_t){.id = sema->tctx.builtin_tys._bool, .span = span_invalid});

    if (res.diag != NULL)
    {
        drop(string_free) string_t req_ty;
        ty_ctx_ty_fmt(&sema->tctx, &req_ty, sema->tctx.builtin_tys._bool);

        diag_note(res.diag, DIAG_DET_HELP, res.diag->span,
                  "condition of `%s` statements must be of type `%s`.",
                  cond_str(kind), req_ty.data);
    }
}

// // /// Whether `expr` divides with `/` anywhere, which makes it a `dnum`.
// // static bool has_true_division(expr_t const *expr)
// // {
// //     switch (expr->kind)
// //     {
// //         case EXPR_UNARY:
// //             return has_true_division(expr->data.unary.operand);
// //         case EXPR_BINARY:
// //             return expr->data.binary.op.kind == TOK_SLASH ||
// //                    has_true_division(expr->data.binary.lhs) ||
// //                    has_true_division(expr->data.binary.rhs);
// //         default:
// //             return false;
// //     }
// // }

// // /// Reports storing a `src` value in `name`, a variable of type `dst`,
// if the
// // /// types don't match. `at` is where the error is reported, and `hint`
// (or
// // /// `NULL`) is appended to a `dnum` to `wnum` error.
// // static void check_store(sema_t *sema, token_t const *at,
// string_slice_t name,
// //                         ty_t dst, ty_t src, char const *hint)
// // {
// //     (void)sema, (void)at, (void)name, (void)hint;
// //     if (src == TY_ERROR || sem_ty_assignable(dst, src))
// //         return;

// //     // TODO
// //     // if (src == TY_STR)
// //     //     report(sema, DIAG_ERROR, at,
// //     //            "a string literal cannot be stored in `" slice_fmt
// //     //            "`, strings can only be written",
// //     //            use(name));
// //     // else if (dst == TY_WNUM && src == TY_DNUM)
// //     //     report(sema, DIAG_ERROR, at,
// //     //            "a `dnum` value cannot be stored in `" slice_fmt
// //     //            "` of type `wnum`, its fractional part would be
// lost%s",
// //     //            use(name), hint != NULL ? hint : "");
// //     // else
// //     //     report(sema, DIAG_ERROR, at,
// //     //            "mismatched types: `" slice_fmt "` is a `%s`, but
// the value
// //     "
// //     //            "is a `%s`",
// //     //            use(name), sem_ty_name(dst), sem_ty_name(src));
// // }

// // static char const *division_hint(expr_t const *val)
// // {
// //     return has_true_division(val) ? " (`/` always gives a `dnum`, use
// `//`
// "
// //                                     "for whole-number division)"
// //                                   : NULL;
// // }

// // //
// //
// ---------------------------------------------------------------------------
// // // Statements
// // //
// //
// ---------------------------------------------------------------------------

static void check_stmt(sema_t *sema, stmt_t const *stmt);

static void check_block(sema_t *sema, block_t const *block)
{
    // scope_enter(sema->sctx, {
    //     for (size_t i = 0; i < block->stmts.len; ++i)
    //         check_stmt(sema, &block->stmts.data[i]);

    //     scope_t const *scope = scope_ctx_top(&sema->sctx);
    //     hm_iter(string_slice_t, sym_id_t, entry, scope->syms, {
    //         sym_state_t const *state =
    //             vec_get(sym_state_t)(&sema->sym_table.states, entry->val);
    //         if (state == NULL)
    //             continue;

    //         sym_t const *sym =
    //             vec_get(sym_t)(&sema->sym_table.symbols, entry->val);
    //         if (sym == NULL)
    //             continue;

    //         diag_ctx_add(sema->dctx, DIAG_WARNING, sym->name.span,
    //                      "unused variable `" slice_fmt "`",
    //                      use(sym->name.lexeme));
    //     })
    // });
    sema_scope_enter(block->stmts);
}

static ty_id_t resolve_ty(sema_t *sema, n_ty_t const *ty)
{
    switch (ty->kind)
    {
        case N_TY_NOMINAL:
        {
            switch (ty->data.nominal.kind)
            {
                case TOK_RW_WNUM:
                    return sema->tctx.builtin_tys._wnum;
                case TOK_RW_DNUM:
                    return sema->tctx.builtin_tys._dnum;
                case TOK_RW_BOOL:
                    return sema->tctx.builtin_tys._bool;
                case TOK_RW_CHAR:
                    return sema->tctx.builtin_tys._char;
                case TOK_RW_STR:
                    todo();
                    break;
                case TOK_IDENT:
                    todo();
                    break;

                default:
                    panic("invalid token kind for type");
            }

            break;
        }

        case N_TY_ARRAY:
        {
            ty_id_t inner_ty_id = resolve_ty(sema, ty->data.array.elem);
            return ty_ctx_make_array_ty(&sema->tctx, inner_ty_id, 0 /* TODO */);
        }
    }

    return ty_ctx_make_error_ty(&sema->tctx);
}

static void check_decl(sema_t *sema, struct decl_stmt_t const *decl)
{
    ty_id_t ty_id = resolve_ty(sema, &decl->ty);

    for (size_t i = 0; i < decl->items.len; ++i)
    {
        decl_item_t const *item = &decl->items.data[i];
        span_t item_span = decl_item_span(item);

        scope_t *scope = scope_ctx_top_mut(&sema->sctx);
        sym_id_t const *edecl = scope_get(scope, item->name.lexeme);

        if (edecl != NULL)
        {
            diag_t *diag = diag_ctx_add(sema->dctx, DIAG_ERROR, item_span,
                                        "variable `" slice_fmt
                                        "` has already been used in an earlier"
                                        " declaration in this scope.",
                                        use(item->name.lexeme));

            sym_t const *edecl_sym = sym_table_get(&sema->sym_table, *edecl);
            diag_note(diag, DIAG_DET_NOTE, edecl_sym->name.span,
                      "earlier declaration of `" slice_fmt "` here.",
                      use(item->name.lexeme));

            continue;
        }

        // TODO: perform outer look-up to identify potential shadowing
        // symbol_t *outer = lookup(sema, item->name.lexeme);
        symbol_t *outer = NULL;
        if (outer != NULL)
        {
            // TODO
            // diag_t *diag =
            //     report(sema, DIAG_WARNING, &item->name,
            //            "`" slice_fmt "` shadows a variable of an
            //            enclosing " "scope",
            //            use(item->name.lexeme));
            // note_decl(diag, outer,
            //           "shadowed declaration of `" slice_fmt "`
            //           here");
        }

        // The initializer is checked first: in `wnum x = x + 1` the
        // `x` on the right is not the one being declared.
        if (item->val != NULL)
        {
            [[maybe_unused]]
            expr_analysis_res_t val_res =
                check_expr(sema, item->val,
                           &(ty_inst_t){.id = ty_id, .span = decl->ty.span});

            // sema_ty_check(sema, (ty_inst_t){.id = ty_id, .span =
            // decl->ty.span},
            //               (ty_inst_t){val_ty_id, .span = item->val->span});

            // check_store(sema, &item->name, item->name.lexeme, ty,
            //             check_expr(sema, item->val),
            //             division_hint(item->val));
        }

        sym_cr_t res = sym_table_create(&sema->sym_table);

        res.sym->name = item->name;
        res.sym->ty = ty_id;
        res.state->init = item->val != NULL ? INIT_FULL : INIT_NONE;

        scope_store(scope, item->name.lexeme, res.id);

        // TODO: create state entry for the symbol for later analyses
        // bool init = item->val != NULL;
        // *vec_expand(symbol_t)(&sema->syms) = (symbol_t){
        //     .name = item->name,
        //     .ty = ty,
        //     .depth = sema->depth,
        //     .def_init = init,
        //     .maybe_init = init,
        // };
    }
}

/// Arithmetic operator a compound assignment applies, e.g. `+` for `+=`.
static token_kind_t compound_op(token_kind_t op)
{
    switch (op)
    {
        case TOK_PLUS_EQ:
            return TOK_PLUS;
        case TOK_MINUS_EQ:
            return TOK_MINUS;
        case TOK_STAR_EQ:
            return TOK_STAR;
        case TOK_SLASH_EQ:
            return TOK_SLASH;
        case TOK_SLASH_SLASH_EQ:
            return TOK_SLASH_SLASH;
        default:
            panic("unexpected assignment operator %s", token_kind_name(op));
    }
}

static void check_assign(sema_t *sema, stmt_t const *stmt)
{
    assert(stmt->kind == STMT_ASSIGN, "stmt must be an assignment");
    struct assign_stmt_t const *assign = &stmt->data.assign;

    // token_t const *op = &assign->op;
    // expr_t *target = &assign->target;
    // symbol_t *sym = resolve(sema, target);

    place_res_t t_res = sema_resolve_place(sema, assign->target);
    if (t_res.root == NULL)
    {
        diag_ctx_add(sema->dctx, DIAG_ERROR, assign->target->span,
                     "assignment target must yield an `lvalue`.");

        return;
    }

    // TODO: check whether the left/target is an lvalue
    // and retrieve the necessary information
    // sema_resolve_ident(sema, assign->target);

    // The value is evaluated before it is stored.
    if (assign->op.kind == TOK_EQ)
    {
        expr_analysis_res_t v_res =
            check_expr(sema, assign->val,
                       &(ty_inst_t){.id = t_res.ty_id, .span = span_invalid});

        if (v_res.diag != NULL)
        {
            drop(string_free) string_t target_ty;
            ty_ctx_ty_fmt(&sema->tctx, &target_ty, t_res.ty_id);

            diag_note(v_res.diag, DIAG_DET_HELP, v_res.diag->span,
                      "value being assigned must be of type `%s`.",
                      target_ty.data);
            return;
        }
    }
    else
    {
        ty_id_t val_ty_id = check_expr(sema, assign->val, NULL).ty_id;

        token_kind_t op = compound_op(assign->op.kind);
        bin_op_t candidate;

        if (!ty_ctx_find_candidate_bin_op(&sema->tctx, &candidate, op,
                                          t_res.ty_id, val_ty_id))
        {
            drop(string_free) string_t target_ty, val_ty;
            ty_ctx_ty_fmt(&sema->tctx, &target_ty, t_res.ty_id);
            ty_ctx_ty_fmt(&sema->tctx, &val_ty, val_ty_id);

            diag_ctx_add(sema->dctx, DIAG_ERROR, stmt->span,
                         "cannot operate on and assign value of type `%s` to "
                         "an lvalue of type `%s`.",
                         val_ty.data, target_ty.data);
            return;
        }
    }

    // TODO: set state and potentially add notes on specific compound assignment
    // operators
    //     if (val != TY_ERROR)
    //     {
    //         // if (!sem_ty_is_numeric(sym->ty) || !sem_ty_is_numeric(val))
    //         //     report(sema, DIAG_ERROR, op,
    //         //            "`" slice_fmt "` cannot be applied to `%s` and `%s`
    //         //            (it " "needs `wnum` or `dnum` operands)",
    //         //            use(op->lexeme), sem_ty_name(sym->ty),
    //         //            sem_ty_name(val));
    //         // else
    //         //     check_store(sema, op, target->lexeme, sym->ty,
    //         // arith_result(compound_op(op->kind), sym->ty,
    //         //                 val), op->kind == TOK_SLASH_EQ
    //         //                     ? " (`/=` always gives a `dnum`, use `
    //         //=`
    //         //                     for "
    //         //                       "whole-number division)"
    //         //                     : division_hint(assign->val));
    //     }
    // }

    // sym->def_init = sym->maybe_init = sym->assigned = true;
}

static void check_if(sema_t *sema, stmt_t const *stmt)
{
    assert(stmt->kind == STMT_IF, "stmt must be an if statement");
    struct if_stmt_t const *_if = &stmt->data._if;

    check_cond(sema, _if->cond, COND_IF);

    // // init_state_t before, after_then;
    // // init_state_save(sema, &before);

    check_block(sema, _if->consequent);
    // init_state_save(sema, &after_then);

    // init_state_restore(sema, &before);
    if (_if->alternate != NULL)
        check_block(sema, _if->alternate);

    // A variable is definitely initialized after the `if` when both branches
    // initialize it (a missing `else` initializes nothing).
    // for (size_t i = 0; i < before.len; ++i)
    // {
    //     // symbol_t *sym = &sema->syms.data[i];
    //     // sym->def_init = sym->def_init && after_then.def[i];
    //     // sym->maybe_init = sym->maybe_init || after_then.maybe[i];
    // }

    // init_state_free(&before);
    // init_state_free(&after_then);
}

static void check_while(sema_t *sema, struct while_stmt_t const *_while)
{
    // init_state_t before;
    // init_state_save(sema, &before);

    // The body may run after itself, so what it assigns may already hold a
    // value at the start of the next iteration. A silent first pass finds
    // those variables.
    // ++sema->silent;
    // check_expr(sema, _while->cond);
    // check_block(sema, _while->body);
    // --sema->silent;

    // State at the head of the loop: only what was initialized before it is
    // definite, anything the body assigns is possible.
    // for (size_t i = 0; i < before.len; ++i)
    //     sema->syms.data[i].def_init = before.def[i];

    check_cond(sema, _while->cond, COND_WHILE);
    check_block(sema, _while->body);

    // The body may not run at all.
    // for (size_t i = 0; i < before.len; ++i)
    // {
    //     // symbol_t *sym = &sema->syms.data[i];
    //     // sym->def_init = before.def[i];
    //     // sym->maybe_init = sym->maybe_init || before.maybe[i];
    // }

    // init_state_free(&before);
}

static void check_input(sema_t *sema, struct input_stmt_t const *input)
{
    for (size_t i = 0; i < input->targets.len; ++i)
    {
        expr_ptr_t const target = *vec_get(expr_ptr_t)(&input->targets, i);
        place_res_t p_res = sema_resolve_place(sema, target);

        if (p_res.root == NULL)
        {
            diag_ctx_add(
                sema->dctx, DIAG_ERROR, target->span,
                "cannot store read value to non-`lvalue` expressions.");
            continue;
        }

        sym_state_t *state =
            sym_table_get_mut_state(&sema->sym_table, *p_res.root);
        state->init = p_res.whole ? INIT_FULL : INIT_PARTIAL;
    }
}

static void check_stmt(sema_t *sema, stmt_t const *stmt)
{
    switch (stmt->kind)
    {
        case STMT_DECL:
            check_decl(sema, &stmt->data.decl);
            break;
        case STMT_ASSIGN:
            check_assign(sema, stmt);
            break;
        case STMT_IF:
            check_if(sema, stmt);
            break;
        case STMT_WHILE:
            check_while(sema, &stmt->data._while);
            break;
        case STMT_INPUT:
            check_input(sema, &stmt->data.input);
            break;
        case STMT_OUTPUT:
            // Any value can be written, string literals included.
            for (size_t i = 0; i < stmt->data.output.vals.len; ++i)
                check_expr(sema, stmt->data.output.vals.data[i], NULL);

            break;
    }
}

void sema_new(sema_t *sema, diag_ctx_t *dctx)
{
    sym_table_new(&sema->sym_table);
    scope_ctx_new(&sema->sctx);
    ty_ctx_new(&sema->tctx);

    sema->dctx = dctx;

    sema->silent = 0;
}

void sema_free(sema_t *sema)
{
    sym_table_free(&sema->sym_table);
    scope_ctx_free(&sema->sctx);
    ty_ctx_free(&sema->tctx);
}

bool sema_is_compatible(sema_t *sema, ty_id_t expected, ty_id_t received)
{
    return ty_ctx_match_ty(&sema->tctx, expected, received);
}

diag_t *sema_ty_check(sema_t *sema, ty_inst_t expected, ty_inst_t received)
{
    if (sema_is_compatible(sema, expected.id, received.id))
        return NULL;

    drop(string_free) string_t expected_ty, received_ty;
    ty_ctx_ty_fmt(&sema->tctx, &expected_ty, expected.id);
    ty_ctx_ty_fmt(&sema->tctx, &received_ty, received.id);

    diag_t *diag = diag_ctx_add(sema->dctx, DIAG_ERROR, received.span,
                                "expected `%s`, received `%s`.",
                                expected_ty.data, received_ty.data);

    if (!span_is_invalid(expected.span))
        diag_note(diag, DIAG_DET_NOTE, expected.span, "expected due to this");

    return diag;
}

place_res_t sema_resolve_place(sema_t *sema, expr_t const *expr)
{
    place_res_t invalid = {
        .ty_id = sema->tctx.builtin_tys._error, .root = NULL, .whole = false};

    switch (expr->kind)
    {
        // `x`
        case EXPR_IDENT:
        {
            // reports "unrecognized symbol" itself
            sym_id_t const *sym_id =
                sema_resolve_ident(sema, &expr->data.ident);
            if (sym_id == NULL)
                return invalid;

            return (place_res_t){
                .ty_id = sym_table_get(&sema->sym_table, *sym_id)->ty,
                .root = sym_id,
                .whole = true,
            };
        }

        // `xs[i]`, `grid[i][j]`: resolve the base as a place, then index it
        case EXPR_INDEX:
        {
            place_res_t base = sema_resolve_place(sema, expr->data.index.base);
            return (place_res_t){
                .ty_id = check_index(sema, base.ty_id, expr),
                .root = base.root,
                .whole = false,
            };
        }

        // The grammar only produces the two cases above for targets, but
        // keep this so a future expression form can't slip through.
        default:
            diag_ctx_add(sema->dctx, DIAG_ERROR, expr->span,
                         "this expression cannot be assigned to.");
            return invalid;
    }
}

sym_id_t const *sema_resolve_ident(sema_t *sema, token_t const *ident)
{
    sym_id_t const *sym_id = scope_ctx_lookup(&sema->sctx, ident->lexeme);
    if (sym_id == NULL)
        diag_ctx_add(sema->dctx, DIAG_ERROR, ident->span,
                     "unrecognized symbol `" slice_fmt "`", use(ident->lexeme));

    return sym_id;
}

sym_id_t const *sema_resolve_lvalue_expr(sema_t *sema, expr_t const *expr);

bool sema_analyze(sema_t *sema, program_node_t const *program)
{
    sema_scope_enter(program->stmts);
    // for (size_t i = 0; i < program->stmts.len; ++i)
    //     check_stmt(sema, &program->stmts.data[i]);

    return sema->dctx->count[1] == 0;
}

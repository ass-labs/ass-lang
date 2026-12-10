#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "collection/hash_map.h"
#include "collection/vec.h"
#include "semantic/ty.h"
#include "string/string.h"
#include "utils/drop.h"
#include "utils/guard.h"

define_vec(ty_id_t);
define_vec(ty_t);
define_vec(ty_inst_t);
define_hm(ty_t, ty_id_t);

define_vec(bin_op_tys_t);
define_hm(token_kind_t, vec(bin_op_tys_t));

define_vec(un_op_tys_t);
define_hm(token_kind_t, vec(un_op_tys_t));

hasher_decl(ty_kind_t)
{
    uint8_t x = (uint8_t)(*val);

    x ^= x >> 16;
    x *= 0x85ebca6bU;
    x ^= x >> 13;
    x *= 0xc2b2ae35U;
    x ^= x >> 16;

    return (size_t)x;
}

hasher_decl(ty_data_t)
{
    const unsigned char *bytes = (const unsigned char *)val;

    uint32_t hash = 2166136261u;

    for (size_t i = 0; i < sizeof(*val); ++i)
    {
        hash ^= bytes[i];
        hash *= 16777619u;
    }

    return (size_t)hash;
}

hasher_decl(ty_t)
{
    size_t k_hash = hasher(ty_kind_t)(&val->kind);
    size_t d_hash = 0;

    switch (val->kind)
    {
        case TY_ARRAY:
            d_hash = hasher(ty_data_t)(&val->data);
            break;

        default:
            break;
    }

    return k_hash ^
           (d_hash + (size_t)0x9e3779b9 + (k_hash << 6) + (k_hash >> 2));
}

eq_decl(ty_t)
{
    if (a->kind != b->kind)
        return false;

    switch (a->kind)
    {
        case TY_ERROR:
        case TY_WNUM:
        case TY_DNUM:
        case TY_BOOL:
        case TY_CHAR:
        case TY_STR:
            return true;

        case TY_ARRAY:
            return a->data.array.ty == b->data.array.ty &&
                   a->data.array.n == b->data.array.n;
    }

    return false;
}

void un_op_tys_new(un_op_tys_t *op, ty_id_t result)
{
    op->result = result;
    vec_new(ty_id_t)(&op->tys, NULL, 4);
}

void un_op_tys_free(un_op_tys_t *op) { vec_free(ty_id_t)(&op->tys); }

void ty_ctx_new(ty_ctx_t *tctx)
{
    hm_new(token_kind_t,
           vec(bin_op_tys_t))(&tctx->bin_ops, hasher(token_kind_t),
                              eq(token_kind_t), NULL, vec_free(bin_op_tys_t));
    hm_new(token_kind_t, vec(un_op_tys_t))(&tctx->un_ops, hasher(token_kind_t),
                                           eq(token_kind_t), NULL,
                                           vec_free(un_op_tys_t));
    hm_new(ty_t, ty_id_t)(&tctx->l_tbl, hasher(ty_t), eq(ty_t), NULL, NULL);
    vec_new(ty_t)(&tctx->tys, NULL, 8);

    ty_ctx_init_builtin(tctx);
    ty_ctx_init_bin_ops(tctx);
    ty_ctx_init_un_ops(tctx);
}

void ty_ctx_free(ty_ctx_t *tctx)
{
    hm_free(token_kind_t, vec(bin_op_tys_t))(&tctx->bin_ops);
    hm_free(token_kind_t, vec(un_op_tys_t))(&tctx->un_ops);
    hm_free(ty_t, ty_id_t)(&tctx->l_tbl);
    vec_free(ty_t)(&tctx->tys);
}

void ty_ctx_init_builtin(ty_ctx_t *tctx)
{
    tctx->builtin_tys._error = ty_ctx_make_error_ty(tctx);
    tctx->builtin_tys._wnum = ty_ctx_make_wnum_ty(tctx);
    tctx->builtin_tys._dnum = ty_ctx_make_dnum_ty(tctx);
    tctx->builtin_tys._bool = ty_ctx_make_bool_ty(tctx);
    tctx->builtin_tys._char = ty_ctx_make_char_ty(tctx);
    tctx->builtin_tys._str = ty_ctx_make_str_ty(tctx);
}

static bool bool_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    return ty != NULL && ty->kind == TY_BOOL;
}

static bool char_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    return ty != NULL && ty->kind == TY_CHAR;
}

static bool str_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    return ty != NULL && ty->kind == TY_STR;
}

static bool wnum_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    return ty != NULL && ty->kind == TY_WNUM;
}

static bool wnum_dnum_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    if (ty == NULL)
        return false;

    switch (ty->kind)
    {
        case TY_WNUM:
        case TY_DNUM:
            return true;

        default:
            return false;
    }
}

static bool wnum_dnum_char_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    return wnum_dnum_ty_checker(tctx, ty_id) || char_ty_checker(tctx, ty_id);
}

static bool wnum_dnum_bool_char_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    return wnum_dnum_char_ty_checker(tctx, ty_id) ||
           bool_ty_checker(tctx, ty_id);
}

[[maybe_unused]]
static bool wnum_dnum_bool_char_str_ty_checker(ty_ctx_t *tctx, ty_id_t ty_id)
{
    return wnum_dnum_bool_char_ty_checker(tctx, ty_id) ||
           str_ty_checker(tctx, ty_id);
}

void ty_ctx_init_bin_ops(ty_ctx_t *tctx)
{
#define bin_op_def(left_tys, result_var, checker)                              \
    for (size_t i = 0; i < (sizeof(left_tys) / sizeof(left_tys[0])); ++i)      \
    {                                                                          \
        ty_id_t result_ty = result_var[i], left_ty = left_tys[i];              \
        *vec_expand(bin_op_tys_t)(bin_ops) = (bin_op_tys_t){                   \
            .result = result_ty, .left = left_ty, .right = checker};           \
    }

    [[maybe_unused]]
    ty_id_t wnum_dnum_char_left_tys[] = {tctx->builtin_tys._wnum,
                                         tctx->builtin_tys._dnum,
                                         tctx->builtin_tys._char},
            wnum_dnum_bool_char_left_tys[] = {tctx->builtin_tys._wnum,
                                              tctx->builtin_tys._dnum,
                                              tctx->builtin_tys._bool,
                                              tctx->builtin_tys._char},
            wnum_dnum_bool_char_str_left_tys[] = {
                tctx->builtin_tys._wnum, tctx->builtin_tys._dnum,
                tctx->builtin_tys._bool, tctx->builtin_tys._char,
                tctx->builtin_tys._str};

    // Arithmetic
    { // +
        vec(bin_op_tys_t) *bin_ops = hm_insert(token_kind_t, vec(bin_op_tys_t))(
            &tctx->bin_ops, TOK_PLUS, (vec(bin_op_tys_t)){0});
        vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

        bin_op_def(wnum_dnum_char_left_tys, wnum_dnum_char_left_tys,
                   wnum_dnum_char_ty_checker)
    }

    { // -
        vec(bin_op_tys_t) *bin_ops = hm_insert(token_kind_t, vec(bin_op_tys_t))(
            &tctx->bin_ops, TOK_MINUS, (vec(bin_op_tys_t)){0});
        vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

        bin_op_def(wnum_dnum_char_left_tys, wnum_dnum_char_left_tys,
                   wnum_dnum_char_ty_checker)
    }

    { // *
        vec(bin_op_tys_t) *bin_ops = hm_insert(token_kind_t, vec(bin_op_tys_t))(
            &tctx->bin_ops, TOK_STAR, (vec(bin_op_tys_t)){0});
        vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

        bin_op_def(wnum_dnum_char_left_tys, wnum_dnum_char_left_tys,
                   wnum_dnum_char_ty_checker)
    }

    { // / - always results in a `dnum`
        vec(bin_op_tys_t) *bin_ops = hm_insert(token_kind_t, vec(bin_op_tys_t))(
            &tctx->bin_ops, TOK_SLASH, (vec(bin_op_tys_t)){0});
        vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

        ty_id_t result_tys[] = {tctx->builtin_tys._dnum,
                                tctx->builtin_tys._dnum,
                                tctx->builtin_tys._dnum};
        bin_op_def(wnum_dnum_char_left_tys, result_tys,
                   wnum_dnum_char_ty_checker)
    }

    { // // - always results in a `wnum`
        vec(bin_op_tys_t) *bin_ops = hm_insert(token_kind_t, vec(bin_op_tys_t))(
            &tctx->bin_ops, TOK_SLASH_SLASH, (vec(bin_op_tys_t)){0});
        vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

        ty_id_t result_tys[] = {tctx->builtin_tys._wnum,
                                tctx->builtin_tys._wnum,
                                tctx->builtin_tys._wnum};
        bin_op_def(wnum_dnum_char_left_tys, result_tys,
                   wnum_dnum_char_ty_checker)
    }

    { // %
        vec(bin_op_tys_t) *bin_ops = hm_insert(token_kind_t, vec(bin_op_tys_t))(
            &tctx->bin_ops, TOK_SLASH_SLASH, (vec(bin_op_tys_t)){0});
        vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

        ty_id_t left_result_tys[] = {tctx->builtin_tys._wnum,
                                     tctx->builtin_tys._dnum,
                                     tctx->builtin_tys._char};
        bin_op_def(left_result_tys, left_result_tys, wnum_dnum_char_ty_checker)
    }

    { // ^
        vec(bin_op_tys_t) *bin_ops = hm_insert(token_kind_t, vec(bin_op_tys_t))(
            &tctx->bin_ops, TOK_PERCENT, (vec(bin_op_tys_t)){0});
        vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

        ty_id_t left_result_tys[] = {tctx->builtin_tys._wnum,
                                     tctx->builtin_tys._dnum};
        bin_op_def(left_result_tys, left_result_tys, wnum_ty_checker)
    }

    // Relational
    { // > | >= | < | <=
        token_kind_t ops[] = {TOK_GT, TOK_GT_EQ, TOK_LT, TOK_LT_EQ};
        for (size_t i = 0; i < (sizeof(ops) / sizeof(ops[0])); ++i)
        {
            vec(bin_op_tys_t) *bin_ops =
                hm_insert(token_kind_t, vec(bin_op_tys_t))(
                    &tctx->bin_ops, ops[i], (vec(bin_op_tys_t)){0});
            vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

            ty_id_t result_tys[] = {
                tctx->builtin_tys._bool, tctx->builtin_tys._bool,
                tctx->builtin_tys._bool, tctx->builtin_tys._bool};

            bin_op_def(wnum_dnum_char_left_tys, result_tys,
                       wnum_dnum_bool_char_ty_checker)
        }
    }

    { // == | !=
        token_kind_t ops[] = {TOK_EQ_EQ, TOK_BANG_EQ};
        for (size_t i = 0; i < (sizeof(ops) / sizeof(ops[0])); ++i)
        {
            vec(bin_op_tys_t) *bin_ops =
                hm_insert(token_kind_t, vec(bin_op_tys_t))(
                    &tctx->bin_ops, ops[i], (vec(bin_op_tys_t)){0});
            vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

            ty_id_t result_tys[] = {
                tctx->builtin_tys._bool, tctx->builtin_tys._bool,
                tctx->builtin_tys._bool, tctx->builtin_tys._bool};

            bin_op_def(wnum_dnum_bool_char_left_tys, result_tys,
                       wnum_dnum_bool_char_ty_checker);

            *vec_expand(bin_op_tys_t)(bin_ops) =
                (bin_op_tys_t){.result = tctx->builtin_tys._bool,
                               .left = tctx->builtin_tys._str,
                               .right = str_ty_checker};
        }
    }

    // Logical
    { // AND | OR
        token_kind_t ops[] = {TOK_KW_AND, TOK_KW_OR};
        for (size_t i = 0; i < (sizeof(ops) / sizeof(ops[0])); ++i)
        {
            vec(bin_op_tys_t) *bin_ops =
                hm_insert(token_kind_t, vec(bin_op_tys_t))(
                    &tctx->bin_ops, ops[i], (vec(bin_op_tys_t)){0});
            vec_new(bin_op_tys_t)(bin_ops, NULL, 4);

            ty_id_t left_result_tys[] = {tctx->builtin_tys._bool};

            bin_op_def(left_result_tys, left_result_tys, bool_ty_checker)
        }
    }

#undef bin_op_def
}

void ty_ctx_init_un_ops(ty_ctx_t *tctx)
{
#define un_op_def(res, e_tys)                                                  \
    {                                                                          \
        un_op_tys_t *op = vec_expand(un_op_tys_t)(un_ops);                     \
        un_op_tys_new(op, (res));                                              \
                                                                               \
        for (size_t i = 0; i < (sizeof(e_tys) / sizeof((e_tys)[0])); ++i)      \
            *vec_expand(ty_id_t)(&op->tys) = (e_tys)[i];                       \
    }

    { // +
        vec(un_op_tys_t) *un_ops = hm_insert(token_kind_t, vec(un_op_tys_t))(
            &tctx->un_ops, TOK_PLUS, (vec(un_op_tys_t)){0});
        vec_new(un_op_tys_t)(un_ops, un_op_tys_free, 4);

        ty_id_t w_tys[] = {tctx->builtin_tys._wnum, tctx->builtin_tys._char,
                           tctx->builtin_tys._bool};
        un_op_def(tctx->builtin_tys._wnum, w_tys);

        ty_id_t d_tys[] = {tctx->builtin_tys._dnum};
        un_op_def(tctx->builtin_tys._dnum, d_tys);
    }

    { // -
        vec(un_op_tys_t) *un_ops = hm_insert(token_kind_t, vec(un_op_tys_t))(
            &tctx->un_ops, TOK_MINUS, (vec(un_op_tys_t)){0});
        vec_new(un_op_tys_t)(un_ops, un_op_tys_free, 4);

        ty_id_t w_tys[] = {tctx->builtin_tys._wnum, tctx->builtin_tys._char,
                           tctx->builtin_tys._bool};
        un_op_def(tctx->builtin_tys._wnum, w_tys);

        ty_id_t d_tys[] = {tctx->builtin_tys._dnum};
        un_op_def(tctx->builtin_tys._dnum, d_tys);
    }

    { // NOT
        vec(un_op_tys_t) *un_ops = hm_insert(token_kind_t, vec(un_op_tys_t))(
            &tctx->un_ops, TOK_KW_NOT, (vec(un_op_tys_t)){0});
        vec_new(un_op_tys_t)(un_ops, un_op_tys_free, 4);

        ty_id_t b_tys[] = {tctx->builtin_tys._bool};
        un_op_def(tctx->builtin_tys._bool, b_tys);
    }

#undef un_op_def
}

bool ty_ctx_find_candidate_bin_op(ty_ctx_t *tctx, bin_op_t *candidate,
                                  token_kind_t op, ty_id_t left, ty_id_t right)
{
    vec(bin_op_tys_t) const *ops =
        hm_get(token_kind_t, vec(bin_op_tys_t))(&tctx->bin_ops, &op);
    if (ops == NULL)
        return false;

    vec_for_each(bin_op_tys_t, op, (*ops), {
        if (op->left != left || !op->right(tctx, right))
            continue;

        candidate->result = op->result;
        candidate->left = op->left;
        candidate->right = right;

        return true;
    });

    return false;
}

bool ty_ctx_find_candidate_un_op(ty_ctx_t *tctx, un_op_t *candidate,
                                 token_kind_t op, ty_id_t ty)
{
    vec(un_op_tys_t) const *ops =
        hm_get(token_kind_t, vec(un_op_tys_t))(&tctx->un_ops, &op);
    if (ops == NULL)
        return false;

    vec_for_each(un_op_tys_t, op, (*ops), {
        if (!ty_ctx_multi_match_ty(tctx, &op->tys, ty))
            continue;

        candidate->result = op->result;
        candidate->ty = ty;

        return true;
    });

    return false;
}

ty_id_t ty_ctx_intern(ty_ctx_t *tctx, ty_t ty)
{
    ty_id_t const *id = hm_get(ty_t, ty_id_t)(&tctx->l_tbl, &ty);
    if (id != NULL)
        return *id;

    ty_id_t ty_id = tctx->tys.len;
    hm_insert(ty_t, ty_id_t)(&tctx->l_tbl, ty, ty_id);
    *vec_expand(ty_t)(&tctx->tys) = ty;

    return ty_id;
}

ty_t const *ty_ctx_get(ty_ctx_t const *tctx, ty_id_t id)
{
    return vec_get(ty_t)(&tctx->tys, id);
}

ty_t *ty_ctx_get_mut(ty_ctx_t *tctx, ty_id_t id)
{
    return vec_get_mut(ty_t)(&tctx->tys, id);
}

bool ty_ctx_is_error(ty_ctx_t *tctx, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    return ty->kind == TY_ERROR;
}

ty_id_t ty_ctx_make_error_ty(ty_ctx_t *tctx)
{
    return ty_ctx_intern(tctx, (ty_t){.kind = TY_ERROR});
}

ty_id_t ty_ctx_make_wnum_ty(ty_ctx_t *tctx)
{
    return ty_ctx_intern(tctx, (ty_t){.kind = TY_WNUM});
}

ty_id_t ty_ctx_make_dnum_ty(ty_ctx_t *tctx)
{
    return ty_ctx_intern(tctx, (ty_t){.kind = TY_DNUM});
}

ty_id_t ty_ctx_make_bool_ty(ty_ctx_t *tctx)
{
    return ty_ctx_intern(tctx, (ty_t){.kind = TY_BOOL});
}

ty_id_t ty_ctx_make_char_ty(ty_ctx_t *tctx)
{
    return ty_ctx_intern(tctx, (ty_t){.kind = TY_CHAR});
}

ty_id_t ty_ctx_make_str_ty(ty_ctx_t *tctx)
{
    return ty_ctx_intern(tctx, (ty_t){.kind = TY_STR});
}

ty_id_t ty_ctx_make_array_ty(ty_ctx_t *tctx, ty_id_t inner_ty_id, size_t n)
{
    return ty_ctx_intern(
        tctx, (ty_t){.kind = TY_ARRAY,
                     .data = {.array = {.ty = inner_ty_id, .n = n}}});
}

bool ty_ctx_as_array_ty(ty_ctx_t *tctx, ty_id_t ty_id, struct ty_array_t *data)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    if (ty == NULL || ty->kind != TY_ARRAY)
        return false;

    data->ty = ty->data.array.ty;
    data->n = ty->data.array.n;

    return true;
}

void ty_ctx_ty_fmt_append(ty_ctx_t *tctx, string_t *out, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    switch (ty->kind)
    {
        case TY_ERROR:
            string_appendf(out, "<!!!>");
            return;

        case TY_WNUM:
            string_appendf(out, "wnum");
            return;
        case TY_DNUM:
            string_appendf(out, "dnum");
            return;
        case TY_BOOL:
            string_appendf(out, "bool");
            return;
        case TY_CHAR:
            string_appendf(out, "char");
            return;
        case TY_STR:
            string_appendf(out, "str");
            return;

        case TY_ARRAY:
        {
            drop(string_free) string_t inner;
            string_init_wcap(&inner, 8);
            ty_ctx_ty_fmt_append(tctx, &inner, ty->data.array.ty);

            ty->data.array.n == SIZE_MAX
                ? string_appendf(out, "%s[]", inner.data)
                : string_appendf(out, "%s[%zu]", inner.data, ty->data.array.n);

            return;
        }

        default:
            todo()
    }
}

void ty_ctx_ty_fmt(ty_ctx_t *tctx, string_t *out, ty_id_t ty_id)
{
    string_init_wcap(out, 8);
    ty_ctx_ty_fmt_append(tctx, out, ty_id);
}

char const *ty_ctx_ty_article(ty_ctx_t *tctx, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    switch (ty->kind)
    {
        case TY_ERROR:
            return "an";

        case TY_WNUM:
        case TY_DNUM:
        case TY_BOOL:
        case TY_CHAR:
        case TY_STR:
            return "a";

        case TY_ARRAY:
            return ty_ctx_ty_article(tctx, ty->data.array.ty);

        default:
            todo()
    }
}

bool ty_ctx_multi_match_ty(ty_ctx_t *tctx, vec(ty_id_t) const *basis, ty_id_t b)
{
    bool matched = false;
    vec_for_each(ty_id_t, ty, (*basis),
                 { matched = matched || ty_ctx_match_ty(tctx, *ty, b); });
    return matched;
}

bool ty_ctx_match_ty(ty_ctx_t *tctx, ty_id_t a, ty_id_t b)
{
    if (a == b)
        return true;

    ty_t const *a_ty = ty_ctx_get(tctx, a), *b_ty = ty_ctx_get(tctx, b);
    // TODO: add additional conditions based on other type compatibilities
    switch (a_ty->kind)
    {
        case TY_ERROR:
            return true;

        case TY_ARRAY:
            return b_ty->kind == TY_ARRAY &&
                   ty_ctx_match_ty(tctx, a_ty->data.array.ty,
                                   b_ty->data.array.ty) &&
                   a_ty->data.array.n == b_ty->data.array.n;

        default:
        {
            switch (b_ty->kind)
            {
                case TY_ERROR:
                    return true;

                default:
                    return false;
            }
        }
    }
}

// // ---- coercion
// -------------------------------------------------------------

// sem_coercion_t sem_coerce(sem_ty_t from, sem_ty_t to)
// {
//     if (from == to)
//         return COERCE_IDENTITY;

//     switch (to->kind)
//     {
//         case TYK_DNUM:
//             if (from->kind == TYK_WNUM)
//                 return COERCE_NUM_WIDEN;
//             break;

//         case TYK_DYN_ARRAY:
//             // `T[N]` into `T[]`
//             if (from->kind == TYK_ARRAY && from->elem == to->elem)
//                 return COERCE_ARRAY_TO_DYN;
//             break;

//         default:
//             break;
//     }

//     return COERCE_FAIL;
// }

// bool sem_ty_assignable(sem_ty_t dst, sem_ty_t src)
// {
//     return sem_coerce(src, dst) != COERCE_FAIL;
// }

// sem_ty_t sem_ty_join(sem_ty_t a, sem_ty_t b)
// {
//     if (sem_coerce(b, a) != COERCE_FAIL)
//         return a;
//     if (sem_coerce(a, b) != COERCE_FAIL)
//         return b;
//     return NULL;
// }

// // ---- casts
// ----------------------------------------------------------------

// sem_cast_t sem_cast(sem_ty_t from, sem_ty_t to)
// {
//     if (from == to)
//         return CAST_IDENTITY;
//     if (sem_coerce(from, to) != COERCE_FAIL)
//         return CAST_COERCE;

//     switch (from->kind)
//     {
//         case TYK_DNUM:
//             if (to->kind == TYK_WNUM)
//                 return CAST_DNUM_TO_WNUM;
//             break;

//         case TYK_BOOL:
//             if (sem_ty_is_numeric(to))
//                 return CAST_BOOL_TO_NUM;
//             break;

//         case TYK_CHAR:
//             if (to->kind == TYK_WNUM)
//                 return CAST_CHAR_TO_WNUM;
//             break;

//         case TYK_WNUM:
//             if (to->kind == TYK_CHAR)
//                 return CAST_WNUM_TO_CHAR;
//             break;

//         default:
//             break;
//     }

//     return CAST_INVALID;
// }

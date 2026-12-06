#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/collection/hash_map.h"
#include "core/string/string.h"
#include "semantic/ty.h"
#include "utils/drop.h"
#include "utils/guard.h"

define_vec(ty_id_t);
define_vec(ty_t);
define_vec(ty_inst_t);
define_hm(ty_t, ty_id_t);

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

eq_decl(ty_kind_t) { return *a == *b; }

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
    size_t d_hash = hasher(ty_data_t)(&val->data);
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

// #define SCALAR(k, n) {.kind = (k), .elem = NULL, .len = -1, .name = (n)}

// struct sem_ty_data const sem_ty_error = SCALAR(TYK_ERROR, "{error}");
// struct sem_ty_data const sem_ty_wnum = SCALAR(TYK_WNUM, "wnum");
// struct sem_ty_data const sem_ty_dnum = SCALAR(TYK_DNUM, "dnum");
// struct sem_ty_data const sem_ty_bool = SCALAR(TYK_BOOL, "bool");
// struct sem_ty_data const sem_ty_char = SCALAR(TYK_CHAR, "char");
// struct sem_ty_data const sem_ty_str = SCALAR(TYK_STR, "string");

// ---- interner ---------------------------------------------------------------

void ty_ctx_new(ty_ctx_t *tctx)
{
    hm_new(ty_t, ty_id_t)(&tctx->l_tbl, hasher(ty_t), eq(ty_t), NULL, NULL);
    vec_new(ty_t)(&tctx->tys, NULL, 8);

    ty_ctx_init_builtin(tctx);
}

void ty_ctx_free(ty_ctx_t *tctx)
{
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

ty_id_t ty_ctx_make_array_ty(ty_ctx_t *tctx, ty_id_t inner_ty_id, size_t n)
{
    return ty_ctx_intern(
        tctx, (ty_t){.kind = TY_CHAR,
                     .data = {.array = {.ty = inner_ty_id, .n = n}}});
}

void ty_ctx_ty_fmt(ty_ctx_t *tctx, string_t *out, ty_id_t ty_id)
{
    ty_t const *ty = ty_ctx_get(tctx, ty_id);
    switch (ty->kind)
    {
        case TY_ERROR:
            return string_from(out, "<!!!>");

        case TY_WNUM:
            return string_from(out, "wnum");
        case TY_DNUM:
            return string_from(out, "dnum");
        case TY_BOOL:
            return string_from(out, "bool");
        case TY_CHAR:
            return string_from(out, "char");

        case TY_ARRAY:
        {
            drop(string_free) string_t inner;
            ty_ctx_ty_fmt(tctx, &inner, ty->data.array.ty);
            string_format(out,
                          ty->data.array.n == SIZE_MAX ? "%s[]" : "%s[%zu]",
                          inner.data, ty->data.array.n);
            return;
        }

        default:
            todo()
    }
}

bool ty_ctx_match_ty(ty_ctx_t *tctx, ty_id_t a, ty_id_t b)
{
    if (a == b)
        return true;

    ty_t const *a_ty = ty_ctx_get(tctx, a), *b_ty = ty_ctx_get(tctx, b);
    // TODO: add additional conditions based on other type compatibilities
    if (a_ty->kind != b_ty->kind)
        return false;

    switch (a_ty->kind)
    {
        case TY_ARRAY:
        {
            return ty_ctx_match_ty(tctx, a_ty->data.array.ty,
                                   b_ty->data.array.ty) &&
                   a_ty->data.array.n == b_ty->data.array.n;
        }

        default:
            return false;
    }
}

/// `wnum[3][4]` is an array of 3 arrays of 4 wnums, so the new outermost
/// suffix goes right after the base name, before the element's suffixes.
// static char *array_name(sem_ty_t elem, int64_t len)
// {
//     char const *e = elem->name;

//     char suffix[32];
//     if (len < 0)
//         snprintf(suffix, sizeof suffix, "[]");
//     else
//         snprintf(suffix, sizeof suffix, "[%lld]", (long long)len);

//     char const *bracket = strchr(e, '[');
//     size_t base_n = bracket != NULL ? (size_t)(bracket - e) : strlen(e);

//     char *name = malloc(strlen(e) + strlen(suffix) + 1);
//     if (name == NULL)
//         panic("failed to allocate type name");

//     memcpy(name, e, base_n);
//     name[base_n] = '\0';
//     strcat(name, suffix);
//     strcat(name, e + base_n);
//     return name;
// }

// /// The one node for this array type, creating it on first use.
// static sem_ty_t intern_array(ty_ctx_t *tcx, sem_ty_kind_t kind, sem_ty_t
// elem,
//                              int64_t len)
// {
//     if (elem == STY_ERROR)
//         return STY_ERROR;

//     // Linear search is fine for the handful of array types a program has.
//     for (size_t i = 0; i < tcx->len; ++i)
//     {
//         struct sem_ty_data const *t = tcx->types[i];
//         if (t->kind == kind && t->elem == elem && t->len == len)
//             return t;
//     }

//     if (tcx->len == tcx->cap)
//     {
//         size_t cap = tcx->cap == 0 ? 8 : tcx->cap * 2;
//         struct sem_ty_data **types = realloc(tcx->types, cap * sizeof
//         *types); if (types == NULL)
//             panic("failed to allocate array types");
//         tcx->types = types;
//         tcx->cap = cap;
//     }

//     struct sem_ty_data *t = malloc(sizeof *t);
//     if (t == NULL)
//         panic("failed to allocate array type");
//     *t = (struct sem_ty_data){
//         .kind = kind, .elem = elem, .len = len, .name = array_name(elem,
//         len)};
//     return tcx->types[tcx->len++] = t;
// }

// sem_ty_t sem_ty_array(ty_ctx_t *tcx, sem_ty_t elem, int64_t len)
// {
//     return intern_array(tcx, TYK_ARRAY, elem, len);
// }

// sem_ty_t sem_ty_dyn_array(ty_ctx_t *tcx, sem_ty_t elem)
// {
//     return intern_array(tcx, TYK_DYN_ARRAY, elem, -1);
// }

// // ---- tokens to types
// ------------------------------------------------------

// sem_ty_t sem_ty_from_reserved_word(token_kind_t kind)
// {
//     switch (kind)
//     {
//         case TOK_RW_WNUM:
//             return STY_WNUM;
//         case TOK_RW_DNUM:
//             return STY_DNUM;
//         case TOK_RW_BOOL:
//             return STY_BOOL;
//         case TOK_RW_CHAR:
//             return STY_CHAR;
//         default:
//             panic("token kind %s is not a type", token_kind_name(kind));
//     }
// }

// sem_ty_t sem_ty_of_literal(token_kind_t kind)
// {
//     switch (kind)
//     {
//         case TOK_INT:
//             return STY_WNUM;
//         case TOK_FLOAT:
//             return STY_DNUM;
//         case TOK_BOOL:
//         case TOK_KW_TRUE:
//         case TOK_KW_FALSE:
//             return STY_BOOL;
//         case TOK_CHAR:
//             return STY_CHAR;
//         case TOK_STR:
//             return STY_STR;
//         default:
//             panic("token kind %s is not a literal", token_kind_name(kind));
//     }
// }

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

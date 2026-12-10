#ifndef __SEMANTIC_TYPES_H__
#define __SEMANTIC_TYPES_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "collection/hash_map.h"
#include "collection/vec.h"
#include "lexical/token.h"

typedef size_t ty_id_t;
declare_vec(ty_id_t);

typedef struct
{
    union ty_data_t
    {
        struct ty_array_t
        {
            ty_id_t ty;
            size_t n;
        } array;
    } data;

    enum ty_kind_t
    {
        TY_ERROR,

        // TODO: add TY_INFER

        /// Whole number (`wnum`)
        TY_WNUM,
        /// Decimal number (`dnum`)
        TY_DNUM,

        TY_BOOL,
        TY_CHAR,

        /// String literals. There is no string variable type yet (`str` is
        /// reserved), so strings can only be written.
        TY_STR,

        /// Array
        TY_ARRAY,
    } kind;
} ty_t;

typedef enum ty_kind_t ty_kind_t;
typedef union ty_data_t ty_data_t;

declare_vec(ty_t);

hasher_decl(ty_kind_t);

hasher_decl(ty_data_t);

hasher_decl(ty_t);
eq_decl(ty_t);

typedef struct
{
    ty_id_t id;
    span_t span;
} ty_inst_t;

declare_vec(ty_inst_t);
declare_hm(ty_t, ty_id_t);

typedef struct ty_ctx_t ty_ctx_t;

typedef struct
{
    vec(ty_id_t) left, right;
    ty_id_t result;
} bin_op_tys_t;

void bin_op_tys_new(bin_op_tys_t *op, ty_id_t result);
void bin_op_tys_free(bin_op_tys_t *op);

declare_vec(bin_op_tys_t);
declare_hm(token_kind_t, vec(bin_op_tys_t));

typedef struct
{
    vec(ty_id_t) tys;
    ty_id_t result;
} un_op_tys_t;

void un_op_tys_new(un_op_tys_t *op, ty_id_t result);
void un_op_tys_free(un_op_tys_t *op);

declare_vec(un_op_tys_t);
declare_hm(token_kind_t, vec(un_op_tys_t));

typedef struct
{
    ty_id_t result, left, right;
} bin_op_t;

typedef struct
{
    ty_id_t result, ty;
} un_op_t;

struct ty_ctx_t
{
    hash_map(token_kind_t, vec(bin_op_tys_t)) bin_ops;
    hash_map(token_kind_t, vec(un_op_tys_t)) un_ops;

    hash_map(ty_t, ty_id_t) l_tbl;
    vec(ty_t) tys;

    struct
    {
        ty_id_t _error, _wnum, _dnum, _bool, _char, _str;
    } builtin_tys;
};

void ty_ctx_new(ty_ctx_t *tctx);
void ty_ctx_free(ty_ctx_t *tctx);

void ty_ctx_init_builtin(ty_ctx_t *tctx);
void ty_ctx_init_bin_ops(ty_ctx_t *tctx);
void ty_ctx_init_un_ops(ty_ctx_t *tctx);

bool ty_ctx_find_candidate_bin_op(ty_ctx_t *tctx, bin_op_t *candidate,
                                  token_kind_t op, ty_id_t left, ty_id_t right);
bool ty_ctx_find_candidate_un_op(ty_ctx_t *tctx, un_op_t *candidate,
                                 token_kind_t op, ty_id_t ty);

ty_id_t ty_ctx_intern(ty_ctx_t *tctx, ty_t ty);
ty_t const *ty_ctx_get(ty_ctx_t const *tctx, ty_id_t id);
ty_t *ty_ctx_get_mut(ty_ctx_t *tctx, ty_id_t id);

bool ty_ctx_is_error(ty_ctx_t *tctx, ty_id_t ty_id);

ty_id_t ty_ctx_make_error_ty(ty_ctx_t *tctx);
ty_id_t ty_ctx_make_wnum_ty(ty_ctx_t *tctx);
ty_id_t ty_ctx_make_dnum_ty(ty_ctx_t *tctx);
ty_id_t ty_ctx_make_bool_ty(ty_ctx_t *tctx);
ty_id_t ty_ctx_make_char_ty(ty_ctx_t *tctx);
ty_id_t ty_ctx_make_str_ty(ty_ctx_t *tctx);
ty_id_t ty_ctx_make_array_ty(ty_ctx_t *tctx, ty_id_t inner_ty_id, size_t n);

bool ty_ctx_as_array_ty(ty_ctx_t *tctx, ty_id_t ty_id, struct ty_array_t *data);

void ty_ctx_ty_fmt_append(ty_ctx_t *tctx, string_t *out, ty_id_t ty_id);
void ty_ctx_ty_fmt(ty_ctx_t *tctx, string_t *out, ty_id_t ty_id);
char const *ty_ctx_ty_article(ty_ctx_t *tctx, ty_id_t ty_id);

bool ty_ctx_match_ty(ty_ctx_t *tctx, ty_id_t a, ty_id_t b);
bool ty_ctx_multi_match_ty(ty_ctx_t *tctx, vec(ty_id_t) const *basis,
                           ty_id_t b);

// /// The static array `elem[len]` (`len > 0`). `STY_ERROR` if `elem` is.
// sem_ty_t sem_ty_array(ty_ctx_t *tcx, sem_ty_t elem, int64_t len);
// /// The dynamic array `elem[]`. `STY_ERROR` if `elem` is.
// sem_ty_t sem_ty_dyn_array(ty_ctx_t *tcx, sem_ty_t elem);

// ---- queries --------------------------------------------------------------

// static inline ty_kind_t sem_ty_kind(sem_ty_t ty) { return ty->kind; }

// /// `T[N]` or `T[]`.
// static inline bool sem_ty_is_array(sem_ty_t ty)
// {
//     return ty->kind == TYK_ARRAY || ty->kind == TYK_DYN_ARRAY;
// }
// static inline bool sem_ty_is_static_array(sem_ty_t ty)
// {
//     return ty->kind == TYK_ARRAY;
// }
// static inline bool sem_ty_is_dyn_array(sem_ty_t ty)
// {
//     return ty->kind == TYK_DYN_ARRAY;
// }
// static inline bool sem_ty_is_numeric(sem_ty_t ty)
// {
//     return ty->kind == TYK_WNUM || ty->kind == TYK_DNUM;
// }

// /// Element type of an array type.
// static inline sem_ty_t sem_ty_elem(sem_ty_t array) { return array->elem; }
// /// Length of a static array, or -1 for a dynamic one.
// static inline int64_t sem_ty_len(sem_ty_t array) { return array->len; }
// /// Source name of a type, e.g. `"wnum[3][4]"`. Valid until its `ty_ctx_t` is
// /// freed.
// static inline char const *sem_ty_name(sem_ty_t ty) { return ty->name; }

// /// Type named by a type keyword (`wnum`, `dnum`, `bool`, `char`).
// sem_ty_t sem_ty_from_reserved_word(token_kind_t kind);
// /// Type of a literal token.
// sem_ty_t sem_ty_of_literal(token_kind_t kind);

// ---- coercion: implicit conversions ----------------------------------------

/// How a value of one type is implicitly converted to another, like rustc's
/// coercion adjustments. Later passes can use it to insert the conversion.
typedef enum : uint8_t
{
    COERCE_FAIL,         // no implicit conversion
    COERCE_IDENTITY,     // same type
    COERCE_NUM_WIDEN,    // `wnum` to `dnum`, loses nothing
    COERCE_ARRAY_TO_DYN, // `T[N]` or `T[]` to `T[]`, same element type
} sem_coercion_t;

// /// Rule for storing a `from` value where a `to` is expected. Element types
// /// must match exactly, `dnum[] = wnum[3]` is rejected (an array literal is
// /// instead checked against the target's element type). A dynamic array can't
// /// become a static one, its length is unknown.
// sem_coercion_t sem_coerce(sem_ty_t from, sem_ty_t to);

// /// Whether a value of type `src` can be stored in a variable of type `dst`.
// bool sem_ty_assignable(sem_ty_t dst, sem_ty_t src);

// /// The common type of two types, as for the elements of an array literal:
// /// whichever one the other coerces to (`[1, 2.5]` is `dnum`), or `NULL`.
// sem_ty_t sem_ty_join(sem_ty_t a, sem_ty_t b);

// // ---- casts: explicit conversions
// -------------------------------------------

// /// What an explicit conversion does, like rustc's `CastKind`. Every coercion
// /// is also a valid cast.
// typedef enum : uint8_t
// {
//     CAST_INVALID,
//     CAST_IDENTITY,
//     CAST_COERCE,       // an implicit coercion, see `sem_coerce`
//     CAST_DNUM_TO_WNUM, // truncates toward zero
//     CAST_BOOL_TO_NUM,  // false = 0, true = 1
//     CAST_CHAR_TO_WNUM, // the character code
//     CAST_WNUM_TO_CHAR, // from a character code
// } sem_cast_t;

// /// Rule for an explicit conversion from `from` to `to`.
// sem_cast_t sem_cast(sem_ty_t from, sem_ty_t to);

#endif

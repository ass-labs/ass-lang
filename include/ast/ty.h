#ifndef __AST_TY_H__
#define __AST_TY_H__

#include <stdbool.h>
#include <stdint.h>

#include "lexical/token.h"

struct expr_t;

typedef struct n_ty_t n_ty_t;

struct n_ty_t
{
    union n_ty_data_t
    {
        token_t nominal;

        /// `T[]` (dynamic) | `T[N]` (static).
        struct n_ty_array_t
        {
            token_t lbracket;

            /// Element type, heap-allocated and owned by this type. For
            /// `wnum[3][4]` the outer array's `elem` is `wnum[4]`.
            n_ty_t *elem;

            /// NULL for dynamic `T[]`. For `T[N]`, the unevaluated size
            /// expression, owned by this type. Sema checks that it is a
            /// positive constant and stores the value in `len`.
            struct expr_t *size;

            // /// Static arrays only: the evaluated length, or -1 until sema
            // /// has run.
            // int64_t len;
        } array;
    } data;

    enum n_ty_kind_t : uint8_t
    {
        N_TY_NOMINAL, // wnum, dnum, bool, char (resolved by name in sema)
        N_TY_ARRAY,   // T[] or T[N]
    } kind;

    span_t span;
};

typedef enum n_ty_kind_t n_ty_kind_t;

n_ty_t ty_new_nominal(token_t name);

/// Builds `elem[size]`, or `elem[]` when `size` is NULL. Takes ownership of
/// `size` and moves `elem` onto the heap, so the caller must not free the
/// `elem` it passed in.
n_ty_t ty_new_array(token_t lbracket, n_ty_t elem, struct expr_t *size);

/// Releases everything the type owns (element types, size expressions). The
/// `n_ty_t` itself is a value and is not freed. Safe on any kind; call it from
/// the owner's free function (e.g. `stmt_free` for a declaration).
void ty_free(n_ty_t *ty);

static inline bool ty_is_array(n_ty_t const *ty)
{
    return ty->kind == N_TY_ARRAY;
}

static inline bool ty_is_dynamic_array(n_ty_t const *ty)
{
    return ty->kind == N_TY_ARRAY && ty->data.array.size == NULL;
}

static inline bool ty_is_static_array(n_ty_t const *ty)
{
    return ty->kind == N_TY_ARRAY && ty->data.array.size != NULL;
}

#endif

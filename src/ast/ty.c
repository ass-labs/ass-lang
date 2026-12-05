#include <stdlib.h>

#include "ast/expr.h"
#include "ast/ty.h"
#include "utils/guard.h"

n_ty_t ty_new_nominal(token_t name)
{
    return (n_ty_t){.kind = N_TY_NOMINAL, .data.nominal = name};
}

n_ty_t ty_new_array(token_t lbracket, n_ty_t elem, struct expr_t *size)
{
    n_ty_t *boxed = malloc(sizeof *boxed);
    if (boxed == NULL)
        panic("failed to allocate a type");

    *boxed = elem;
    return (n_ty_t){.kind = N_TY_ARRAY,
                    .data.array = {.lbracket = lbracket,
                                   .elem = boxed,
                                   .size = size,
                                   /* .len = -1 */}};
}

void ty_free(n_ty_t *ty)
{
    if (ty->kind != N_TY_ARRAY)
        return;

    ty_free(ty->data.array.elem);
    free(ty->data.array.elem);

    if (ty->data.array.size != NULL)
        expr_free(ty->data.array.size); // use your expr free function
}

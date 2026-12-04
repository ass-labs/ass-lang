#include "semantic/scope.h"
#include "core/collection/hash_map.h"
#include "core/collection/vec.h"
#include "utils/guard.h"

define_vec(scope_t);
define_vec(scope_id_t);

void scope_new(scope_t *scope)
{
    hm_new(string_slice_t, sym_id_t)(&scope->syms, hasher(string_slice_t),
                                     eq(string_slice_t), NULL, NULL);
}

void scope_free(scope_t *scope);

void scope_table_new(scope_table_t *table)
{
    vec_new(scope_t)(&table->scopes, NULL, 8);
}

void scope_table_free(scope_table_t *table)
{
    vec_free(scope_t)(&table->scopes);
}

scope_cr_t scope_table_create(scope_table_t *table)
{
    scope_id_t id = table->scopes.len;
    return (scope_cr_t){
        .scope = vec_expand(scope_t)(&table->scopes),
        .id = id,
    };
}

scope_t const *scope_table_get(scope_table_t const *table, scope_id_t id)
{
    assert(id < table->scopes.len, "invalid scopebol id");
    return table->scopes.data + id;
}

scope_t *scope_table_get_mut(scope_table_t *table, scope_id_t id)
{
    return (scope_t *)scope_table_get(table, id);
}

void scope_ctx_new(scope_ctx_t *sctx)
{
    scope_table_new(&sctx->table);
    vec_new(scope_id_t)(&sctx->stack, NULL, 2);

    scope_ctx_push_new(sctx);
}

void scope_ctx_free(scope_ctx_t *sctx)
{
    scope_table_free(&sctx->table);
    vec_free(scope_id_t)(&sctx->stack);
}

void scope_ctx_push_new(scope_ctx_t *sctx)
{
    scope_cr_t res = scope_table_create(&sctx->table);
    scope_ctx_push(sctx, res.id);
}

void scope_ctx_push(scope_ctx_t *sctx, scope_id_t id)
{
    vec_push(scope_id_t)(&sctx->stack, id);
}

bool scope_ctx_pop(scope_ctx_t *sctx)
{
    bool pop = (sctx->stack.len > 1);
    if (pop)
        vec_pop(scope_id_t)(&sctx->stack);

    return pop;
}

scope_id_t scope_ctx_top_id(scope_ctx_t const *sctx)
{
    scope_id_t const *id = vec_last(scope_id_t)(&sctx->stack);
    assert(id != NULL, "scope stack must not underflow of scopes");
    return *id;
}

scope_t const *scope_ctx_top(scope_ctx_t const *sctx)
{
    scope_id_t id = scope_ctx_top_id(sctx);
    return vec_get(scope_t)(&sctx->table.scopes, id);
}

scope_t *scope_ctx_top_mut(scope_ctx_t *sctx)
{
    scope_id_t id = scope_ctx_top_id(sctx);
    return vec_get_mut(scope_t)(&sctx->table.scopes, id);
}

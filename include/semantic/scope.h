#ifndef __SEMANTIC_SCOPE_H__
#define __SEMANTIC_SCOPE_H__

#include "core/collection/hash_map.h"
#include "core/collection/vec.h"
#include "semantic/symbol.h"

typedef struct
{
    // vec(sym_id_t) syms;
    hash_map(string_slice_t, sym_id_t) syms;
} scope_t;

declare_vec(scope_t);

void scope_new(scope_t *scope);
void scope_free(scope_t *scope);

typedef size_t scope_id_t;
declare_vec(scope_id_t);

typedef struct
{
    vec(scope_t) scopes;
} scope_table_t;

void scope_table_new(scope_table_t *table);
void scope_table_free(scope_table_t *table);

typedef struct
{
    scope_t *scope;
    scope_id_t id;
} scope_cr_t;

scope_cr_t scope_table_create(scope_table_t *table);
scope_t const *scope_table_get(scope_table_t const *table, scope_id_t id);
scope_t *scope_table_get_mut(scope_table_t *table, scope_id_t id);

typedef struct
{
    scope_table_t table;
    vec(scope_id_t) stack;
} scope_ctx_t;

void scope_ctx_new(scope_ctx_t *sctx);
void scope_ctx_free(scope_ctx_t *sctx);

void scope_ctx_push_new(scope_ctx_t *sctx);
void scope_ctx_push(scope_ctx_t *sctx, scope_id_t);
bool scope_ctx_pop(scope_ctx_t *sctx);

scope_id_t scope_ctx_top_id(scope_ctx_t const *sctx);
scope_t const *scope_ctx_top(scope_ctx_t const *sctx);
scope_t *scope_ctx_top_mut(scope_ctx_t *sctx);

#define scope_enter(sctx, block)                                               \
    {                                                                          \
        scope_ctx_push_new(&(sctx));                                             \
        block scope_ctx_pop(&(sctx));                                            \
    }

#endif

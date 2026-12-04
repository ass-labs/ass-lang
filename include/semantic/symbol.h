#ifndef __SEMANTIC_SYMBOL_H__
#define __SEMANTIC_SYMBOL_H__

#include "core/collection/hash_map.h"
#include "lexical/token.h"
#include "semantic/types.h"

typedef struct
{
    token_t name;
    sem_ty_t ty;
} sym_t;

declare_vec(sym_t);
typedef size_t sym_id_t;
declare_vec(sym_id_t);

declare_hm(string_slice_t, sym_id_t);

typedef struct
{
    vec(sym_t) symbols;
} sym_table_t;

void sym_table_new(sym_table_t *table);
void sym_table_free(sym_table_t *table);

typedef struct
{
    sym_t *sym;
    sym_id_t id;
} sym_cr_t;

sym_cr_t sym_table_create(sym_table_t *table);
sym_t const *sym_table_get(sym_table_t const *table, sym_id_t id);
sym_t *sym_table_get_mut(sym_table_t *table, sym_id_t id);

typedef struct
{

} sym_state_t;

#endif

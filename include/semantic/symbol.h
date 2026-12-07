#ifndef __SEMANTIC_SYMBOL_H__
#define __SEMANTIC_SYMBOL_H__

#include "core/collection/hash_map.h"
#include "lexical/token.h"
#include "semantic/ty.h"

typedef struct
{
    token_t name;
    ty_id_t ty;
} sym_t;

declare_vec(sym_t);
typedef size_t sym_id_t;
declare_vec(sym_id_t);

declare_hm(string_slice_t, sym_id_t);

typedef struct
{
    enum sym_state_init_t : uint8_t
    {
        INIT_NONE,
        INIT_PARTIAL,
        INIT_FULL,
    } init;

    bool used;
} sym_state_t;

declare_vec(sym_state_t);

typedef struct
{
    vec(sym_t) symbols;
    vec(sym_state_t) states;
} sym_table_t;

void sym_table_new(sym_table_t *table);
void sym_table_free(sym_table_t *table);

typedef struct
{
    sym_t *sym;
    sym_state_t *state;
    sym_id_t id;
} sym_cr_t;

sym_cr_t sym_table_create(sym_table_t *table);
sym_t const *sym_table_get(sym_table_t const *table, sym_id_t id);
sym_t *sym_table_get_mut(sym_table_t *table, sym_id_t id);

sym_state_t const *sym_table_get_state(sym_table_t const *table, sym_id_t id);
sym_state_t *sym_table_get_mut_state(sym_table_t *table, sym_id_t id);

#endif

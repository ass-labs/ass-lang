#include "semantic/symbol.h"
#include "core/collection/hash_map.h"
#include "utils/guard.h"

define_vec(sym_t);
define_vec(sym_id_t);
define_hm(string_slice_t, sym_id_t);

define_vec(sym_state_t);

void sym_table_new(sym_table_t *table)
{
    vec_new(sym_t)(&table->symbols, NULL, 8);
    vec_new(sym_state_t)(&table->states, NULL, 8);
}

void sym_table_free(sym_table_t *table)
{
    vec_free(sym_t)(&table->symbols);
    vec_free(sym_state_t)(&table->states);
}

sym_cr_t sym_table_create(sym_table_t *table)
{
    sym_id_t id = table->symbols.len;
    sym_state_t *state = vec_expand(sym_state_t)(&table->states);
    *state = (sym_state_t){0};

    return (sym_cr_t){
        .sym = vec_expand(sym_t)(&table->symbols),
        .state = state,
        .id = id,
    };
}

sym_t const *sym_table_get(sym_table_t const *table, sym_id_t id)
{
    assert(id < table->symbols.len, "invalid symbol id");
    return table->symbols.data + id;
}

sym_t *sym_table_get_mut(sym_table_t *table, sym_id_t id)
{
    return (sym_t *)sym_table_get(table, id);
}

sym_state_t const *sym_table_get_state(sym_table_t const *table, sym_id_t id)
{
    return vec_get(sym_state_t)(&table->states, id);
}

sym_state_t *sym_table_get_mut_state(sym_table_t *table, sym_id_t id)
{
    return vec_get_mut(sym_state_t)(&table->states, id);
}

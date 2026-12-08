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

void sym_init_snapshot_init(sym_init_snapshot_t *snap, size_t n)
{
    snap->data = calloc(n > 0 ? n : 1, sizeof(sym_state_init_t));
    if (snap->data == NULL)
        panic("failed to allocate symbol initialization state snapshot buffer");

    snap->n = n;
}

void sym_init_snapshot_free(sym_init_snapshot_t *snap) { free(snap->data); }

void sym_table_init_snap(sym_table_t *table, sym_init_snapshot_t *snap)
{
    sym_init_snapshot_init(snap, table->states.len);

    for (size_t i = 0; i < table->states.len; ++i)
        snap->data[i] = table->states.data[i].init;
}

void sym_table_init_adapt(sym_table_t *table, sym_init_snapshot_t *snap)
{
    for (size_t i = 0; i < snap->n; ++i)
        table->states.data[i].init = snap->data[i];
}

void sym_table_init_join(sym_table_t *table, sym_init_snapshot_t *snap)
{
    for (size_t i = 0; i < snap->n; ++i)
    {
        sym_state_t *state = &table->states.data[i];
        state->init =
            snap->data[i] == state->init ? snap->data[i] : INIT_PARTIAL;
    }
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

bool sym_table_sym_init(sym_table_t *table, sym_id_t id, sym_state_init_t init)
{
    sym_state_t *state = sym_table_get_mut_state(table, id);
    return state != NULL ? (state->init = init, true) : false;
}

#include "semantic/symbol.h"
#include "core/collection/hash_map.h"
#include "utils/guard.h"

define_vec(sym_t);
define_vec(sym_id_t);
define_hm(string_slice_t, sym_id_t);

void sym_table_new(sym_table_t *table)
{
    vec_new(sym_t)(&table->symbols, NULL, 8);
}

void sym_table_free(sym_table_t *table) { vec_free(sym_t)(&table->symbols); }

sym_cr_t sym_table_create(sym_table_t *table)
{
    sym_id_t id = table->symbols.len;
    return (sym_cr_t){
        .sym = vec_expand(sym_t)(&table->symbols),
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

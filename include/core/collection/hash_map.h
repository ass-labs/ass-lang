#ifndef __CORE_COLLECTION_HASH_MAP_H__
#define __CORE_COLLECTION_HASH_MAP_H__

#include "utils/general.h"

#define REHASH_THRESHOLD 0.75

/* K and V are pasted into identifiers, so they must be single-token type
 * names. Use a typedef first for pointer or multi-word types. */
#define hm_kv(K, V) concat(concat(K, _), V)
#define hm_entry(K, V) concat(hm_kv(K, V), _hm_entry_t)
#define hash_map(K, V) concat(hm_kv(K, V), _hm_t)

#define hm_new(K, V) concat(hm_kv(K, V), _hm_new)
#define decl_hm_new(K, V)                                                      \
    void hm_new(K, V)(hash_map(K, V) * hm, size_t (*key_hash)(K const *),      \
                      bool (*key_eq)(K const *, K const *),                    \
                      void (*key_destr)(K *), void (*val_destr)(V *))
#define def_hm_new(K, V)                                                       \
    decl_hm_new(K, V)                                                          \
    {                                                                          \
        assert(key_hash != NULL, "missing required key hasher");               \
        assert(key_eq != NULL, "missing required key comparator");             \
                                                                               \
        hm_entry(K, V) **temp = calloc(8, sizeof(hm_entry(K, V) *));           \
        if (temp == NULL)                                                      \
            panic("failed to allocate hash map buffer");                       \
                                                                               \
        hm->cap = 8, hm->len = 0;                                              \
        hm->entries = temp;                                                    \
        hm->key_hash = key_hash;                                               \
        hm->key_eq = key_eq;                                                   \
        hm->key_destr = key_destr;                                             \
        hm->val_destr = val_destr;                                             \
    }

#define hm_free(K, V) concat(hm_kv(K, V), _hm_free)
#define decl_hm_free(K, V) void hm_free(K, V)(hash_map(K, V) * hm)
#define def_hm_free(K, V)                                                      \
    decl_hm_free(K, V)                                                         \
    {                                                                          \
        for (size_t i = 0; i < hm->cap; ++i)                                   \
        {                                                                      \
            hm_entry(K, V) *curr = hm->entries[i];                             \
            while (curr != NULL)                                               \
            {                                                                  \
                hm_entry(K, V) *next = curr->next;                             \
                                                                               \
                if (hm->key_destr)                                             \
                    hm->key_destr(&curr->key);                                 \
                                                                               \
                if (hm->val_destr)                                             \
                    hm->val_destr(&curr->val);                                 \
                                                                               \
                free(curr);                                                    \
                curr = next;                                                   \
            }                                                                  \
        }                                                                      \
                                                                               \
        free(hm->entries);                                                     \
    }

#define hm_load_factor(K, V) concat(hm_kv(K, V), _hm_load_factor)
#define decl_hm_load_factor(K, V)                                              \
    double hm_load_factor(K, V)(hash_map(K, V) const *hm)
#define def_hm_load_factor(K, V)                                               \
    decl_hm_load_factor(K, V) { return (double)hm->len / hm->cap; }

#define hm_hash_key(K, V) concat(hm_kv(K, V), _hm_hash_key)
#define decl_hm_hash_key(K, V)                                                 \
    size_t hm_hash_key(K, V)(hash_map(K, V) const *hm, K const *key)
#define def_hm_hash_key(K, V)                                                  \
    decl_hm_hash_key(K, V) { return hm->key_hash(key) % hm->cap; }

#define hm_rehash(K, V) concat(hm_kv(K, V), _hm_rehash)
#define decl_hm_rehash(K, V) void hm_rehash(K, V)(hash_map(K, V) * hm)
#define def_hm_rehash(K, V)                                                    \
    decl_hm_rehash(K, V)                                                       \
    {                                                                          \
        if (hm_load_factor(K, V)(hm) < REHASH_THRESHOLD)                       \
            return;                                                            \
                                                                               \
        size_t old_cap = hm->cap, new_cap = hm->cap * 2;                       \
                                                                               \
        hm_entry(K, V) **temp = calloc(new_cap, sizeof(hm_entry(K, V) *));     \
        if (temp == NULL)                                                      \
            panic("failed to allocate hash map entry buffer");                 \
                                                                               \
        /* hm_hash_key reads hm->cap, so update it before re-bucketing */      \
        hm->cap = new_cap;                                                     \
                                                                               \
        for (size_t i = 0; i < old_cap; ++i)                                   \
        {                                                                      \
            hm_entry(K, V) *curr = hm->entries[i];                             \
            while (curr != NULL)                                               \
            {                                                                  \
                hm_entry(K, V) *next = curr->next;                             \
                                                                               \
                size_t hash = hm_hash_key(K, V)(hm, &curr->key);               \
                curr->next = temp[hash];                                       \
                temp[hash] = curr;                                             \
                                                                               \
                curr = next;                                                   \
            }                                                                  \
        }                                                                      \
                                                                               \
        free(hm->entries);                                                     \
        hm->entries = temp;                                                    \
    }

#define hm_insert(K, V) concat(hm_kv(K, V), _hm_insert)
#define decl_hm_insert(K, V)                                                   \
    V *hm_insert(K, V)(hash_map(K, V) * hm, K key, V val)
#define def_hm_insert(K, V)                                                    \
    decl_hm_insert(K, V)                                                       \
    {                                                                          \
        /* existing key: replace the contents in place */                      \
        size_t hash = hm_hash_key(K, V)(hm, &key);                             \
        for (hm_entry(K, V) *curr = hm->entries[hash]; curr != NULL;           \
             curr = curr->next)                                                \
        {                                                                      \
            if (hm->key_eq(&curr->key, &key))                                  \
            {                                                                  \
                if (hm->key_destr)                                             \
                    hm->key_destr(&curr->key);                                 \
                if (hm->val_destr)                                             \
                    hm->val_destr(&curr->val);                                 \
                                                                               \
                curr->key = key;                                               \
                curr->val = val;                                               \
                                                                               \
                return &curr->val;                                             \
            }                                                                  \
        }                                                                      \
                                                                               \
        /* new key: grow first if needed, then recompute the bucket */         \
        hm_rehash(K, V)(hm);                                                   \
        hash = hm_hash_key(K, V)(hm, &key);                                    \
                                                                               \
        hm_entry(K, V) *node = malloc(sizeof(hm_entry(K, V)));                 \
        if (node == NULL)                                                      \
            panic("failed to allocate hash map entry");                        \
                                                                               \
        node->key = key;                                                       \
        node->val = val;                                                       \
        node->next = hm->entries[hash];                                        \
        hm->entries[hash] = node;                                              \
        ++hm->len;                                                             \
                                                                               \
        return &node->val;                                                     \
    }

#define hm_get(K, V) concat(hm_kv(K, V), _hm_get)
#define decl_hm_get(K, V)                                                      \
    V const *hm_get(K, V)(hash_map(K, V) const *hm, K const *key)
#define def_hm_get(K, V)                                                       \
    decl_hm_get(K, V)                                                          \
    {                                                                          \
        size_t hash = hm_hash_key(K, V)(hm, key);                              \
        hm_entry(K, V) const *curr = hm->entries[hash];                        \
                                                                               \
        while (curr != NULL && !hm->key_eq(&curr->key, key))                   \
            curr = curr->next;                                                 \
                                                                               \
        return curr == NULL ? NULL : &curr->val;                               \
    }

#define hm_get_mut(K, V) concat(hm_kv(K, V), _hm_get_mut)
#define decl_hm_get_mut(K, V)                                                  \
    V *hm_get_mut(K, V)(hash_map(K, V) * hm, K const *key)
#define def_hm_get_mut(K, V)                                                   \
    decl_hm_get_mut(K, V) { return (V *)hm_get(K, V)(hm, key); }

#define declare_hm(K, V)                                                       \
    typedef struct hm_entry(K, V)                                              \
    {                                                                          \
        V val;                                                                 \
        K key;                                                                 \
        struct hm_entry(K, V) * next;                                          \
    } hm_entry(K, V);                                                          \
    typedef struct                                                             \
    {                                                                          \
        hm_entry(K, V) * *entries;                                             \
        size_t cap, len;                                                       \
        size_t (*key_hash)(K const *);                                         \
        bool (*key_eq)(K const *, K const *);                                  \
        void (*key_destr)(K *);                                                \
        void (*val_destr)(V *);                                                \
    } hash_map(K, V);                                                          \
    decl_hm_new(K, V);                                                         \
    decl_hm_free(K, V);                                                        \
    decl_hm_load_factor(K, V);                                                 \
    decl_hm_hash_key(K, V);                                                    \
    decl_hm_rehash(K, V);                                                      \
    decl_hm_insert(K, V);                                                      \
    decl_hm_get(K, V);                                                         \
    decl_hm_get_mut(K, V);

/* No ';' after the def_* entries: function bodies don't need one, and a
 * stray ';' at file scope warns under -pedantic. */
#define define_hm(K, V)                                                        \
    def_hm_new(K, V) def_hm_free(K, V) def_hm_load_factor(K, V)                \
        def_hm_hash_key(K, V) def_hm_rehash(K, V) def_hm_insert(K, V)          \
            def_hm_get(K, V) def_hm_get_mut(K, V)

#define hasher(T) T##_hasher
#define hasher_decl(T) size_t hasher(T)(T const *val)

#define eq(T) T##_eq
#define eq_decl(T) bool eq(T)(T const *a, T const *b)

#define hm_iter(K, V, entry, hm, block)                                        \
    for (size_t i = 0; i < (hm).cap; ++i)                                      \
    {                                                                          \
        hm_entry(K, V) *entry = (hm).entries[i];                               \
        if (entry == NULL)                                                     \
            continue;                                                          \
                                                                               \
        while (entry != NULL)                                                  \
        {                                                                      \
            block entry = entry->next;                                         \
        }                                                                      \
    }

#endif

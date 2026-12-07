#ifndef __SEMANTIC_ANALYZER_H__
#define __SEMANTIC_ANALYZER_H__

#include <stdbool.h>
#include <stdint.h>

#include "ast/program.h"
#include "core/collection/vec.h"
#include "diag/diag.h"
#include "semantic/scope.h"
#include "semantic/symbol.h"
#include "semantic/ty.h"

/// A declared variable, alive while its scope is being analyzed.
typedef struct
{
    /// The name token at the declaration.
    token_t name;
    ty_t ty;
    /// Nesting depth of the declaring scope, 0 for the program.
    uint32_t depth;

    /// Holds a value on every path reaching the current point.
    bool def_init;
    /// Holds a value on at least one path reaching the current point.
    bool maybe_init;

    /// Its value is read somewhere.
    bool read;
    /// It is assigned (`=`, `+=`, `read(...)`) after its declaration.
    bool assigned;
    /// A use before initialization was reported, so it isn't reported again.
    bool uninit_reported;
} symbol_t;

declare_vec(symbol_t);

typedef struct
{
    ty_ctx_t tctx;

    /// Scope context: the context of the scopes where the scopes
    /// and the scope stack of the program are stored.
    scope_ctx_t sctx;

    /// Symbol table: the unified storage for all symbols
    /// created in the program.
    sym_table_t sym_table;

    diag_ctx_t *dctx;

    // uint32_t depth;
    /// While positive, diagnostics are not reported (used for the first pass
    /// over loop bodies).
    uint32_t silent;
} sema_t;

void sema_new(sema_t *sema, diag_ctx_t *dctx);
void sema_free(sema_t *sema);

bool sema_is_compatible(sema_t *sema, ty_id_t expected, ty_id_t received);
/// Similar to `sema_is_compatible`, however, rather than returning a
/// boolean result after the compatibility check, it creates a
/// diagnostic--specifically--a type error, stating incompatibility.
diag_t *sema_ty_check(sema_t *sema, ty_inst_t expected, ty_inst_t received);

/// Result of resolving an assignable place such as `x` or `xs[i][j]`.
typedef struct
{
    /// Type of the value stored in the place (the error type if unresolved).
    ty_id_t ty_id;
    /// The variable the place is rooted at, `NULL` if it didn't resolve.
    sym_id_t const *root;
    /// `x` itself, as opposed to an element `xs[i]` of it. Assigning a whole
    /// variable initializes it; assigning one element doesn't, and needs the
    /// array to already exist.
    bool whole;
} place_res_t;

place_res_t sema_resolve_place(sema_t *sema, expr_t const *expr);

sym_id_t const *sema_resolve_ident(sema_t *sema, token_t const *ident);

/// Checks `program` and prints its errors and warnings to stderr, sorted by
/// position. Returns `false` if there were errors (warnings don't count).
///
/// Checks:
/// - types of expressions, assignments, conditions and declarations
/// - undeclared variables and redefinitions in the same scope
/// - variables shadowing a variable of an enclosing scope (warning)
/// - unused variables, and variables assigned but never read (warnings)
/// - variables read before being initialized: an error when no path
///   initializes them, a warning when only some paths do
bool sema_analyze(sema_t *sema, program_node_t const *program);

#define sema_scope_enter(stmts)                                                \
    scope_enter(sema->sctx, {                                                  \
        for (size_t i = 0; i < stmts.len; ++i)                                 \
            check_stmt(sema, &stmts.data[i]);                                  \
                                                                               \
        scope_t const *scope = scope_ctx_top(&sema->sctx);                     \
        hm_iter(string_slice_t, sym_id_t, entry, scope->syms, {                \
            sym_state_t const *state =                                         \
                vec_get(sym_state_t)(&sema->sym_table.states, entry->val);     \
            if (state == NULL)                                                 \
                continue;                                                      \
                                                                               \
            sym_t const *sym =                                                 \
                vec_get(sym_t)(&sema->sym_table.symbols, entry->val);          \
            if (sym == NULL)                                                   \
                continue;                                                      \
                                                                               \
            if (!state->used)                                                  \
                diag_ctx_add(sema->dctx, DIAG_WARNING, sym->name.span,         \
                             "unused variable `" slice_fmt "`",                \
                             use(sym->name.lexeme));                           \
        })                                                                     \
    });

#endif

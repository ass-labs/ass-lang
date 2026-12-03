#ifndef __DIAG_REPORTER_H__
#define __DIAG_REPORTER_H__

#include "diag/diag.h"
#include "program/program.h"

typedef struct
{
    diag_ctx_t const *dctx;
    program_t *program;
} cli_reporter_t;

void cli_reporter_new(cli_reporter_t *reporter, diag_ctx_t const *dctx,
                      program_t *program);
void cli_reporter_report(cli_reporter_t *reporter);

#endif

#include <math.h>

#include "collection/vec.h"
#include "diag/reporter.h"
#include "string/string.h"
#include "utils/drop.h"
#include "utils/file.h"
#include "utils/text.h"

void cli_reporter_new(cli_reporter_t *reporter, diag_ctx_t const *dctx,
                      program_t *program)
{
    reporter->dctx = dctx;
    reporter->program = program;
}

static char const *color_of_sev(diag_severity_t sev)
{
    switch (sev)
    {
        case DIAG_WARNING:
            return YELLOW;
        case DIAG_ERROR:
            return RED;
        default:
            return CYAN;
    }
}

static char const *color_of_detail(diag_detail_kind_t kind)
{
    switch (kind)
    {
        case DIAG_DET_NOTE:
            return rgb_fg("1", "125;125;200");
        case DIAG_DET_HELP:
            return rgb_fg("1", "75;125;125");
        default:
            return CYAN;
    }
}

static void highlight_message(string_t *new_msg, char const *color,
                              string_slice_t message)
{
    bool colored = false;
    string_init_wcap(new_msg, 8);

    for (size_t i = 0; i < message.n; ++i)
    {
        char c = message.data[i];

        if (c == '`')
        {
            colored = !colored;
            if (!colored)
                string_push_lit(new_msg, RESET);
        }

        vec_push(char)(new_msg, c);

        if (c == '`' && colored)
            string_push_lit(new_msg, color);
    }

    new_msg->data[new_msg->len] = '\0';
}

void snippet_print_with(vec(string_slice_t) * lines, pos_range_t range,
                        char const *color)
{
    slice(string_slice_t) snippet = view(string_slice_t)(
        lines, range.from.row - 1, (range.to.row - range.from.row) + 1);

    uint32_t digit_n = (uint32_t)log10(range.to.row) + 1;
    drop(string_free) string_t pointer;

    for (size_t i = 0; i < snippet.n; ++i)
    {
        uint32_t line_no = range.from.row + i,
                 c_digit_n = (uint32_t)log10(line_no) + 1;

        string_slice_t s = snippet.data[i];
        println(" %s%*s%u%s  %s|%s  %.*s", CYAN, digit_n - c_digit_n, "",
                line_no, RESET, rgb_fg("", "75;75;75"), RESET, (int)s.n,
                s.data);

        string_repeat(&pointer, '^',
                      (i == snippet.n - 1 ? range.to.col : s.n) -
                          (i == 0 ? range.from.col : 0));

        println(" %*s  %s|%s  %*s%s%s%s", digit_n, "", rgb_fg("", "75;75;75"),
                RESET, i == 0 ? range.from.col - 1 : 0, "", color, pointer.data,
                RESET);
    }
}

void snippet_print(string_t *src, span_t span, char const *color)
{
    drop(vec_free(string_slice_t)) vec(string_slice_t) lines;
    string_slice_lines(to_slice(src), &lines);
    pos_range_t range = span_to_pos_range_with(span, &lines);

    snippet_print_with(&lines, range, color);
}

void cli_reporter_report(cli_reporter_t *reporter)
{
    drop(string_free) string_t cwd;
    string_init_wcap(&cwd, reporter->dctx->file_path.n);

    vec_for_each(diag_t, diag, reporter->dctx->list, {
        if (cwd.len == 0 && GETCWD(cwd.data, cwd.cap) == NULL)
            panic("failed to retrieve the current working directory.");

        drop(string_free) string_t sliced;
        path_slice_common(&sliced, reporter->dctx->file_path, to_slice(&cwd));

        char const *color = color_of_sev(diag->severity);

        drop(string_free) string_t highlighted;
        highlight_message(&highlighted, color, to_slice(&diag->message));

        drop(vec_free(string_slice_t)) vec(string_slice_t) lines;
        string_slice_lines(to_slice(&reporter->program->src), &lines);
        pos_range_t range = span_to_pos_range_with(diag->span, &lines);

        println("%s: %s%s\n%s ==> %s:%u:%u:%s",
                diag->severity == DIAG_ERROR ? RED "error" RESET
                                             : YELLOW "warning" RESET,
                highlighted.data, RESET, rgb_fg("", "75;75;75"), sliced.data,
                range.from.row, range.from.col, RESET);

        snippet_print_with(&lines, range, color);

        vec_for_each(diag_detail_t, det, diag->details, {
            char const *det_color = color_of_detail(det->kind);
            drop(string_free) string_t h_det_msg;
            highlight_message(&h_det_msg, det_color, to_slice(&det->message));

            pos_range_t det_range = span_to_pos_range_with(det->span, &lines);

            println("%s == %s:%s %s", det_color,
                    det->kind == DIAG_DET_NOTE ? "note" : "help", RESET,
                    h_det_msg.data, RESET);

            if (!span_eq(diag->span, det->span))
            {
                println("%s => %s:%u:%u%s", rgb_fg("", "75;75;75"), sliced.data,
                        det_range.from.row, det_range.from.col, RESET);
                snippet_print_with(&lines, det_range, det_color);
            }
        });

        // TODO: print subdiagnostics

        println("");
    });
}

#include <string.h>

#include "syntax/parse_tree.h"

define_vec(pt_node_ptr_t);

static void pt_node_destr(pt_node_ptr_t *node)
{
    if (!is_terminal((*node)->sym))
        vec_free(pt_node_ptr_t)(&(*node)->children);
    free(*node);
}

void parse_tree_init(parse_tree_t *tree)
{
    vec_new(pt_node_ptr_t)(&tree->nodes, pt_node_destr, 64);
    tree->root = NULL;
}

void parse_tree_free(parse_tree_t *tree)
{
    vec_free(pt_node_ptr_t)(&tree->nodes);
}

static pt_node_t *pt_alloc(parse_tree_t *tree)
{
    pt_node_t *node = malloc(sizeof(pt_node_t));
    if (node == NULL)
        panic("failed to allocate parse tree node");

    vec_push(pt_node_ptr_t)(&tree->nodes, node);
    return node;
}

pt_node_t *pt_new_leaf(parse_tree_t *tree, token_t const *tok)
{
    pt_node_t *node = pt_alloc(tree);
    node->sym = (gsym_t)tok->kind, node->tok = tok;

    return node;
}

pt_node_t *pt_new_node(parse_tree_t *tree, gsym_t nt)
{
    pt_node_t *node = pt_alloc(tree);
    node->sym = nt, node->tok = NULL;
    vec_new(pt_node_ptr_t)(&node->children, NULL, 4);

    return node;
}

void pt_add_child(pt_node_t *parent, pt_node_t *child)
{
    if (!is_hidden(child->sym))
    {
        vec_push(pt_node_ptr_t)(&parent->children, child);
        return;
    }

    // The children of a hidden node were already spliced when they were added.
    for (size_t i = 0; i < child->children.len; ++i)
        vec_push(pt_node_ptr_t)(&parent->children, child->children.data[i]);
}

bool pt_equal(pt_node_t const *a, pt_node_t const *b)
{
    if (a->sym != b->sym)
        return false;

    if (is_terminal(a->sym))
        return a->tok == b->tok;

    if (a->children.len != b->children.len)
        return false;

    for (size_t i = 0; i < a->children.len; ++i)
        if (!pt_equal(a->children.data[i], b->children.data[i]))
            return false;

    return true;
}

static void write_sentential_form(FILE *out, vec(pt_node_ptr_t) const *form)
{
    if (form->len == 0)
        fputs("ε", out);

    for (size_t i = 0; i < form->len; ++i)
    {
        pt_node_t const *node = form->data[i];
        if (i > 0)
            fputc(' ', out);

        if (is_terminal(node->sym))
            fwrite(node->tok->lexeme.data, 1, node->tok->lexeme.n, out);
        else
            fputs(gsym_name(node->sym).data, out);
    }

    fputc('\n', out);
}

/// Index of the leftmost (or rightmost) nonterminal of `form`, or `form->len`
/// if it only has terminals left.
static size_t find_nonterminal(vec(pt_node_ptr_t) const *form, bool rightmost)
{
    for (size_t k = 0; k < form->len; ++k)
    {
        size_t i = rightmost ? form->len - 1 - k : k;
        if (!is_terminal(form->data[i]->sym))
            return i;
    }

    return form->len;
}

void pt_write_derivation(FILE *out, pt_node_t const *root, bool rightmost)
{
    vec(pt_node_ptr_t) form, next;
    vec_new(pt_node_ptr_t)(&form, NULL, 16);
    vec_new(pt_node_ptr_t)(&next, NULL, 16);

    vec_push(pt_node_ptr_t)(&form, (pt_node_t *)root);

    string_slice_t root_name = gsym_name(root->sym);
    size_t indent = root_name.n;
    fputs(root_name.data, out);

    size_t idx;
    for (bool first = true;
         (idx = find_nonterminal(&form, rightmost)) < form.len; first = false)
    {
        // next = form[..idx] + children + form[idx + 1..]
        next.len = 0;
        pt_node_t const *expanded = form.data[idx];
        for (size_t i = 0; i < form.len; ++i)
        {
            if (i != idx)
            {
                vec_push(pt_node_ptr_t)(&next, form.data[i]);
                continue;
            }

            for (size_t j = 0; j < expanded->children.len; ++j)
                vec_push(pt_node_ptr_t)(&next, expanded->children.data[j]);
        }

        vec(pt_node_ptr_t) tmp = form;
        form = next, next = tmp;

        // Continuation lines align their `=>` under the first one.
        if (!first)
            fprintf(out, "%*s", (int)indent, "");
        fputs(" => ", out);
        write_sentential_form(out, &form);
    }

    vec_free(pt_node_ptr_t)(&form);
    vec_free(pt_node_ptr_t)(&next);
}

/* ---- Tree printing helpers ----------------------------------------------- */

enum
{
    GAP = 2
};

static char const EMPTY_TEXT[] = "(empty)";

/* Token lexemes are slices, so they are not null-terminated. */
static string_slice_t node_label(pt_node_t const *n)
{
    return n->tok ? n->tok->lexeme : gsym_name(n->sym);
}

/* Leaves never initialise `children`, so it must not be read for them. */
static size_t child_count(pt_node_t const *n)
{
    return n->tok ? 0 : n->children.len;
}

/* A nonterminal without children was derived from the empty string. */
static bool is_empty_nt(pt_node_t const *n)
{
    return !n->tok && n->children.len == 0;
}

/* ---- Horizontal: root on the left, grows to the right -------------------- */

typedef struct guide_t
{
    struct guide_t const *up;
    bool more; /* this ancestor has siblings still to print */
} guide_t;

static void write_guides(FILE *out, guide_t const *g)
{
    if (!g)
        return;
    write_guides(out, g->up);
    fputs(g->more ? "│   " : "    ", out);
}

static void write_horizontal(FILE *out, pt_node_t const *n, guide_t const *up)
{
    string_slice_t label = node_label(n);
    fwrite(label.data, 1, label.n, out);
    fputc('\n', out);

    if (is_empty_nt(n))
    {
        write_guides(out, up);
        fprintf(out, "└── %s\n", EMPTY_TEXT);
        return;
    }

    size_t count = child_count(n);
    for (size_t i = 0; i < count; ++i)
    {
        guide_t g = {up, i + 1 < count};
        write_guides(out, up);
        fputs(g.more ? "├── " : "└── ", out);
        write_horizontal(out, n->children.data[i], &g);
    }
}

void pt_write_horizontal(FILE *out, pt_node_t const *root)
{
    if (root)
        write_horizontal(out, root, NULL);
}

/* ---- Vertical: root at the top, grows downwards -------------------------- */

/* The directions in which a connector cell reaches its neighbours. */
enum
{
    UP = 1,
    DOWN = 2,
    LEFT = 4,
    RIGHT = 8
};

static char const *const LINE_GLYPHS[16] = {
    [0] = " ",
    [UP] = "│",
    [DOWN] = "│",
    [UP | DOWN] = "│",
    [LEFT] = "─",
    [UP | LEFT] = "┘",
    [DOWN | LEFT] = "┐",
    [UP | DOWN | LEFT] = "┤",
    [RIGHT] = "─",
    [UP | RIGHT] = "└",
    [DOWN | RIGHT] = "┌",
    [UP | DOWN | RIGHT] = "├",
    [LEFT | RIGHT] = "─",
    [UP | LEFT | RIGHT] = "┴",
    [DOWN | LEFT | RIGHT] = "┬",
    [UP | DOWN | LEFT | RIGHT] = "┼",
};

/* One screen column: either a UTF-8 character of a label or a connector. */
typedef struct
{
    char const *text;
    size_t len;
    unsigned lines;
} cell_t;

typedef struct
{
    cell_t *cells;
    size_t width, height;
} canvas_t;

static cell_t *cell_at(canvas_t *c, size_t x, size_t y)
{
    return &c->cells[y * c->width + x];
}

/* Bytes in the UTF-8 character starting at `s`, at most `left`. */
static size_t utf8_len(char const *s, size_t left)
{
    size_t len = 1;
    while (len < left && ((unsigned char)s[len] & 0xC0) == 0x80)
        ++len;
    return len;
}

/* Screen columns taken by a string, counting one per code point. */
static size_t columns(char const *s, size_t n)
{
    size_t count = 0;
    for (size_t i = 0; i < n; i += utf8_len(s + i, n - i))
        ++count;
    return count;
}

static void put_text(canvas_t *c, size_t x, size_t y, char const *s, size_t n)
{
    for (size_t i = 0, len; i < n; i += len, ++x)
    {
        len = utf8_len(s + i, n - i);
        cell_at(c, x, y)->text = s + i;
        cell_at(c, x, y)->len = len;
    }
}

static size_t max_sz(size_t a, size_t b) { return a > b ? a : b; }

/* Columns needed by the subtree, and the number of levels in it. */
static size_t measure(pt_node_t const *n, size_t *levels)
{
    string_slice_t label = node_label(n);
    size_t below = 0, deepest = 0;

    if (is_empty_nt(n))
    {
        below = strlen(EMPTY_TEXT);
        deepest = 1;
    }
    for (size_t i = 0; i < child_count(n); ++i)
    {
        size_t lv = 0;
        below += measure(n->children.data[i], &lv) + (i ? GAP : 0);
        deepest = max_sz(deepest, lv);
    }
    *levels = deepest + 1;
    return max_sz(columns(label.data, label.n), below);
}

/* Draws the subtree with its left edge at `x`. Returns the column where the
 * parent's connector should attach. */
static size_t draw(canvas_t *c, pt_node_t const *n, size_t x, size_t y)
{
    string_slice_t label = node_label(n);
    size_t own = columns(label.data, label.n);
    size_t levels;
    size_t width = measure(n, &levels);
    size_t count = child_count(n);
    size_t mid = x + width / 2;

    if (is_empty_nt(n))
    {
        size_t len = strlen(EMPTY_TEXT);
        put_text(c, mid - len / 2, y + 3, EMPTY_TEXT, len);
        cell_at(c, mid, y + 1)->lines = UP | DOWN;
        cell_at(c, mid, y + 2)->lines = UP | DOWN;
    }
    else if (count)
    {
        size_t below = 0, lv;
        for (size_t i = 0; i < count; ++i)
            below += measure(n->children.data[i], &lv) + (i ? GAP : 0);

        size_t cx = x + (width - below) / 2;
        size_t first = 0, last = 0;
        for (size_t i = 0; i < count; ++i)
        {
            size_t child_mid = draw(c, n->children.data[i], cx, y + 3);
            if (i == 0)
                first = child_mid;
            else
                for (size_t col = last; col < child_mid; ++col)
                {
                    cell_at(c, col, y + 2)->lines |= RIGHT;
                    cell_at(c, col + 1, y + 2)->lines |= LEFT;
                }
            cell_at(c, child_mid, y + 2)->lines |= DOWN;
            last = child_mid;
            cx += measure(n->children.data[i], &lv) + GAP;
        }
        mid = first + (last - first) / 2;

        cell_at(c, mid, y + 1)->lines = UP | DOWN;
        cell_at(c, mid, y + 2)->lines |= UP;
    }

    /* centre the label on the connector, staying inside this subtree */
    size_t start = mid >= x + own / 2 ? mid - own / 2 : x;
    if (start + own > x + width)
        start = x + width - own;
    put_text(c, start, y, label.data, label.n);

    return count || is_empty_nt(n) ? mid : start + own / 2;
}

void pt_write_vertical(FILE *out, pt_node_t const *root)
{
    if (!root)
        return;

    size_t levels;
    canvas_t c;
    c.width = measure(root, &levels);
    c.height = 3 * levels - 2;
    c.cells = calloc(c.width * c.height, sizeof(cell_t));
    if (!c.cells)
    {
        fputs("parse tree too large to draw\n", out);
        return;
    }
    draw(&c, root, 0, 0);

    for (size_t y = 0; y < c.height; ++y)
    {
        size_t end = c.width;
        while (end && !cell_at(&c, end - 1, y)->text && !cell_at(&c, end - 1, y)->lines)
            --end;

        for (size_t x = 0; x < end; ++x)
        {
            cell_t const *cell = cell_at(&c, x, y);
            if (cell->text)
                fwrite(cell->text, 1, cell->len, out);
            else
                fputs(LINE_GLYPHS[cell->lines], out);
        }
        fputc('\n', out);
    }

    free(c.cells);
}

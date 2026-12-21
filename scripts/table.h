/*
 * table.h - tiny header-only pretty-table library for C99.
 *
 * Usage:
 *
 *     #include "table.h"
 *
 *     table_t *t = table_new(2);              // 2 columns
 *     table_set_separators(t, "|", "_");      // NULL = no separator
 *     TABLE_ADD_ROW(t, "Name", "Age");        // first row acts as header
 *     TABLE_ADD_ROW(t, "Alice", "30");
 *     table_print(t, stdout);
 *     table_free(t);
 *
 * Notes:
 *   - Separators are strings ("|", not '|'), so "│", "─" or " :: " work too.
 *   - All strings are copied; you may reuse your buffers after each call.
 *   - Width = number of UTF-8 code points, not counting ANSI color codes.
 *     Wide characters (CJK, emoji) and combining marks will misalign.
 *   - Control characters such as '\n' and '\t' are stored as spaces.
 */
#ifndef TABLE_H
#define TABLE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- types */

typedef enum {
    TABLE_LEFT = 0,   /* default */
    TABLE_RIGHT,
    TABLE_CENTER
} table_align_t;

typedef struct {
    size_t ncols;          /* fixed at creation                        */
    size_t nrows;          /* rows stored so far                       */
    size_t cap;            /* rows allocated                           */
    char **cells;          /* row-major: cells[row * ncols + col]      */
    size_t *widths;        /* widest cell seen in each column          */
    table_align_t *aligns; /* per-column alignment                     */
    char *col_sep;         /* between columns, NULL = none             */
    char *row_sep;         /* pattern for line between rows, NULL = none */
} table_t;

/*
 * Convenience macro: TABLE_ADD_ROW(t, "a", "b", "c");
 * Returns 0 on success, -1 on error (including wrong number of cells).
 */
#define TABLE_ADD_ROW(t, ...)                                              \
    table_add_row_n((t), (const char *const[]){__VA_ARGS__},               \
                    sizeof((const char *const[]){__VA_ARGS__}) /           \
                        sizeof(const char *))

/* ----------------------------------------------------- internal helpers */

/* Byte length of the UTF-8 code point starting at s (s must not be empty). */
static inline size_t table__cp_len(const char *s)
{
    size_t n = 1;
    while (((unsigned char)s[n] & 0xC0) == 0x80) /* continuation bytes */
        n++;
    return n;
}

/* Number of visible code points in s (ANSI "ESC [ ... m" codes take none). */
static inline size_t table__width(const char *s)
{
    size_t w = 0;
    while (*s) {
        if (s[0] == '\x1b' && s[1] == '[') {
            s += 2;
            while (*s && *s != 'm')
                s++;
            if (*s)
                s++;
        } else {
            s += table__cp_len(s);
            w++;
        }
    }
    return w;
}

/* strdup() is not part of C99, so we provide our own. */
static inline char *table__dup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = (char *)malloc(n);
    if (d)
        memcpy(d, s, n);
    return d;
}

/* Write ch to out n times. */
static inline void table__repeat(FILE *out, char ch, size_t n)
{
    while (n--)
        fputc(ch, out);
}

/* Fill `width` columns by cycling through the code points of `pat`. */
static inline void table__fill(FILE *out, const char *pat, size_t width)
{
    const char *p = pat;
    while (width--) {
        size_t n = table__cp_len(p);
        fwrite(p, 1, n, out);
        p += n;
        if (!*p)
            p = pat;
    }
}

/* ----------------------------------------------------------- public API */

/* Free the table and everything it owns. Safe to call with NULL. */
static inline void table_free(table_t *t)
{
    if (!t)
        return;
    for (size_t i = 0; i < t->nrows * t->ncols; i++)
        free(t->cells[i]);
    free(t->cells);
    free(t->widths);
    free(t->aligns);
    free(t->col_sep);
    free(t->row_sep);
    free(t);
}

/* Create a table with `ncols` columns. Returns NULL on failure. */
static inline table_t *table_new(size_t ncols)
{
    if (ncols == 0)
        return NULL;

    table_t *t = (table_t *)calloc(1, sizeof *t);
    if (!t)
        return NULL;

    t->ncols = ncols;
    t->widths = (size_t *)calloc(ncols, sizeof *t->widths);
    t->aligns = (table_align_t *)calloc(ncols, sizeof *t->aligns);
    if (!t->widths || !t->aligns) {
        table_free(t);
        return NULL;
    }
    return t;
}

/*
 * Set the column and row separators.
 *   col: printed between adjacent columns, e.g. "|"
 *   row: repeated to draw a line between adjacent rows, e.g. "_"
 * Pass NULL (or "") for no separator.
 * Returns 0 on success, -1 on error (old separators are then kept).
 */
static inline int table_set_separators(table_t *t, const char *col,
                                       const char *row)
{
    if (!t)
        return -1;

    char *c = NULL, *r = NULL;
    if (col && *col && !(c = table__dup(col)))
        return -1;
    if (row && *row && !(r = table__dup(row))) {
        free(c);
        return -1;
    }

    free(t->col_sep);
    free(t->row_sep);
    t->col_sep = c;
    t->row_sep = r;
    return 0;
}

/* Set the alignment of column `col` (0-based). */
static inline int table_set_align(table_t *t, size_t col, table_align_t align)
{
    if (!t || col >= t->ncols)
        return -1;
    t->aligns[col] = align;
    return 0;
}

/*
 * Append a row of `n` cells; n must equal the column count.
 * A NULL cell is treated as empty.
 * Returns 0 on success, -1 on error (the table is left unchanged).
 */
static inline int table_add_row_n(table_t *t, const char *const *cells,
                                  size_t n)
{
    if (!t || !cells || n != t->ncols)
        return -1;

    /* Grow the cell array when full. */
    if (t->nrows == t->cap) {
        size_t cap = t->cap ? t->cap * 2 : 8;
        if (cap > SIZE_MAX / sizeof(char *) / t->ncols)
            return -1;
        char **p = (char **)realloc(t->cells, cap * t->ncols * sizeof *p);
        if (!p)
            return -1;
        t->cells = p;
        t->cap = cap;
    }

    char **row = t->cells + t->nrows * t->ncols;

    /* Copy every cell first, so a failure can be rolled back. */
    for (size_t i = 0; i < n; i++) {
        row[i] = table__dup(cells[i] ? cells[i] : "");
        if (!row[i]) {
            while (i--)
                free(row[i]);
            return -1;
        }
        for (char *p = row[i]; *p; p++)
            if (((unsigned char)*p < 32 && *p != '\x1b') || *p == 127)
                *p = ' ';
    }

    /* Update column widths. */
    for (size_t i = 0; i < n; i++) {
        size_t w = table__width(row[i]);
        if (w > t->widths[i])
            t->widths[i] = w;
    }

    t->nrows++;
    return 0;
}

/* Print the table to `out` (e.g. stdout). */
static inline void table_print(const table_t *t, FILE *out)
{
    if (!t || !out)
        return;

    for (size_t r = 0; r < t->nrows; r++) {
        /* Line between this row and the previous one. */
        if (r > 0 && t->row_sep) {
            for (size_t c = 0; c < t->ncols; c++) {
                if (c > 0 && t->col_sep)
                    fputs(t->col_sep, out); /* keeps vertical lines unbroken */
                table__fill(out, t->row_sep, t->widths[c] + 2);
            }
            fputc('\n', out);
        }

        /* The row itself: 1 space of padding on each side of a cell. */
        for (size_t c = 0; c < t->ncols; c++) {
            const char *s = t->cells[r * t->ncols + c];
            size_t pad = t->widths[c] - table__width(s);
            size_t left = 0;

            if (t->aligns[c] == TABLE_RIGHT)
                left = pad;
            else if (t->aligns[c] == TABLE_CENTER)
                left = pad / 2;

            if (c > 0 && t->col_sep)
                fputs(t->col_sep, out);

            table__repeat(out, ' ', left + 1);
            fputs(s, out);
            table__repeat(out, ' ', pad - left + 1);
        }
        fputc('\n', out);
    }
}

/* "+-----+----+" line used by table_print_boxed(). */
static inline void table__border(const table_t *t, FILE *out)
{
    for (size_t c = 0; c < t->ncols; c++) {
        fputc('+', out);
        table__repeat(out, '-', t->widths[c] + 2);
    }
    fputs("+\n", out);
}

/*
 * Print with an outer border and a line under the first (header) row.
 * Ignores the separators set by table_set_separators().
 */
static inline void table_print_boxed(const table_t *t, FILE *out)
{
    if (!t || !out)
        return;

    table__border(t, out);
    for (size_t r = 0; r < t->nrows; r++) {
        for (size_t c = 0; c < t->ncols; c++) {
            const char *s = t->cells[r * t->ncols + c];
            size_t pad = t->widths[c] - table__width(s);
            size_t left = t->aligns[c] == TABLE_RIGHT    ? pad
                          : t->aligns[c] == TABLE_CENTER ? pad / 2
                                                         : 0;
            fputc('|', out);
            table__repeat(out, ' ', left + 1);
            fputs(s, out);
            table__repeat(out, ' ', pad - left + 1);
        }
        fputs("|\n", out);
        if (r == 0)
            table__border(t, out);
    }
    if (t->nrows > 1)
        table__border(t, out);
}

#endif /* TABLE_H */

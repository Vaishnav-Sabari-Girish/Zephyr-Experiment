// fs.h - v2.0.0 - D-like std.file / std.path for C99 on POSIX (Linux, BSD, macOS)
//
// # STB-style Single Header Library
//
// Including fs.h gives you declarations only. In exactly ONE .c file do:
//
// ```c
// #define FS_IMPLEMENTATION
// #include "fs.h"      // include it BEFORE any system header in that file
// ```
//
// # D -> C
//
//   std.file.dirEntries   -> fs_dir_entries() + fs_foreach()
//   std.file.SpanMode     -> Fs_Span_Mode
//   std.file.isDir        -> fs_is_dir()
//   std.file.exists       -> fs_exists()
//   std.file.symlink      -> fs_symlink()
//   std.file.mkdir        -> fs_mkdir()
//   (no D equivalent)     -> fs_touch()
//   std.file.remove       -> fs_remove()
//   std.file.rmdirRecurse -> fs_remove_all()
//   std.file.readText     -> fs_read_text()
//   std.file.write        -> fs_write_text() / fs_write_file()
//   std.file.append       -> fs_append_text()
//   std.string.splitLines -> fs_split_lines() / fs_read_lines()
//   std.path.buildPath    -> fs_build_path()
//   std.path.baseName     -> fs_base_name()
//   std.path.dirName      -> fs_dir_name()
//   std.path.absolutePath -> fs_absolute_path()
//
// # Errors and memory
//
// C has no exceptions: functions return false or NULL and set errno.
// Every returned char* is heap allocated; release it with free().
//
// # Memory safety
//
// Checked by Safe C: safecc -fsafe-c-bounds=proven. The annotations expand to
// nothing for other compilers. The only unchecked code is the block of POSIX
// calls marked __unsafe at the top of the implementation.
#ifndef FS_H_
#define FS_H_

#if defined(FS_IMPLEMENTATION) && !defined(_XOPEN_SOURCE)
    #define _XOPEN_SOURCE 700 // lstat() and symlink() under -std=c99
#endif

#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>

// safecc defines the annotations itself; everything else sees plain C/C++.
#ifndef __SAFEC_H
    #ifndef __counted_by
        #define __counted_by(n)
    #endif
    #ifndef __sized_by
        #define __sized_by(n)
    #endif
    #ifndef __null_terminated
        #define __null_terminated
    #endif
    #ifndef __single
        #define __single
    #endif
    #ifndef _Owned
        #define _Owned
    #endif
    #ifndef _Noescape
        #define _Noescape
    #endif
    #ifndef _Empties
        #define _Empties
    #endif
    #ifndef _Pre
        #define _Pre(x)
    #endif
    #ifndef _Take
        #define _Take(lv) __extension__({                                  \
            __typeof__(lv) *fs__p = &(lv); __typeof__(lv) fs__v = *fs__p;  \
            *fs__p = 0; fs__v; })
    #endif
    #ifndef _Set
        #define _Set(ptr, count, new_ptr, new_count) \
            ((ptr) = (new_ptr), (count) = (new_count))
    #endif
    #ifndef __unsafe // safec++ predefines it
        #define __unsafe
    #endif
#endif

// "May be NULL". Only Safe C reads it, so other compilers never see _Nullable.
#ifdef __SAFEC_H
    #define FS_OPT _Nullable
#else
    #define FS_OPT
#endif

// Custom allocators are gone: the checker has to know who frees what.
#if defined(FS_MALLOC) || defined(FS_FREE)
    #error "fs.h 2.0 always uses malloc() and free()"
#endif
#define FS_FREE free

#ifndef FSDEF
    #ifdef __cplusplus
        #define FSDEF extern "C"
    #else
        #define FSDEF extern
    #endif
#endif

// A heap string that its holder must free(). NULL means failure.
#define FS_STRING char *_Owned FS_OPT __null_terminated

// Same meaning as D's SpanMode.
typedef enum {
    FS_SHALLOW, // only the direct children
    FS_DEPTH,   // recursive, a directory's content comes BEFORE the directory
    FS_BREADTH, // recursive, a directory comes BEFORE its content
                // (like D, this is pre-order, not a true breadth-first walk)
} Fs_Span_Mode;

typedef struct {
    FS_STRING path;  // the root you passed joined with the entry's location
    bool  is_dir;    // follows symlinks, like D's DirEntry.isDir
    bool  is_symlink;
} Fs_Entry;

// Zero-initialized is a valid empty list: Fs_Entries entries = {0};
typedef struct {
    Fs_Entry *_Owned FS_OPT *_Owned FS_OPT __counted_by(capacity) items;
    size_t    count;
    size_t    capacity;
} Fs_Entries;

// Entry i, or NULL if there is no such entry. Valid until the list changes.
static inline Fs_Entry *FS_OPT fs_entry_at(Fs_Entries *list, size_t i)
{
    if (!list->items || i >= list->count || i >= list->capacity) return NULL;
    return list->items[i];
}

// Iterate the entries. e->path is never NULL for an entry in a list, but the
// type allows it, so test it once before use:
//     fs_foreach(e, &entries) if (e->path) puts(e->path);
// break and continue work as usual.
#define fs_foreach(it, list)                                                  \
    for (size_t it##_i = 0, it##_next = 1;                                    \
         it##_next && it##_i < (list)->count; ++it##_i)                       \
        for (Fs_Entry *__single FS_OPT it =                                \
                 (it##_next = 0, fs_entry_at((list), it##_i));                \
             !it##_next && it; it##_next = 1)

// Collect the content of `path` (not including `path` itself) into `out`,
// replacing nothing: entries are appended. "." and ".." are skipped, hidden
// files are included, the order is whatever the OS returns.
//
// follow_symlink: descend into symlinked directories (D's default is true).
// Cycles are detected and not entered. Pass false if you are going to delete!
//
// On failure returns false, sets errno and frees `out`.
FSDEF bool fs_dir_entries(const char *path, Fs_Span_Mode mode,
                          bool follow_symlink, Fs_Entries *out);
// Free the list and reset it to empty.
FSDEF void fs_entries_free(Fs_Entries *_Empties list);

// Both follow symlinks. Unlike D, fs_is_dir() returns false for missing paths.
FSDEF bool fs_exists(const char *path);
FSDEF bool fs_is_dir(const char *path);

// Create ONE directory, like D's mkdir(). The permissions are 0777 minus your
// umask (normally 0755). Fails with errno EEXIST if the path already exists
// and ENOENT if the parent directory does not exist.
FSDEF bool fs_mkdir(const char *path);
// Like the `touch` command: create an empty file if `path` does not exist,
// otherwise set its modification time to now. File content is never changed.
FSDEF bool fs_touch(const char *path);

// Create a symbolic link at `link` pointing to `target`.
FSDEF bool fs_symlink(const char *target, const char *link);
// Delete a file or a symlink (never its target). Not for directories.
FSDEF bool fs_remove(const char *path);
// Delete an EMPTY directory.
FSDEF bool fs_rmdir(const char *path);
// Delete a file, a symlink or a whole directory tree, like D's rmdirRecurse
// (and `rm -rf`, except that a missing path is an error: errno is ENOENT).
// Symlinks are deleted, never followed, so their targets stay untouched.
// Returns false with errno set at the first failure, which can leave a
// partly deleted tree.
FSDEF bool fs_remove_all(const char *path);

// fs_build_path("a", "b/", "c") => "a/b/c"
// An absolute segment discards everything before it, like D. 1 to 8 parts;
// under Safe C a ninth is a compile error.
#define fs_build_path(...) \
    FS__PAD(FS__COUNT(__VA_ARGS__), __VA_ARGS__, "","","","","","","")
#define FS__PAD(n,a,b,c,d,e,f,g,h,...) fs_build_path8(n,a,b,c,d,e,f,g,h)
#define FS__COUNT(...) \
    FS__NTH(__VA_ARGS__,16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0)
#define FS__NTH(a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p,count,...) count
FSDEF FS_STRING fs_build_path8(size_t count, const char *a, const char *b,
    const char *c, const char *d, const char *e, const char *f,
    const char *g, const char *h) _Pre(count <= 8);

// "a/b.txt" => "b.txt",  "a/b/" => "b",  "/" => "/"
FSDEF FS_STRING fs_base_name(const char *path);
// "a/b.txt" => "a",  "b.txt" => ".",  "/b" => "/"
FSDEF FS_STRING fs_dir_name(const char *path);
// Prefix the current directory if relative. Does not resolve "..", "." or
// symlinks. An empty path is an error (EINVAL).
FSDEF FS_STRING fs_absolute_path(const char *path);

// Read a whole TEXT file into a new string. If size is not NULL it receives the
// length. A file containing NUL bytes is not text: errno is EILSEQ.
FSDEF FS_STRING fs_read_text(const char *path, size_t *FS_OPT size);

// Any file, NUL bytes included. Zero-initialize, then release with
// fs_data_free(). data holds size bytes and is not NUL-terminated.
typedef struct {
    unsigned char *_Owned FS_OPT __counted_by(capacity) data;
    size_t size;
    size_t capacity;
} Fs_Data;

FSDEF bool fs_read_file(const char *path, Fs_Data *out);
FSDEF void fs_data_free(Fs_Data *_Empties d);

// Create or truncate `path` and write to it. Return false and set errno on failure.
FSDEF bool fs_write_file(const char *path,
                         const void *FS_OPT __sized_by(size) data, size_t size);
FSDEF bool fs_write_text(const char *path, const char *text);
// Same, but add to the end of the file (created if missing).
FSDEF bool fs_append_text(const char *path, const char *text);

// Text split into lines, like D's splitLines(): "\n", "\r\n" and "\r" end a line,
// the terminators are removed and one trailing terminator does not create an
// extra empty line.
//     Fs_Lines lines = {0};
//     if (fs_read_lines("a.txt", &lines)) {
//         for (size_t i = 0; i < lines.count; ++i) puts(fs_line(&lines, i));
//     }
//     fs_lines_free(&lines);  // on every path: Safe C requires it even on failure
// The same goes for fs_entries_free() and fs_data_free().
typedef struct {
    FS_STRING *_Owned FS_OPT __counted_by(capacity) items;
    size_t count;
    size_t capacity;
} Fs_Lines;

// Line i, or "" if there is no such line. Valid until `lines` changes.
FSDEF const char *fs_line(const Fs_Lines *lines, size_t i);
// Replace the content of `out`. On failure returns false and sets errno.
FSDEF bool fs_split_lines(const char *text, Fs_Lines *out);
// fs_read_text() + fs_split_lines()
FSDEF bool fs_read_lines(const char *path, Fs_Lines *out);
FSDEF void fs_lines_free(Fs_Lines *_Empties lines);

#endif // FS_H_

#if defined(FS_IMPLEMENTATION) && !defined(FS_IMPLEMENTATION_DONE_)
#define FS_IMPLEMENTATION_DONE_

#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

// Names starting with fs__ are private.

// ---- The only unchecked code --------------------------------------------
// Safe C has no contract for these three POSIX calls, so each is trusted here.
// Arguments are terminated strings or a fixed-size struct.
static int fs__lstat(const char *p _Noescape, struct stat *st)
{ int r; __unsafe { r = lstat(p, st); } return r; }

__unsafe static int fs__touch_times(const char *p _Noescape)
{
    struct timespec now[2] = { {0, UTIME_NOW}, {0, UTIME_NOW} };
    return utimensat(AT_FDCWD, p, now, 0);
}

__unsafe static int fs__symlink(const char *t _Noescape, const char *l _Noescape)
{ return symlink(t, l); }
// -------------------------------------------------------------------------

#define FS__MAX (SIZE_MAX / 1024) // keeps the size arithmetic from overflowing

// Copy at most the first n characters of s into a new string.
static FS_STRING fs__dupn(const char *s, size_t n)
{
    if (n >= INT_MAX) { errno = ENOMEM; return NULL; }
    size_t cap = n + 1;
    char *_Owned FS_OPT tmp = (char*)malloc(cap);
    if (!tmp) return NULL;
    snprintf(tmp, cap, "%s", s); // truncates to n characters
    FS_STRING d = strndup(tmp, cap);
    free(tmp);
    return d;
}

static void fs__entry_free(Fs_Entry *_Owned FS_OPT e)
{
    if (!e) return;
    free(_Take(e->path));
    free(e);
}

// Append an entry, growing the array. Always takes ownership of path.
static bool fs__push(Fs_Entries *l, char *_Owned __null_terminated path,
                     bool is_dir, bool is_symlink)
{
    if (l->count >= l->capacity) {
        if (l->capacity > FS__MAX) { free(path); errno = ENOMEM; return false; }
        size_t cap = l->capacity*2 + 32;
        Fs_Entry *_Owned FS_OPT *_Owned FS_OPT bigger =
            (Fs_Entry**)calloc(cap, sizeof(Fs_Entry *));
        if (!bigger) { free(path); return false; }
        for (size_t i = 0; l->items && i < l->capacity && i < cap; ++i)
            bigger[i] = _Take(l->items[i]);
        size_t used = l->count;
        fs_entries_free(l);      // the entries were moved out: frees the array
        _Set(l->items, l->capacity, bigger, cap);
        l->count = used;
    }
    Fs_Entry *_Owned FS_OPT e = (Fs_Entry*)calloc(1, sizeof(Fs_Entry));
    if (!e) { free(path); return false; }
    e->path = path;
    e->is_dir = is_dir;
    e->is_symlink = is_symlink;
    size_t n = l->count;
    if (!l->items || n >= l->capacity) { fs__entry_free(e); errno = ENOMEM; return false; }
    Fs_Entry *_Owned FS_OPT old = _Take(l->items[n]); // always NULL here
    l->items[n] = e;
    l->count = n + 1;
    fs__entry_free(old);
    return true;
}

FSDEF void fs_entries_free(Fs_Entries *_Empties list)
{
    for (size_t i = 0; list->items && i < list->capacity; ++i)
        fs__entry_free(_Take(list->items[i]));
    free(_Take(list->items));
    _Set(list->items, list->capacity, NULL, 0);
    list->count = 0;
}

// The directories we are currently inside, used to detect symlink cycles.
typedef struct { dev_t dev; ino_t ino; } Fs__Id;
typedef struct {
    Fs__Id *_Owned FS_OPT __counted_by(capacity) items;
    size_t count;
    size_t capacity;
} Fs__Stack;

static bool fs__enter(Fs__Stack *s, dev_t dev, ino_t ino)
{
    if (s->count >= s->capacity) {
        if (s->capacity > FS__MAX) { errno = ENOMEM; return false; }
        size_t cap = s->capacity*2 + 32;
        Fs__Id *_Owned FS_OPT bigger = (Fs__Id*)calloc(cap, sizeof(Fs__Id));
        if (!bigger) return false;
        for (size_t i = 0; s->items && i < s->capacity && i < cap; ++i)
            bigger[i] = s->items[i];
        free(_Take(s->items));
        _Set(s->items, s->capacity, bigger, cap);
    }
    size_t n = s->count;
    if (!s->items || n >= s->capacity) { errno = ENOMEM; return false; }
    Fs__Id *__single slot = &s->items[n];
    slot->dev = dev;
    slot->ino = ino;
    s->count = n + 1;
    return true;
}

static bool fs__inside(const Fs__Stack *s, dev_t dev, ino_t ino)
{
    for (size_t i = 0; s->items && i < s->count && i < s->capacity; ++i)
        if (s->items[i].dev == dev && s->items[i].ino == ino) return true;
    return false;
}

static void fs__stack_free(Fs__Stack *_Empties s)
{
    free(_Take(s->items));
    _Set(s->items, s->capacity, NULL, 0);
    s->count = 0;
}

static bool fs__walk(const char *dir, Fs_Span_Mode mode, bool follow,
                     Fs__Stack *up, Fs_Entries *out)
{
    struct stat st;
    if (stat(dir, &st) != 0) return false;
    if (fs__inside(up, st.st_dev, st.st_ino)) return true; // cycle
    dev_t dev = st.st_dev;
    ino_t ino = st.st_ino;

    // Read the whole directory and close it before recursing, so that deep
    // trees do not run out of file descriptors.
    DIR *_Owned FS_OPT d = opendir(dir);
    if (!d) return false;

    Fs_Entries children = {0};
    bool ok = true;
    int saved = 0;
    while (ok) {
        errno = 0;
        struct dirent *FS_OPT de = readdir(d);
        if (!de) { ok = errno == 0; saved = errno; break; }
        FS_STRING name = strndup(de->d_name, sizeof de->d_name);
        if (!name) { saved = errno; ok = false; break; }
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) { free(name); continue; }
        FS_STRING path = fs_build_path(dir, name);
        free(name);
        if (!path || fs__lstat(path, &st) != 0) {
            saved = errno; ok = false;
            free(path);
        } else {
            bool link = S_ISLNK(st.st_mode);
            bool is_dir = link ? fs_is_dir(path) : S_ISDIR(st.st_mode);
            ok = fs__push(&children, path, is_dir, link);
            if (!ok) saved = errno;
        }
    }
    closedir(d);

    if (ok && !fs__enter(up, dev, ino)) { saved = errno; ok = false; }
    bool entered = ok;

    for (size_t i = 0; ok && i < children.count; ++i) {
        Fs_Entry *__single FS_OPT child = fs_entry_at(&children, i);
        if (!child) break;
        bool is_dir = child->is_dir;
        bool is_symlink = child->is_symlink;
        bool descend = mode != FS_SHALLOW && is_dir && (follow || !is_symlink);
        FS_STRING path = _Take(child->path);
        if (!path) continue;

        if (descend && mode == FS_DEPTH) ok = fs__walk(path, mode, follow, up, out);
        FS_STRING again = NULL;
        if (ok && descend && mode == FS_BREADTH) {
            again = strdup(path);
            ok = again != NULL;
        }
        if (ok) ok = fs__push(out, path, is_dir, is_symlink);
        else free(path);
        if (ok && again) ok = fs__walk(again, mode, follow, up, out);
        if (!ok) saved = errno;
        free(again);
    }

    if (entered && up->count > 0) up->count--;
    fs_entries_free(&children);
    if (!ok) errno = saved;
    return ok;
}

FSDEF bool fs_dir_entries(const char *path, Fs_Span_Mode mode,
                          bool follow_symlink, Fs_Entries *out)
{
    Fs__Stack up = {0};
    bool ok = fs__walk(path, mode, follow_symlink, &up, out);
    int saved = errno;
    fs__stack_free(&up);
    if (!ok) {
        fs_entries_free(out);
        errno = saved;
    }
    return ok;
}

FSDEF bool fs_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

FSDEF bool fs_is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

FSDEF bool fs_mkdir(const char *path) { return mkdir(path, 0777) == 0; }

FSDEF bool fs_touch(const char *path)
{
    // Existing path (file or directory): only update the times
    if (fs__touch_times(path) == 0) return true;
    if (errno != ENOENT) return false;
    // O_EXCL: if somebody created it meanwhile, fail instead of truncating
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    return fd >= 0 && close(fd) == 0;
}

FSDEF bool fs_symlink(const char *target, const char *link) { return fs__symlink(target, link) == 0; }
FSDEF bool fs_remove(const char *path) { return unlink(path) == 0; }
FSDEF bool fs_rmdir(const char *path)  { return rmdir(path) == 0; }

FSDEF bool fs_remove_all(const char *path)
{
    struct stat st;
    if (fs__lstat(path, &st) != 0) return false;
    if (!S_ISDIR(st.st_mode)) return unlink(path) == 0;   // file or symlink

    // FS_DEPTH lists a directory's content before the directory itself,
    // so walking the list in order always deletes children first.
    Fs_Entries entries = {0};
    if (!fs_dir_entries(path, FS_DEPTH, false, &entries)) {
        int err = errno;
        fs_entries_free(&entries);
        errno = err;
        return false;
    }

    bool ok = true;
    int saved = 0;
    fs_foreach(e, &entries) {
        if (!e->path) continue;
        ok = (e->is_dir && !e->is_symlink) ? rmdir(e->path) == 0
                                           : unlink(e->path) == 0;
        if (!ok) { saved = errno; break; }
    }

    fs_entries_free(&entries);
    if (!ok) { errno = saved; return false; }
    return rmdir(path) == 0;
}

// Return path + part, freeing path. NULL in means NULL out.
static FS_STRING fs__join(char *_Owned FS_OPT __null_terminated path, const char *part)
{
    if (!path || !*part) return path;

    size_t len = strlen(path), n = strlen(part);
    if (len > FS__MAX || n > FS__MAX) { free(path); errno = ENOMEM; return NULL; }

    bool slash = false;                              // does path end in '/'?
    for (const char *__null_terminated p = path; *p; ++p) slash = *p == '/';

    size_t cap = len + n + 2;
    char *_Owned FS_OPT joined = (char*)malloc(cap);
    if (!joined) { free(path); return NULL; }
    if (*part == '/' || len == 0) snprintf(joined, cap, "%s", part); // restart
    else if (slash) snprintf(joined, cap, "%s%s", path, part);
    else snprintf(joined, cap, "%s/%s", path, part);
    free(path);
    FS_STRING result = strndup(joined, cap);
    free(joined);
    return result;
}

FSDEF FS_STRING fs_build_path8(size_t count, const char *a, const char *b,
    const char *c, const char *d, const char *e, const char *f,
    const char *g, const char *h) _Pre(count <= 8)
{
    if (count > 8) { errno = E2BIG; return NULL; }  // for other compilers
    FS_STRING out = strdup("");
    out = fs__join(out, a);
    out = fs__join(out, b);
    out = fs__join(out, c);
    out = fs__join(out, d);
    out = fs__join(out, e);
    out = fs__join(out, f);
    out = fs__join(out, g);
    return fs__join(out, h);
}

// Where the last component starts and ends (trailing slashes ignored), and
// where the component before it ends. All zero if there is no component.
static void fs__last(const char *path, size_t *start, size_t *end, size_t *before)
{
    // Locals, so no store inside the loop can be mistaken for a write to path
    size_t i = 0, from = 0, to = 0, prev = 0;
    bool in_name = false;
    for (const char *__null_terminated p = path; *p; ++p) {
        if (*p == '/') {
            in_name = false;
        } else {
            if (!in_name) { prev = to; from = i; in_name = true; }
            to = i + 1;
        }
        ++i;
    }
    *start = from; *end = to; *before = prev;
}

FSDEF FS_STRING fs_base_name(const char *path)
{
    size_t start, end, before;
    fs__last(path, &start, &end, &before);
    if (end == 0) {
        if (*path) return strdup("/");
        return strdup("");
    }

    const char *__null_terminated p = path;
    size_t i = 0;
    while (i < start && *p) { ++p; ++i; }
    return fs__dupn(p, end - start);
}

FSDEF FS_STRING fs_dir_name(const char *path)
{
    size_t start, end, before;
    fs__last(path, &start, &end, &before);
    if (end == 0) {
        if (*path) return strdup("/");
        return strdup(".");
    }
    if (start == 0) return strdup(".");
    if (before == 0) return strdup("/");
    return fs__dupn(path, before);
}

FSDEF FS_STRING fs_absolute_path(const char *path)
{
    if (!*path) { errno = EINVAL; return NULL; }
    if (*path == '/') return strdup(path);

    for (size_t size = 256; size <= FS__MAX; size *= 2) {
        char *_Owned FS_OPT buf = (char*)calloc(size, 1);
        if (!buf) return NULL;
        if (getcwd(buf, size)) {
            FS_STRING cwd = strndup(buf, size);
            free(buf);
            if (!cwd) return NULL;
            FS_STRING result = fs_build_path(cwd, path);
            free(cwd);
            return result;
        }
        int saved = errno;
        free(buf);
        errno = saved;
        if (saved != ERANGE) return NULL;
    }
    errno = ENAMETOOLONG;
    return NULL;
}

FSDEF void fs_data_free(Fs_Data *_Empties d)
{
    free(_Take(d->data));
    _Set(d->data, d->capacity, NULL, 0);
    d->size = 0;
}

// Make room for at least `need` bytes.
static bool fs__reserve(Fs_Data *d, size_t need)
{
    if (need <= d->capacity) return true;
    if (need > FS__MAX) { errno = ENOMEM; return false; }
    size_t cap = need*2;
    unsigned char *_Owned FS_OPT bigger = (unsigned char*)calloc(cap, 1);
    if (!bigger) return false;
    if (d->data && d->size <= d->capacity && d->size <= cap)
        memcpy(bigger, d->data, d->size);
    free(_Take(d->data));
    _Set(d->data, d->capacity, bigger, cap);
    return true;
}

FSDEF bool fs_read_file(const char *path, Fs_Data *out)
{
    fs_data_free(out);
    FILE *_Owned FS_OPT f = fopen(path, "rb");
    if (!f) return false;

    // Read in chunks so pipes and /proc files, whose size is unknown, work too
    bool ok = true;
    int saved = 0;
    for (;;) {
        unsigned char chunk[4096];
        size_t n = fread(chunk, 1, sizeof chunk, f);
        if (n > sizeof chunk) n = 0;
        if (n > 0) {
            if (out->size > FS__MAX || !fs__reserve(out, out->size + n)) {
                ok = false; saved = ENOMEM; break;
            }
            if (!out->data || out->size > out->capacity || n > out->capacity - out->size) {
                ok = false; saved = ENOMEM; break;
            }
            memcpy(out->data + out->size, chunk, n);
            out->size += n;
        }
        if (n < sizeof chunk) break;                  // end of file or error
    }
    if (ok && ferror(f)) { ok = false; saved = errno; }
    fclose(f);
    if (!ok) { fs_data_free(out); errno = saved; }
    return ok;
}

// Terminate the bytes in place and copy them into a string.
static FS_STRING fs__to_string(Fs_Data *d)
{
    size_t len = d->size;
    if (len >= FS__MAX || !fs__reserve(d, len + 1)) return NULL;
    if (!d->data || len >= d->capacity) return NULL;
    d->data[len] = '\0';
    size_t n = len + 1;
    if (n > d->capacity) return NULL;
    return strndup((const char *)d->data, n);
}

FSDEF FS_STRING fs_read_text(const char *path, size_t *FS_OPT size)
{
    Fs_Data d = {0};
    if (!fs_read_file(path, &d)) {
        int err = errno;
        fs_data_free(&d);
        errno = err;
        return NULL;
    }

    size_t len = d.size;
    FS_STRING text = fs__to_string(&d);
    fs_data_free(&d);
    if (text && strlen(text) != len) {                // embedded NUL byte
        free(text);
        errno = EILSEQ;
        return NULL;
    }
    if (text && size) *size = len;
    return text;
}

FSDEF bool fs_write_file(const char *path,
                         const void *FS_OPT __sized_by(size) data, size_t size)
{
    FILE *_Owned FS_OPT f = fopen(path, "wb");
    if (!f) return false;
    bool ok = !size || (data && fwrite(data, 1, size, f) == size);
    int saved = errno;
    if (fclose(f) != 0) { ok = false; saved = errno; }
    if (!ok) errno = saved;
    return ok;
}

static bool fs__puts(const char *path, const char *mode, const char *text)
{
    FILE *_Owned FS_OPT f = fopen(path, mode);
    if (!f) return false;
    bool ok = fputs(text, f) >= 0;
    int saved = errno;
    if (fclose(f) != 0) { ok = false; saved = errno; }
    if (!ok) errno = saved;
    return ok;
}

FSDEF bool fs_write_text(const char *path, const char *text)  { return fs__puts(path, "wb", text); }
FSDEF bool fs_append_text(const char *path, const char *text) { return fs__puts(path, "ab", text); }

FSDEF void fs_lines_free(Fs_Lines *_Empties lines)
{
    for (size_t i = 0; lines->items && i < lines->capacity; ++i)
        free(_Take(lines->items[i]));
    free(_Take(lines->items));
    _Set(lines->items, lines->capacity, NULL, 0);
    lines->count = 0;
}

FSDEF const char *fs_line(const Fs_Lines *lines, size_t i)
{
    if (!lines->items || i >= lines->count || i >= lines->capacity) return "";
    const char *__null_terminated FS_OPT s = lines->items[i];
    return s ? s : "";
}

FSDEF bool fs_split_lines(const char *text, Fs_Lines *out)
{
    fs_lines_free(out);

    size_t count = 0;
    char last = '\n';
    for (const char *__null_terminated p = text; *p; ++p) {
        if (*p == '\n' || (*p == '\r')) ++count;
        if (*p == '\n' && last == '\r') --count;      // "\r\n" is one terminator
        last = *p;
    }
    if (last != '\n' && last != '\r') ++count;        // last line has no terminator
    if (count == 0) return true;
    if (count > FS__MAX) { errno = ENOMEM; return false; }

    FS_STRING *_Owned FS_OPT items = (FS_STRING*)calloc(count, sizeof(FS_STRING));
    if (!items) return false;
    _Set(out->items, out->capacity, items, count);

    const char *__null_terminated start = text;
    while (*start && out->count < count) {
        size_t len = 0;
        const char *__null_terminated p = start;
        while (*p && *p != '\n' && *p != '\r') { ++p; ++len; }

        FS_STRING line = fs__dupn(start, len);
        if (!line || !out->items || out->count >= out->capacity) {
            free(line);
            fs_lines_free(out);
            errno = ENOMEM;
            return false;
        }
        free(_Take(out->items[out->count]));
        out->items[out->count] = line;
        out->count++;

        if (*p == '\r') { ++p; if (*p == '\n') ++p; }
        else if (*p == '\n') ++p;
        start = p;
    }
    return true;
}

FSDEF bool fs_read_lines(const char *path, Fs_Lines *out)
{
    FS_STRING text = fs_read_text(path, NULL);
    if (!text) return false;
    bool ok = fs_split_lines(text, out);
    int saved = errno;
    free(text);
    errno = saved;
    return ok;
}

#endif // FS_IMPLEMENTATION

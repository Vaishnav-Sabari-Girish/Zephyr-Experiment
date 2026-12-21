// fs.h - v1.0.0 - D-like std.file / std.path for C99 on POSIX (Linux, BSD, macOS)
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
//   std.file.remove       -> fs_remove()
//   std.path.buildPath    -> fs_build_path()
//   std.path.baseName     -> fs_base_name()
//   std.path.dirName      -> fs_dir_name()
//   std.path.absolutePath -> fs_absolute_path()
//
// # Errors and memory
//
// C has no exceptions: functions return false or NULL and set errno.
// Every returned char* is heap allocated; release it with FS_FREE() (free).
#ifndef FS_H_
#define FS_H_

#if defined(FS_IMPLEMENTATION) && !defined(_XOPEN_SOURCE)
    #define _XOPEN_SOURCE 700 // lstat() and symlink() under -std=c99
#endif

#include <stddef.h>
#include <stdbool.h>

#ifndef FSDEF
    #ifdef __cplusplus
        #define FSDEF extern "C"
    #else
        #define FSDEF extern
    #endif
#endif

#if !defined(FS_FREE) && !defined(FS_MALLOC)
    #include <stdlib.h>
    #define FS_FREE   free
    #define FS_MALLOC malloc
#elif !defined(FS_FREE) || !defined(FS_MALLOC)
    #error "Both FS_FREE and FS_MALLOC must be defined together"
#endif

// Same meaning as D's SpanMode.
typedef enum {
    FS_SHALLOW, // only the direct children
    FS_DEPTH,   // recursive, a directory's content comes BEFORE the directory
    FS_BREADTH, // recursive, a directory comes BEFORE its content
                // (like D, this is pre-order, not a true breadth-first walk)
} Fs_Span_Mode;

typedef struct {
    char *path;      // the root you passed joined with the entry's location
    bool  is_dir;    // follows symlinks, like D's DirEntry.isDir
    bool  is_symlink;
} Fs_Entry;

// Zero-initialized is a valid empty list: Fs_Entries entries = {0};
typedef struct {
    Fs_Entry *items;
    size_t    count;
    size_t    capacity;
} Fs_Entries;

// Iterate the entries:
//     fs_foreach(e, &entries) puts(e->path);
#define fs_foreach(it, list)                                  \
    for (Fs_Entry *it = (list)->items;                        \
         (list)->count && it < (list)->items + (list)->count; \
         ++it)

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
FSDEF void fs_entries_free(Fs_Entries *list);

// Both follow symlinks. Unlike D, fs_is_dir() returns false for missing paths.
FSDEF bool fs_exists(const char *path);
FSDEF bool fs_is_dir(const char *path);

// Create a symbolic link at `link` pointing to `target`.
FSDEF bool fs_symlink(const char *target, const char *link);
// Delete a file or a symlink (never its target). Not for directories.
FSDEF bool fs_remove(const char *path);
// Delete an EMPTY directory.
FSDEF bool fs_rmdir(const char *path);

// fs_build_path("a", "b/", "c") => "a/b/c"
// An absolute segment discards everything before it, like D.
#define fs_build_path(...)                                \
    fs_build_path_n((const char *const[]){__VA_ARGS__},   \
        sizeof((const char *const[]){__VA_ARGS__}) / sizeof(const char *))
FSDEF char *fs_build_path_n(const char *const *parts, size_t count);

// "a/b.txt" => "b.txt",  "a/b/" => "b",  "/" => "/"
FSDEF char *fs_base_name(const char *path);
// "a/b.txt" => "a",  "b.txt" => ".",  "/b" => "/"
FSDEF char *fs_dir_name(const char *path);
// Prefix the current directory if relative. Does not resolve "..", "." or
// symlinks. An empty path is an error (EINVAL).
FSDEF char *fs_absolute_path(const char *path);

#endif // FS_H_

#if defined(FS_IMPLEMENTATION) && !defined(FS_IMPLEMENTATION_DONE_)
#define FS_IMPLEMENTATION_DONE_

#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

// Names starting with fs__ are private.

// Copy the first n bytes of s into a new NUL-terminated string.
static char *fs__dup(const char *s, size_t n)
{
    char *d = (char*)FS_MALLOC(n + 1);
    if (!d) { errno = ENOMEM; return NULL; }
    memcpy(d, s, n);
    d[n] = '\0';
    return d;
}

// Append an entry, growing the array. Takes ownership of e.path on success.
static bool fs__push(Fs_Entries *l, Fs_Entry e)
{
    if (l->count == l->capacity) {
        size_t cap = l->capacity ? l->capacity*2 : 32;
        Fs_Entry *items = (Fs_Entry*)FS_MALLOC(cap*sizeof(*items));
        if (!items) { errno = ENOMEM; return false; }
        if (l->count) memcpy(items, l->items, l->count*sizeof(*items));
        FS_FREE(l->items);
        l->items = items;
        l->capacity = cap;
    }
    l->items[l->count++] = e;
    return true;
}

FSDEF void fs_entries_free(Fs_Entries *list)
{
    for (size_t i = 0; i < list->count; ++i) FS_FREE(list->items[i].path);
    FS_FREE(list->items);
    list->items = NULL;
    list->count = list->capacity = 0;
}

// Chain of directories we are currently inside, used to detect symlink cycles.
typedef struct Fs__Parent {
    dev_t dev;
    ino_t ino;
    const struct Fs__Parent *up;
} Fs__Parent;

static bool fs__walk(const char *dir, Fs_Span_Mode mode, bool follow,
                     const Fs__Parent *up, Fs_Entries *out)
{
    struct stat st;
    if (stat(dir, &st) != 0) return false;
    for (const Fs__Parent *p = up; p; p = p->up)
        if (p->dev == st.st_dev && p->ino == st.st_ino) return true; // cycle
    Fs__Parent self = { st.st_dev, st.st_ino, up };

    // Read the whole directory and close it before recursing, so that deep
    // trees do not run out of file descriptors.
    DIR *d = opendir(dir);
    if (!d) return false;

    Fs_Entries children = {0};
    bool ok = true;
    for (;;) {
        errno = 0;
        struct dirent *de = readdir(d);
        if (!de) { ok = errno == 0; break; }
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;

        Fs_Entry e = {0};
        e.path = fs_build_path(dir, de->d_name);
        if (!e.path || lstat(e.path, &st) != 0) { ok = false; }
        else {
            e.is_symlink = S_ISLNK(st.st_mode);
            e.is_dir = e.is_symlink ? fs_is_dir(e.path) : S_ISDIR(st.st_mode);
            ok = fs__push(&children, e);
        }
        if (!ok) { FS_FREE(e.path); break; }
    }
    int saved = errno;
    closedir(d);
    errno = saved;

    for (size_t i = 0; ok && i < children.count; ++i) {
        Fs_Entry e = children.items[i];
        bool descend = mode != FS_SHALLOW && e.is_dir && (follow || !e.is_symlink);

        if (descend && mode == FS_DEPTH)   ok = fs__walk(e.path, mode, follow, &self, out);
        if (ok && (ok = fs__push(out, e))) children.items[i].path = NULL; // moved
        if (ok && descend && mode == FS_BREADTH)
            ok = fs__walk(e.path, mode, follow, &self, out);
    }

    saved = errno;
    fs_entries_free(&children);
    errno = saved;
    return ok;
}

FSDEF bool fs_dir_entries(const char *path, Fs_Span_Mode mode,
                          bool follow_symlink, Fs_Entries *out)
{
    if (fs__walk(path, mode, follow_symlink, NULL, out)) return true;
    int saved = errno;
    fs_entries_free(out);
    errno = saved;
    return false;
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

FSDEF bool fs_symlink(const char *target, const char *link)
{
    return symlink(target, link) == 0;
}

FSDEF bool fs_remove(const char *path) { return unlink(path) == 0; }
FSDEF bool fs_rmdir(const char *path)  { return rmdir(path) == 0; }

FSDEF char *fs_build_path_n(const char *const *parts, size_t count)
{
    size_t max = 1;
    for (size_t i = 0; i < count; ++i) max += strlen(parts[i]) + 1;

    char *out = (char*)FS_MALLOC(max);
    if (!out) { errno = ENOMEM; return NULL; }

    size_t len = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t n = strlen(parts[i]);
        if (n == 0) continue;
        if (parts[i][0] == '/') len = 0;                  // absolute: restart
        else if (len && out[len - 1] != '/') out[len++] = '/';
        memcpy(out + len, parts[i], n);
        len += n;
    }
    out[len] = '\0';
    return out;
}

// Length of path without trailing slashes ("/" keeps its single slash).
static size_t fs__trim(const char *path, size_t n)
{
    while (n > 1 && path[n - 1] == '/') --n;
    return n;
}

FSDEF char *fs_base_name(const char *path)
{
    size_t end = fs__trim(path, strlen(path));
    size_t start = end;
    while (start > 0 && path[start - 1] != '/') --start;
    if (start == end && end > 0) return fs__dup("/", 1); // path was "/"
    return fs__dup(path + start, end - start);
}

FSDEF char *fs_dir_name(const char *path)
{
    size_t n = fs__trim(path, strlen(path));
    while (n > 0 && path[n - 1] != '/') --n;   // drop the last component
    if (n == 0) return fs__dup(".", 1);
    return fs__dup(path, fs__trim(path, n));
}

FSDEF char *fs_absolute_path(const char *path)
{
    if (!*path) { errno = EINVAL; return NULL; }
    if (*path == '/') return fs__dup(path, strlen(path));

    for (size_t size = 256;; size *= 2) {
        char *cwd = (char*)FS_MALLOC(size);
        if (!cwd) { errno = ENOMEM; return NULL; }
        if (getcwd(cwd, size)) {
            char *result = fs_build_path(cwd, path);
            FS_FREE(cwd);
            return result;
        }
        int saved = errno;
        FS_FREE(cwd);
        errno = saved;
        if (errno != ERANGE) return NULL;
    }
}

#endif // FS_IMPLEMENTATION

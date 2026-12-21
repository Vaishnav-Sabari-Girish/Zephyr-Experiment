// keep fs.h first: it enables the POSIX functions
#define FS_IMPLEMENTATION
#include "fs.h"

#include <errno.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "color.h"
#include "table.h"

extern char **environ;

static bool is_file(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool is_wanted(const Fs_Entry *e) {
    if (!is_file(e->path) || strstr(e->path, "/build/")) return false;

    char *name = fs_base_name(e->path);
    bool match = name && strcmp(name, "CMakeLists.txt") == 0;
    FS_FREE(name);
    return match;
}

// C version of D's execute(): run argv and capture stdout + stderr into `out`
// (truncated to out_size - 1 bytes). Returns the exit status, or -1 on error.
static int execute(char *const argv[], char *out, size_t out_size) {
    int fd[2];
    if (pipe(fd) != 0) { perror("pipe"); return -1; }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, fd[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, fd[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, fd[0]);
    posix_spawn_file_actions_addclose(&actions, fd[1]);

    pid_t pid;
    int err = posix_spawnp(&pid, argv[0], &actions, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(fd[1]);   // otherwise read() never sees end of file

    if (err != 0) {
        fprintf(stderr, "%s: %s\n", argv[0], strerror(err));
        close(fd[0]);
        return -1;
    }

    size_t len = 0;
    char chunk[512];
    for (;;) {
        ssize_t n = read(fd[0], chunk, sizeof chunk);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;

        size_t room = out_size - 1 - len;
        size_t take = (size_t)n < room ? (size_t)n : room;
        memcpy(out + len, chunk, take);
        len += take;
    }
    out[len] = '\0';
    close(fd[0]);

    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return -1;

    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Run `size` on one ELF file and add its row (or an error row) to the table
static void add_size_row(table_t *t, const char *targetDir, const char *appName,
                         char *elfFile) {
    char board[128], app[128];
    snprintf(board, sizeof board, CYN "%s" reset, targetDir);
    snprintf(app, sizeof app, BWHT "%s" reset, appName);

    char output[1024];
    char *cmd[] = { "size", elfFile, NULL };

    if (execute(cmd, output, sizeof output) != 0) {
        TABLE_ADD_ROW(t, board, app, RED "Error" reset, "-", "-", "-");
        return;
    }

    // Line 1 is the header, line 2 is: text data bss dec hex filename
    strtok(output, "\n");
    char *values = strtok(NULL, "\n");
    if (!values) return;                    // D: lines.length <= 1

    float text, data, bss, total;
    if (sscanf(values, "%f %f %f %f", &text, &data, &bss, &total) != 4) {
        TABLE_ADD_ROW(t, board, app, RED "Parse Error" reset, "-", "-", "-");
        return;
    }

    char textStr[32], dataStr[32], bssStr[32], totalStr[32];
    snprintf(textStr,  sizeof textStr,  GRN "%.2f" reset, text / 1024.0);
    snprintf(dataStr,  sizeof dataStr,  YEL "%.2f" reset, data / 1024.0);
    snprintf(bssStr,   sizeof bssStr,   MAG "%.2f" reset, bss / 1024.0);
    snprintf(totalStr, sizeof totalStr, CYN "%.2f" reset, total / 1024.0);

    TABLE_ADD_ROW(t, board, app, textStr, dataStr, bssStr, totalStr);
}

int main(void)
{
    const char *targetDirs[] = {
        "nucleo-l433rc-p", "nrf52840dk", "frdm_mcxa156",
        "frdm_mcxn236", "rp2040_zero", "nrf52840_promicro",
    };
    size_t dirCount = sizeof targetDirs / sizeof targetDirs[0];

    printf(BBLU "📊 Starting Multi-Board Firmware Size Profiler..." reset "\n");

    table_t *t = table_new(6);
    if (!t) return 1;
    TABLE_ADD_ROW(t, BCYN "Board" reset, BCYN "Application" reset,
                  BCYN "Text/ROM (KB)" reset, BCYN "Data/RAM (KB)" reset,
                  BCYN "BSS (KB)" reset, BCYN "Total (KB)" reset);

    int foundCount = 0;

    for (size_t i = 0; i < dirCount; i++) {          // foreach (targetDir; targetDirs)
        const char *targetDir = targetDirs[i];
        if (!fs_is_dir(targetDir)) continue;

        Fs_Entries entries = {0};
        if (!fs_dir_entries(targetDir, FS_DEPTH, true, &entries)) {
            perror(targetDir);
            continue;
        }

        fs_foreach(e, &entries) {                    // foreach (entry; entries)
            if (!is_wanted(e)) continue;

            char *appPath = fs_dir_name(e->path);
            char *appName = fs_base_name(appPath);

            // Check the local build directory first, then batch_build's
            char *elfFile = fs_build_path(appPath, "build", "zephyr", "zephyr.elf");
            if (!fs_exists(elfFile)) {
                FS_FREE(elfFile);
                elfFile = fs_build_path("build", targetDir, appName, "zephyr", "zephyr.elf");
            }

            if (fs_exists(elfFile)) {
                foundCount++;
                add_size_row(t, targetDir, appName, elfFile);
            }

            FS_FREE(elfFile);
            FS_FREE(appName);
            FS_FREE(appPath);
        }

        fs_entries_free(&entries);
    }

    if (foundCount > 0) {
        printf("\n");
        table_print_boxed(t, stdout);
    } else {
        printf(YEL "\nNo compiled binaries found. Run your build script first!" reset "\n");
    }

    table_free(t);
    return 0;
}

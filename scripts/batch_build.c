// File stuff
#include <sched.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#define FS_IMPLEMENTATION
#include "fs.h"

// Hashmaps
#define HT_IMPLEMENTATION
#include "ht.h"

#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
#include "color.h"

extern char **environ;

static bool is_file(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool is_dir(const char *path) {
    struct stat statbuf;
    if (stat(path, &statbuf) != 0)
        return 0;
    return S_ISDIR(statbuf.st_mode);
}

static bool is_wanted(const Fs_Entry *e) {
    if (!is_file(e -> path) || strstr(e -> path, "/build/")) return false;

    char *name = fs_base_name(e -> path);
    bool match = name && strcmp(name, "CMakeLists.txt") == 0;
    FS_FREE(name);
    return match;
}

static int run_cmd(char *const argv[]) {
    fflush(stdout);
    
    pid_t pid;
    int err = posix_spawnp(&pid, argv[0], NULL, NULL, argv, environ);

    if (err != 0) {
        fprintf(stderr, "%s: %s\n", argv[0], strerror(err));
        return 127;
    }

    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            perror("waitpid");
            return 127;
        }
    }

    if (WIFSIGNALED(status)) return -WTERMSIG(status);
    return WEXITSTATUS(status);
}

int main(void)
{
    Ht(const char *, const char *) targetBoards = {
        .hasheq = ht_cstr_hasheq,
    };

    Fs_Entries entries = {0};

    *ht_put(&targetBoards, "nucleo-l433rc-p") = "nucleo_l433rc_p"; 
    *ht_put(&targetBoards, "nrf52840dk") = "nrf52840dk/nrf52840"; 
    *ht_put(&targetBoards, "frdm_mcxa156") = "frdm_mcxa156"; 
    *ht_put(&targetBoards, "frdm_mcxn236") = "frdm_mcxn236"; 
    *ht_put(&targetBoards, "rp2040_zero") = "rp2040_zero"; 
    *ht_put(&targetBoards, "nrf52840_promicro") = "promicro_nrf52840/nrf52840";

    printf(BBLU"🚀 Starting Zephyr Multi-Board Batch Builder...\n"reset);

    int successCount = 0, failCount = 0;

    ht_foreach(boardName, &targetBoards) {
        const char *targetDir = ht_key(&targetBoards, boardName);
        printf(CYN "\n📁 Scanning directory: %s" CYN " for target: " BWHT "%s" reset "\n",
               targetDir, *boardName);

        if (!fs_is_dir(targetDir)) {
            printf(YEL"⚠️  Directory not found, skipping: " reset "%s\n", targetDir);
            continue;
        }
        
        Fs_Entries entries = {0};
        if (!fs_dir_entries(targetDir, FS_DEPTH, true, &entries)) {
            perror(targetDir);
            continue;
        }

        fs_foreach(e, &entries) {
            if (!is_wanted(e)) continue;
            char *appPath = fs_dir_name(e -> path);
            char *appName = fs_base_name(appPath);
            printf("--------------------------------------------------\n");
            printf(MAG"🔨 Building: " reset BWHT"%s\n"reset, appPath );
            printf("--------------------------------------------------");

            char *build_dir = fs_build_path("build", targetDir, appName);

            char *cmd[] = {
                "west", "build", "-b", (char *)*boardName, "-d", build_dir, appPath,
                "--", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", NULL
            };
            
            int exit_code = run_cmd(cmd);

            if (exit_code == 0) {
                printf(BGRN"✅ Success: "reset GRN"%s\n"reset, appPath);
                successCount++;

                char *compileCmdsSource = fs_absolute_path(build_dir);
                char *compileCmdsTarget = fs_absolute_path(appPath);

                if (fs_exists(compileCmdsSource)) {
                    if (fs_exists(compileCmdsTarget)) {
                        fs_remove(compileCmdsTarget);
                    }

                    fs_symlink(compileCmdsSource, compileCmdsTarget);
                    printf(CYN"🔗 Symlinked compile_commands.json for Neovim (clangd)\n"reset);
                } else {
                    printf(YEL"⚠️ Warning: compile_commands.json not found in build directory."reset);
                }
                printf("\n");
            } else {
                printf(BRED"❌ Failed: "reset RED"%s (Exit code: %d)\n"reset, appPath, exit_code);
                failCount++;
            }
        }

        fs_entries_free(&entries);
    }

    printf(BBLU"==================================================\n"reset);
    printf(BWHT"🏁 Batch Build Complete!\n"reset);
    printf(GRN"Successful: %d"reset RED" | Failed: %d"reset, successCount, failCount);
    printf(BBLU"==================================================\n"reset);

    ht_free(&targetBoards);
}

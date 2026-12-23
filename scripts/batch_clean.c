#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-result"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_DS_IMPLEMENTATION
#include "stb_ds.h"
#pragma GCC diagnostic pop

#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FS_IMPLEMENTATION
#include "fs.h"
#include <stdio.h>
#include "color.h"

// Like fs_exists(), but a dangling symlink counts as existing
static bool exists_or_link(const char *path) {
    struct stat st;
    return lstat(path, &st) == 0;
}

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

int main(void)
{
    char *target_dirs[] = {"nucleo-l433rc-p", "nrf52840dk", "frdm_mcxa156", "frdm_mcxn236", "rp2040_zero", "nrf52840_promicro"}; 
    char *root_build_dir = "build";
    size_t dir_size = sizeof(target_dirs) / sizeof(target_dirs[0]);

    printf(BBLU"🧹 Starting Zephyr Batch Cleaner...\n"reset);

    int cleaned_count = 0;

    for (size_t i = 0; i < dir_size; i++) {
        const char *target_dir = target_dirs[i];
        printf(CYN"\nScanning for artifacts in: "reset BWHT"%s\n"reset, target_dir);

        if (!fs_is_dir(target_dir)) {
            printf(YEL"⚠️  Directory not found, skipping: "reset "%s\n", target_dir);
            continue;
        }

        char **app_paths = NULL;
        Fs_Entries entries = {0};
        if (!fs_dir_entries(target_dir, FS_DEPTH, true, &entries)) {
            perror(target_dir);
            continue;
        }

        fs_foreach(e, &entries) {
            if (!is_wanted(e)) continue;
            char *app_path = fs_dir_name(e -> path);
            if (!app_path) {
                perror("fs_dir_name");
                break;
            }
            arrput(app_paths, app_path);
        }

        fs_entries_free(&entries);

        for (ptrdiff_t k = 0; k < arrlen(app_paths); k++) {
            char *app_path = app_paths[k];
            bool cleaned_something = false;
            char *compile_commands_target = fs_build_path(app_path, "compile_commands.json");
            char *local_build_dir = fs_build_path(app_path, "build");

            if (exists_or_link(compile_commands_target)) {      // also dangling links
                if (!fs_remove(compile_commands_target)) perror(compile_commands_target);
                cleaned_something = true;
            }

            if (fs_exists(local_build_dir) && fs_is_dir(local_build_dir)) {
                if (!fs_remove_all(local_build_dir)) perror(local_build_dir);
                cleaned_something = true;
            }

            if (cleaned_something) {
                printf(GRN"🗑️  Cleaned locals: "reset BWHT"%s\n"reset, app_path);
                cleaned_count++;
            }

            FS_FREE(compile_commands_target);
            FS_FREE(local_build_dir);
            FS_FREE(app_path);
        }
        arrfree(app_paths);
    }

    if (fs_exists(root_build_dir) && fs_is_dir(root_build_dir)) {
        fs_remove_all(root_build_dir);
        printf(GRN"\n🗑️  Wiped root build directory: "reset BWHT"%s\n"reset, root_build_dir);
    }

    printf(BBLU"==================================================\n"reset);
    printf(BWHT"✨ Batch Clean Complete!\n"reset);
    printf(CYN"Projects checked/cleaned: %d\n"reset, cleaned_count);
    printf(BBLU"==================================================\n"reset);
}

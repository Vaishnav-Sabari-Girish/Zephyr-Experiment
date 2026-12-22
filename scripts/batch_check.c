#include <stdbool.h>
#include <stddef.h>
#define FS_IMPLEMENTATION
#include "fs.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <ctype.h>
#include "color.h"
#include "table.h"

// input and output may be the same buffer
void strip(const char *input, char *output) {
    while (isspace((unsigned char)*input)) input++;

    size_t len = strlen(input);
    while (len > 0 && isspace((unsigned char)input[len - 1])) len--;

    memmove(output, input, len);
    output[len] = '\0';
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

void to_upper(char *s) {
    for (unsigned char *p = (unsigned char *)s; *p; p++) {
        *p = (char)toupper(*p);
    }
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        printf(RED"❌ Error: Please provide a configuration to search for.\n"reset);
        printf(CYN"Usage: "reset"./nob check <CONFIG_NAME>\n");
        printf(CYN"Example "reset"./nob check I2C\n");
        return 1;
    }

    char *search_term = argv[1];
    to_upper(search_term);

    // Prepend CONFIG_ if the user forgot it, so we match exactly
    char buf[256];
    const char *term = search_term;
    if (strstr(term, "CONFIG_") == NULL) {
        int n = snprintf(buf, sizeof buf, "CONFIG_%s", term);
        if (n < 0 || (size_t)n >= sizeof buf) {
            printf(RED"❌ Error: search term is too long\n"reset);
            return 1;
        }
        term = buf;
    }

    char *targetDirs[] = {"nucleo-l433rc-p", "nrf52840dk", "frdm_mcxa156", "frdm_mcxn236", "rp2040_zero", "nrf52840_promicro"};

    size_t dir_count = sizeof(targetDirs) / sizeof(targetDirs[0]);

    printf(BBLU"🔍 Searching for "reset BMAG"%s "reset BBLU"across built projects...\n\n"reset, term);

    int projects_checked = 0, matches_found = 0;

    for (size_t i = 0; i < dir_count; i++) {
        const char *target_dir = targetDirs[i];
        if (!fs_is_dir(target_dir)) continue;

        Fs_Entries entries = {0};
        if (!fs_dir_entries(target_dir, FS_DEPTH, true, &entries)) {
            perror(target_dir);
            continue;
        }

        fs_foreach(e, &entries) {
            if (!is_wanted(e)) continue;

            char *app_path = fs_dir_name(e -> path);
            char *app_name = fs_base_name(app_path);

            char *config_file = fs_build_path("build", target_dir, app_name, "zephyr", ".config");

            if (fs_exists(config_file)) {
                projects_checked++;

                char *content = fs_read_text(config_file, NULL);
                if (!content) {
                    perror(config_file);
                } else {
                    Fs_Lines lines = {0};
                    bool split = fs_split_lines(content, &lines);
                    FS_FREE(content);          // lines hold their own copy

                    if (!split) {
                        perror("fs_split_lines");
                    } else {
                        bool found_in_project = false;

                        for (size_t j = 0; j < lines.count; j++) {
                            char *line = lines.items[j];
                            strip(line, line);             // trim in place
                            if (*line == '\0') continue;

                            // Only lines containing the search term
                            if (!strstr(line, term)) continue;

                            if (!found_in_project) {
                                printf("📦 " CYN "%s" reset " / " BWHT "%s" reset "\n", target_dir, app_name);
                                found_in_project = true;
                            }

                            if (strstr(line, "=y")) {
                                printf("   " GRN "✅ %s" reset "\n", line);
                            } else if (strstr(line, "is not set")) {
                                printf("   " RED "❌ %s" reset "\n", line);
                            } else {
                                printf("   " YEL "🔹 %s" reset "\n", line);
                            }
                            matches_found++;
                        }

                        if (found_in_project) {
                            printf("--------------------------------------------------\n");
                        }
                        fs_lines_free(&lines);
                    }
                }
            }

            FS_FREE(config_file);
            FS_FREE(app_name);
            FS_FREE(app_path);
        }

        fs_entries_free(&entries);
    }

    if (projects_checked == 0) {
        printf(YEL"⚠️  No compiled .config files found. Run your build script first!\n"reset);
    } else if (matches_found == 0) {
        printf(YEL"👻 No matches found for "reset BWHT"%s"reset YEL" in any compiled project.\n"reset, term);
    }

    return 0;
}

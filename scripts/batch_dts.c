#include <string.h>
#define FS_IMPLEMENTATION
#include "fs.h"

#define HT_IMPLEMENTATION
#include "ht.h"

#include <stdbool.h>
#include <stddef.h>
#include <unistd.h>
#include <stdio.h>
#include <ctype.h>
#include <sys/stat.h>
#include "color.h"
#include "table.h"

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


void to_lower(char *s) {
    for (unsigned char *p = (unsigned char *)s; *p; p++) {
        *p = (char)tolower(*p);
    }
}

// D: s.toLower().canFind(term)   (term is already lowercase)
static bool contains_lower(const char *s, const char *term) {
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", s);
    to_lower(tmp);
    return strstr(tmp, term) != NULL;
}

// D: if (s.endsWith(";")) s = s[0 .. $-1]
static void chop_semicolon(char *s) {
    size_t n = strlen(s);
    if (n > 0 && s[n - 1] == ';') s[n - 1] = '\0';
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf(RED"❌ Error: Please provide a hardware node or pin to search for.\n"reset);
        printf(CYN"Usage: "reset"./scripts/batch_dts.d <SEARCH_TERM>\n");
        printf(CYN"Example: "reset"./scripts/batch_dts.d uart0\n");
        return 1;
    }


    char *search_term = argv[1];
    to_lower(search_term);

    const char *term = search_term;


    printf(BBLU"🌳 Searching hardware tree for "reset BMAG "%s"reset BBLU"...\n"reset"\n", search_term);
    char *targetDirs[] = {"nucleo-l433rc-p", "nrf52840dk", "frdm_mcxa156", "frdm_mcxn236", "rp2040_zero", "nrf52840_promicro"};

    size_t dir_size = sizeof(targetDirs) / sizeof(targetDirs[0]);

    int projects_checked = 0;
    int matches_found = 0;

    for (size_t i = 0; i < dir_size; i++) {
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

            char *dts_file = fs_build_path("build", target_dir, app_name, "zephyr", "zephyr.dts");

            if (fs_exists(dts_file)) {
                projects_checked++;
                char *content = fs_read_text(dts_file, NULL);
                if (!content) {
                    perror(dts_file);
                } else {
                    Fs_Lines lines = {0};
                    bool split = fs_split_lines(content, &lines);
                    FS_FREE(content);          // lines hold their own copy

                    if (!split) {
                        perror("fs_split_lines");
                    } else {
                        bool found_in_project = false;

                        Ht(const char *, const char *) props = { .hasheq = ht_cstr_hasheq };
                        char *current_node = NULL;      // points into the line, never freed
                        bool node_matches = false;

                        for (size_t j = 0; j < lines.count; j++) {
                            char *line = lines.items[j];

                            strip(line, line);             // trim in place
                            if (*line == '\0') continue;
                            size_t len = strlen(line);

                            if (line[len - 1] == '{') {
                                line[len - 1] = '\0';      // D: s[0 .. $-1].strip()
                                strip(line, line);
                                current_node = line;
                                ht_reset(&props);
                                node_matches = contains_lower(current_node, term);
                            }
                            else if (line[0] == '}') {
                                if (node_matches && props.count > 0) {
                                    if (!found_in_project) {
                                        printf(CYN"📦 %s "reset BWHT" / %s\n"reset, target_dir, app_name);
                                        found_in_project = true;
                                    }
                                    printf(CYN"📌 Node: "reset BMAG"%s \n"reset, current_node);
                                    table_t *t = table_new(2);
                                    TABLE_ADD_ROW(t, BCYN "Property" reset, BCYN "Value" reset);

                                    ht_foreach(val, &props) {
                                        char k[256], v[256];
                                        snprintf(k, sizeof(k), GRN"%s"reset, ht_key(&props, val));
                                        snprintf(v, sizeof(v), YEL"%s"reset, *val);
                                        TABLE_ADD_ROW(t, k, v);
                                    }
                                    table_print_boxed(t, stdout);
                                    table_free(t);
                                    printf("\n");
                                    matches_found++;
                                }
                                current_node = NULL;
                                node_matches = false;
                                ht_reset(&props);
                            }
                            else if (current_node) {
                                if (contains_lower(line, term)) node_matches = true;

                                char *key = line;
                                const char *val = "-";
                                char *eq = strchr(line, '=');

                                if (eq) {
                                    *eq = '\0';
                                    strip(key, key);
                                    char *v = eq + 1;
                                    strip(v, v);
                                    chop_semicolon(v);
                                    val = v;
                                } else {
                                    chop_semicolon(key);
                                }
                                *ht_put(&props, key) = val;
                            }
                        }
                        ht_free(&props);
                        fs_lines_free(&lines);
                        if (found_in_project) {
                            printf("--------------------------------------------------\n");
                        }
                    }
                }
            }

            FS_FREE(dts_file);
            FS_FREE(app_name);
            FS_FREE(app_path);
        }

        fs_entries_free(&entries);
    }

    if (projects_checked == 0) {
        printf(YEL"⚠️  No compiled zephyr.dts files found. Run your build script first!\n"reset);
    } else if (matches_found == 0) {
        printf(YEL"👻 No hardware matches found for "reset BWHT"%s"reset YEL"."reset"\n", search_term);
    }
}

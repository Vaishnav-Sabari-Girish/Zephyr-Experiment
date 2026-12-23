// Task runner for the Zephyr projects (replaces the justfile)
//   Bootstrap once:  clang nob.c -o nob
//   Then:            ./nob <command>
#include <time.h>
#include <unistd.h>
#define HELP_IMPLEMENTATION
#include "help.h"

#define NOB_IMPLEMENTATION
#include "nob.h"

#define SCRIPT_FOLDER "scripts/"

static void register_help(void)
{
    help_add_command("Commands", "build", "Build all Zephyr projects across all configured boards");
    help_add_command("Commands", "clean", "Clean all build artifacts, local folders, and symlinks");
    help_add_command("Commands", "size", "Display a memory profiling table for all compiled binaries");
    help_add_command("Commands", "check", "Inspect generated KConfig files");
    help_add_command("Commands", "dts", "Run the devicetree script for a node");
}

// Run one of the D scripts, with an optional argument (NULL = none)
static bool run_script(const char *script, const char *arg)
{
    Nob_Cmd cmd = {0};
    nob_cmd_append(&cmd, script);
    if (arg) nob_cmd_append(&cmd, arg);
    bool ok = nob_cmd_run(&cmd);
    nob_cmd_free(cmd);
    return ok;
}

// Compile scripts/<name>.c, run it (arg may be NULL), then delete the binary
static bool run_c_script(const char *name, const char *arg)
{
    const char *src = nob_temp_sprintf(SCRIPT_FOLDER "%s.c", name);
    const char *out = nob_temp_sprintf(SCRIPT_FOLDER "%s", name);

    Nob_Cmd cmd = {0};
    nob_cmd_append(&cmd, "clang", "-Wall", "-Wextra", "-o", out, src);
    bool ok = nob_cmd_run(&cmd);

    if (ok) {
        nob_cmd_append(&cmd, out);
        if (arg) nob_cmd_append(&cmd, arg);
        ok = nob_cmd_run(&cmd);
        nob_delete_file(out);
    }

    nob_cmd_free(cmd);
    return ok;
}

// Delete every directory with this name below the current one
static bool remove_dirs(const char *name)
{
    Nob_Cmd cmd = {0};
    nob_cmd_append(&cmd, "find", ".", "-type", "d", "-name", name,
                   "-prune", "-exec", "rm", "-rf", "{}", "+");
    bool ok = nob_cmd_run(&cmd);
    nob_cmd_free(cmd);
    return ok;
}

static bool clean(void)
{
    return run_script("./" SCRIPT_FOLDER "batch_clean.d", NULL)
        && remove_dirs(".ccls-cache")
        && remove_dirs(".cache");
}

int main(int argc, char **argv)
{
    NOB_GO_REBUILD_URSELF(argc, argv);
    register_help();

    if (help_parse(argc, argv) != 0)
        return 1;


    const char *program = argv[0];

    const char *command = argv[1];
    const char *arg = argc > 2 ? argv[2] : NULL;

    if (help_was_called("build")) return run_c_script("batch_build", NULL) ? 0 : 1;
    if (help_was_called("clean")) return run_c_script("batch_clean", NULL) ? 0 : 1;
    if (help_was_called("size")) return run_c_script("batch_size", NULL) ? 0 : 1;
    if (help_was_called("check") || help_was_called("c")) {
        if (!arg) {
            fprintf(stderr, "Usage: ./nob check <CONFIG_NAME>\n");
            return 1;
        }
        return run_c_script("batch_check", arg) ? 0 : 1;
    }
    if (help_was_called("devicetree") || help_was_called("dts")) {
        if (!arg) {
            fprintf(stderr, "Usage: ./nob devicetree <DTS_PARAMETER_NAME>\n");
            return 1;
        }
        return run_c_script("batch_dts", arg) ? 0 : 1;
    }

    return 1;
}

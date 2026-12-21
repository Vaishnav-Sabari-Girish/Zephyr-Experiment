// Task runner for the Zephyr projects (replaces the justfile)
//   Bootstrap once:  clang nob.c -o nob
//   Then:            ./nob <command>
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
    help_add_option("Commands", "check", "c", "Inspect generated KConfig files");
    help_add_option("Commands", "devicetree", "dts", "Run the devicetree script for a node");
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

// Compile batch_build.c, run it, then delete the binary
static bool build(void)
{
    const char *src = SCRIPT_FOLDER "batch_build.c";
    const char *out = SCRIPT_FOLDER "batch_build";

    Nob_Cmd cmd = {0};
    nob_cmd_append(&cmd, "clang", "-Wall", "-Wextra", "-o", out, src);
    bool ok = nob_cmd_run(&cmd);

    if (ok) {
        nob_cmd_append(&cmd, out);
        ok = nob_cmd_run(&cmd);
        nob_delete_file(out);   // remove it even if the run failed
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
    register_help();

    if (help_parse(argc, argv) != 0)
        return 1;

    NOB_GO_REBUILD_URSELF(argc, argv);

    const char *program = argv[0];

    const char *command = argv[1];
    const char *arg = argc > 2 ? argv[2] : NULL;

    if (help_was_called("build")) return build() ? 0 : 1;
    if (help_was_called("clean")) return clean() ? 0 : 1;
    if (help_was_called("size"))
        return run_script("./" SCRIPT_FOLDER "batch_size.d", NULL) ? 0 : 1;
    if (help_was_called("check") || help_was_called("chk")) {
        return run_script("./" SCRIPT_FOLDER "batch_check.d", arg) ? 0 : 1;
    }
    if (help_was_called("devicetree") || help_was_called("dts")) {
        return run_script("./" SCRIPT_FOLDER "batch_dts.d", arg) ? 0 : 1;
    }

    return 1;
}

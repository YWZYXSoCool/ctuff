#define _CRT_SECURE_NO_WARNINGS

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "build/build.h"
#include "cleanup.h"
#include "cli/command.h"
#include "config/project.h"
#include "dep/dep.h"
#include "error.h"
#include "log.h"
#include "platform/file_glob.h"
#include "platform/fs.h"
#include "platform/platform.h"
#include "platform/process.h"
#include "str.h"
#include "strings.h"

#define BUILD_DIR "build"

int g_log_verbose = 0;

static const Option build_options[] = {
    OPTION_FLAG(0, "release", release, "build in release mode"),
    OPTION_END(),
};

static const Option run_options[] = {
    OPTION_FLAG(0, "release", release, "run the release build"),
    OPTION_END(),
};

static const Option fmt_options[] = {
    OPTION_FLAG(0, "check", check, "check formatting without modifying files"),
    OPTION_END(),
};

static CtuffErr build_handler(const CommandArgs *args) {
    return ctuff_build(args->global, args->global->opts.release, NULL);
}

static CtuffErr clean_handler(const CommandArgs *args) {
    AUTO(Project) Project project = {0};
    int use_make = 0;
    const char *clean_target = "clean";

    if (project_load(CTUFF_NAME ".json", &project) == 0) {
        use_make = project.build.backend == BUILD_BACKEND_MAKE;
        if (project.build.clean_target)
            clean_target = project.build.clean_target;
    } else {
        ctuff_err_set(CTUFF_OK);
    }

    if (use_make && *clean_target) {
        AUTO_FREE char *makefile =
            str_format("%s%sMakefile", args->global->cwd, CTUFF_PATH_SEP);
        if (!makefile)
            return ctuff_err_fmt(CTUFF_ERR_NOMEM, "Cannot build Makefile path");
        if (!path_exists(makefile) || !command_exists("make"))
            return ctuff_err_set(CTUFF_ERR_CLI_MAKE_NOT_FOUND);

        AUTO(Strings) Strings clean_args = {0};
        ss_init(&clean_args);
        if (ss_add(&clean_args, "make") != 0 ||
            ss_add(&clean_args, clean_target) != 0)
            return g_last_err;
        ss_finalize(&clean_args);

        int ret = run_command(ss_argv(&clean_args));
        if (ret != 0)
            return ctuff_err_fmt(CTUFF_ERR_CLI_BUILD_FAILED,
                                 "make %s exited with %d", clean_target, ret);
        info("Ran 'make %s'\n", clean_target);
    }

    AUTO_FREE char *build_dir =
        str_format("%s" CTUFF_PATH_SEP BUILD_DIR, args->global->cwd);
    if (!build_dir)
        return ctuff_err_fmt(CTUFF_ERR_NOMEM, "Cannot build clean path");

    if (!path_exists(build_dir))
        debug("Nothing to clean: %s\n", build_dir);
    else if (remove_path(build_dir) != 0)
        return g_last_err;
    else
        info("Removed '%s'\n", build_dir);

    return CTUFF_OK;
}

static CtuffErr run_handler(const CommandArgs *args) {
    AUTO(Strings) Strings run_args = {0};
    AUTO_FREE char *artifact = NULL;

    if (ctuff_build(args->global, args->global->opts.release, &artifact) != 0)
        return g_last_err;

    ss_add(&run_args, artifact);
    for (size_t i = 0; i < args->count; i++)
        ss_add(&run_args, args->args[i]);
    ss_finalize(&run_args);

    if (run_command(ss_argv(&run_args)) != 0)
        return ctuff_err_set(CTUFF_ERR_CLI_BUILD_FAILED);

    return CTUFF_OK;
}

static CtuffErr fmt_handler(const CommandArgs *args) {
    AUTO(Strings) Strings sources = {0};
    AUTO(Strings) Strings fmt_args = {0};

    if (glob_expand("src" CTUFF_PATH_SEP "**" CTUFF_PATH_SEP "*.c", &sources) <
            0 ||
        glob_expand("src" CTUFF_PATH_SEP "**" CTUFF_PATH_SEP "*.h", &sources) <
            0)
        return g_last_err;

    if (ss_len(&sources) == 0) {
        info("No source files to format\n");
        return CTUFF_OK;
    }

    ss_add(&fmt_args, "clang-format");
    ss_add(&fmt_args, args->global->opts.check ? "--dry-run" : "-i");
    if (args->global->opts.check)
        ss_add(&fmt_args, "--Werror");

    for (size_t i = 0; i < ss_len(&sources); i++)
        ss_add(&fmt_args, ss_get(&sources, i));
    ss_finalize(&fmt_args);

    if (run_command(ss_argv(&fmt_args)) != 0)
        return ctuff_err_set(CTUFF_ERR_CLI_BUILD_FAILED);

    return CTUFF_OK;
}

static CtuffErr add_handler(const CommandArgs *args) {
    if (args->count != 2)
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                             "Usage: " CTUFF_NAME " add <name> <url>");
    return dep_add(args->args[0], args->args[1]);
}

static CtuffErr remove_handler(const CommandArgs *args) {
    if (args->count != 1)
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                             "Usage: " CTUFF_NAME " remove <name>");
    return dep_remove(args->args[0]);
}

static CtuffErr install_handler(const CommandArgs *args) {
    if (args->count != 0)
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                             "Usage: " CTUFF_NAME " install");
    return dep_install_all();
}

static CtuffErr uninstall_handler(const CommandArgs *args) {
    if (args->count > 1)
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                             "Usage: " CTUFF_NAME " uninstall [name]");
    return dep_uninstall(args->count == 1 ? args->args[0] : NULL);
}

Command commands[] = {
    {"build", "build the project", NULL, build_options, 0, 0, 0, build_handler},
    {"clean", "remove build outputs", NULL, NULL, 0, 0, 0, clean_handler},
    {"run", "build and run the project", "[args...]", run_options, 0, SIZE_MAX,
     1, run_handler},
    {"fmt", "format sources with clang-format", NULL, fmt_options, 0, 0, 0,
     fmt_handler},
    {"add", "declare a dependency", "<name> <url>", NULL, 2, 2, 0, add_handler},
    {"remove", "remove a dependency", "<name>", NULL, 1, 1, 0, remove_handler},
    {"install", "install declared dependencies", NULL, NULL, 0, 0, 0,
     install_handler},
    {"i", "alias for install", NULL, NULL, 0, 0, 0, install_handler},
    {"uninstall", "delete installed dependency files", "[name]", NULL, 0, 1, 0,
     uninstall_handler},
    {"new", "create a new project directory", "<name>", NULL, 1, 1, 0,
     new_handler},
    {"init", "initialize a project in the current directory", NULL, NULL, 0, 0,
     0, init_handler},
};
size_t command_count = sizeof(commands) / sizeof(commands[0]);

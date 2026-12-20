#define _CRT_SECURE_NO_WARNINGS

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "build/build.h"
#include "cleanup.h"
#include "config/build_config.h"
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
#define DEBUG_DIR "debug"
#define RELEASE_DIR "release"

static CtuffErr collect_project_sources(const BuildConfig *build,
                                        Strings *sources) {
    if (ss_len(&build->sources) == 0)
        return glob_expand("src" CTUFF_PATH_SEP "**" CTUFF_PATH_SEP "*.c",
                           sources);

    for (size_t i = 0; i < ss_len(&build->sources); i++) {
        if (glob_expand(ss_get(&build->sources, i), sources) != 0)
            return g_last_err;
    }
    return CTUFF_OK;
}

static int is_absolute_path(const char *path) {
    if (!path || !*path)
        return 0;
    if (path[0] == '/' || path[0] == '\\')
        return 1;
#ifdef _WIN32
    if (path[1] == ':')
        return 1;
#endif
    return 0;
}

static char *dir_of(const char *path) {
    const char *separator = strrchr(path, '/');
#ifdef _WIN32
    const char *backslash = strrchr(path, '\\');
    if (backslash && (!separator || backslash > separator))
        separator = backslash;
#endif
    if (!separator)
        return str_dup(".");
    if (separator == path)
        return str_dup(path);
    return str_format("%.*s", (int)(separator - path), path);
}

static CtuffErr resolve_artifact(const Global *global, const Project *project,
                                 int use_release, char **out) {
    const char *configured = project->build.artifact;

    if (configured && *configured) {
        if (is_absolute_path(configured))
            *out = str_dup(configured);
        else
            *out =
                str_format("%s%s%s", global->cwd, CTUFF_PATH_SEP, configured);
    } else {
        const char *mode = use_release ? RELEASE_DIR : DEBUG_DIR;
        *out = str_format("%s%s%s%s%s%s%s%s", global->cwd, CTUFF_PATH_SEP,
                          BUILD_DIR, CTUFF_PATH_SEP, mode, CTUFF_PATH_SEP,
                          project->name, CTUFF_EXE_SUFFIX);
    }

    return *out ? CTUFF_OK
                : ctuff_err_fmt(CTUFF_ERR_NOMEM, "Cannot build artifact path");
}

static CtuffErr copy_binary(const char *from, const char *to) {
    FILE *source = fopen(from, "rb");
    if (!source)
        return ctuff_err_fmt(CTUFF_ERR_PLATFORM_FILE, "Cannot open '%s'", from);

    FILE *target = fopen(to, "wb");
    if (!target) {
        fclose(source);
        return ctuff_err_fmt(CTUFF_ERR_PLATFORM_FILE, "Cannot open '%s'", to);
    }

    char buffer[8192];
    size_t count;
    int failed = 0;

    while ((count = fread(buffer, 1, sizeof(buffer), source)) > 0) {
        if (fwrite(buffer, 1, count, target) != count) {
            failed = 1;
            break;
        }
    }
    if (ferror(source))
        failed = 1;
    if (fclose(target) != 0)
        failed = 1;
    fclose(source);

    return failed ? ctuff_err_fmt(CTUFF_ERR_PLATFORM_FILE, "Cannot copy '%s'",
                                  from)
                  : CTUFF_OK;
}

static CtuffErr ensure_artifact_suffix(const char *artifact_path) {
#ifndef _WIN32
    (void)artifact_path;
    return CTUFF_OK;
#else
    const char suffix[] = CTUFF_EXE_SUFFIX;
    size_t len = strlen(artifact_path);
    size_t suffix_len = sizeof(suffix) - 1;

    if (suffix_len == 0 || len < suffix_len ||
        strcmp(artifact_path + len - suffix_len, suffix) != 0)
        return CTUFF_OK;
    if (path_exists(artifact_path))
        return CTUFF_OK;

    AUTO_FREE char *plain =
        str_format("%.*s", (int)(len - suffix_len), artifact_path);
    if (!plain)
        return ctuff_err_fmt(CTUFF_ERR_NOMEM, "Cannot build artifact path");
    if (!path_exists(plain))
        return CTUFF_OK;

    return copy_binary(plain, artifact_path);
#endif
}

static CtuffErr build_direct(const Global *global, const Project *project,
                             int use_release, const char *artifact_path) {
    AUTO(Strings) Strings sources = {0};
    AUTO(Strings) Strings compile_args = {0};
    AUTO_FREE char *target_dir = dir_of(artifact_path);

    if (!target_dir)
        return ctuff_err_fmt(CTUFF_ERR_NOMEM,
                             "Cannot build target directory path");
    if (ensure_dir(target_dir) != 0)
        return g_last_err;

    const char *cc = global->opts.cc ? global->opts.cc : project->build.cc;
    if (!cc)
        return ctuff_err_set(CTUFF_ERR_CLI_CC_UNSET);

    if (collect_project_sources(&project->build, &sources) != 0)
        return g_last_err;
    if (ss_len(&sources) == 0)
        return ctuff_err_set(CTUFF_ERR_CLI_NO_SOURCE);

    ss_init(&compile_args);

    if (ss_add(&compile_args, cc) != 0 ||
        ss_add(&compile_args, "-std=c23") != 0 ||
        ss_add(&compile_args, "-Wall") != 0 ||
        ss_add(&compile_args, "-Wextra") != 0 ||
        ss_add(&compile_args, "-o") != 0 ||
        ss_add(&compile_args, artifact_path) != 0)
        return g_last_err;
    if (use_release && ss_add(&compile_args, "-DNDEBUG") != 0)
        return g_last_err;

    for (size_t i = 0; i < ss_len(&sources); i++)
        if (ss_add(&compile_args, ss_get(&sources, i)) != 0)
            return g_last_err;

    for (size_t i = 0; i < ss_len(&project->build.include_dirs); i++) {
        AUTO_FREE char *include =
            str_format("-I%s", ss_get(&project->build.include_dirs, i));
        if (!include)
            return ctuff_err_fmt(CTUFF_ERR_NOMEM,
                                 "Cannot build include argument");
        if (ss_add(&compile_args, include) != 0)
            return g_last_err;
    }

    for (size_t i = 0; i < ss_len(&project->build.defines); i++) {
        AUTO_FREE char *define =
            str_format("-D%s", ss_get(&project->build.defines, i));
        if (!define)
            return ctuff_err_fmt(CTUFF_ERR_NOMEM,
                                 "Cannot build define argument");
        if (ss_add(&compile_args, define) != 0)
            return g_last_err;
    }

    for (size_t i = 0; i < ss_len(&project->build.cflags); i++)
        if (ss_add(&compile_args, ss_get(&project->build.cflags, i)) != 0)
            return g_last_err;

    if (dep_compile_args(&compile_args) != 0)
        return g_last_err;

    ss_finalize(&compile_args);

    int ret = run_command(ss_argv(&compile_args));
    if (ret != 0)
        return ctuff_err_fmt(CTUFF_ERR_CLI_BUILD_FAILED,
                             "Compiler exited with %d", ret);
    return CTUFF_OK;
}

static CtuffErr build_make(const Global *global, const Project *project,
                           int use_release, const char *artifact_path) {
    AUTO_FREE char *makefile =
        str_format("%s%sMakefile", global->cwd, CTUFF_PATH_SEP);
    if (!makefile)
        return ctuff_err_fmt(CTUFF_ERR_NOMEM, "Cannot build Makefile path");
    if (!path_exists(makefile) || !command_exists("make"))
        return ctuff_err_set(CTUFF_ERR_CLI_MAKE_NOT_FOUND);

    AUTO(Strings) Strings args = {0};
    ss_init(&args);

    const char *target = project->build.target ? project->build.target : "all";
    if (ss_add(&args, "make") != 0 || ss_add(&args, target) != 0)
        return g_last_err;

    for (size_t i = 0; i < ss_len(&project->build.variables); i++) {
        const char *variable = ss_get(&project->build.variables, i);
        if (global->opts.cc && strncmp(variable, "CC=", 3) == 0)
            continue;
        if (ss_add(&args, variable) != 0)
            return g_last_err;
    }

    if (global->opts.cc) {
        AUTO_FREE char *cc = str_format("CC=%s", global->opts.cc);
        if (!cc)
            return ctuff_err_fmt(CTUFF_ERR_NOMEM, "Cannot build CC variable");
        if (ss_add(&args, cc) != 0)
            return g_last_err;
    }

    if (use_release && ss_add(&args, "RELEASE=1") != 0)
        return g_last_err;
    if (project->build.force && ss_add(&args, "-B") != 0)
        return g_last_err;

    ss_finalize(&args);

    int ret = run_command(ss_argv(&args));
    if (ret != 0)
        return ctuff_err_fmt(CTUFF_ERR_CLI_BUILD_FAILED, "make exited with %d",
                             ret);

    return ensure_artifact_suffix(artifact_path);
}

CtuffErr ctuff_build(const Global *global, int use_release, char **artifact) {
    AUTO(Project) Project project = {0};
    AUTO_FREE char *artifact_path = NULL;

    if (project_load(CTUFF_NAME ".json", &project) != 0)
        return g_last_err;

    info("Building '%s'\n", project.name);

    if (resolve_artifact(global, &project, use_release, &artifact_path) != 0)
        return g_last_err;

    CtuffErr result;
    if (project.build.backend == BUILD_BACKEND_MAKE)
        result = build_make(global, &project, use_release, artifact_path);
    else
        result = build_direct(global, &project, use_release, artifact_path);
    if (result != 0)
        return result;

    if (artifact) {
        *artifact = str_dup(artifact_path);
        if (!*artifact)
            return ctuff_err_fmt(CTUFF_ERR_NOMEM,
                                 "Cannot duplicate artifact path");
    }

    ctuff_err_set(CTUFF_OK);
    info("Building '%s' successfully!\n", project.name);
    return CTUFF_OK;
}

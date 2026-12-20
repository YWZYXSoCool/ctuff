#define _CRT_SECURE_NO_WARNINGS

#include <stdlib.h>
#include <string.h>

#include "config/build_config.h"
#include "error.h"
#include "str.h"

static _Bool get_str_prop(const cJSON *const from, const char *key,
                          const char **out) {
    cJSON *object = cJSON_GetObjectItem(from, key);
    if (!cJSON_IsString(object))
        return 0;

    *out = object->valuestring;
    return 1;
}

static CtuffErr load_string_array(Strings *out, const cJSON *from,
                                  const char *key) {
    cJSON *array = cJSON_GetObjectItem(from, key);
    if (!array)
        return CTUFF_OK;

    cJSON *item;
    cJSON_ArrayForEach(item, array) {
        if (cJSON_IsString(item)) {
            if (ss_add(out, item->valuestring) != 0)
                return g_last_err;
        }
    }
    return CTUFF_OK;
}

static CtuffErr set_owned(char **out, const char *value) {
    *out = str_dup(value);
    return *out ? CTUFF_OK : ctuff_err_set(CTUFF_ERR_NOMEM);
}

CtuffErr build_config_from_json(const cJSON *json, BuildConfig *out) {
    if (!json || !out)
        return ctuff_err_set(CTUFF_ERR_INVALID_ARG);

    AUTO(BuildConfig) BuildConfig config = {0};

    const char *cc;
    if (get_str_prop(json, "cc", &cc) && set_owned(&config.cc, cc) != 0)
        return g_last_err;

    const char *backend;
    if (get_str_prop(json, "backend", &backend)) {
        if (streq(backend, "make"))
            config.backend = BUILD_BACKEND_MAKE;
        else if (streq(backend, "direct"))
            config.backend = BUILD_BACKEND_DIRECT;
        else
            return ctuff_err_fmt(CTUFF_ERR_CONFIG_PARSE,
                                 "Unknown build backend: %s", backend);
    }

    const char *target;
    if (get_str_prop(json, "target", &target) &&
        set_owned(&config.target, target) != 0)
        return g_last_err;

    const char *clean_target;
    if (get_str_prop(json, "clean_target", &clean_target) &&
        set_owned(&config.clean_target, clean_target) != 0)
        return g_last_err;

    const char *artifact;
    if (get_str_prop(json, "artifact", &artifact) &&
        set_owned(&config.artifact, artifact) != 0)
        return g_last_err;

    cJSON *force = cJSON_GetObjectItem(json, "force");
    config.force = cJSON_IsTrue(force) ? 1 : 0;

    if (load_string_array(&config.cflags, json, "cflags") != 0 ||
        load_string_array(&config.defines, json, "defines") != 0 ||
        load_string_array(&config.include_dirs, json, "include_dirs") != 0 ||
        load_string_array(&config.sources, json, "sources") != 0 ||
        load_string_array(&config.variables, json, "variables") != 0)
        return g_last_err;

    *out = config;
    config = (BuildConfig){0};
    return CTUFF_OK;
}

void build_config_free(BuildConfig *config) {
    if (!config)
        return;

    ss_free(&config->cflags);
    ss_free(&config->defines);
    ss_free(&config->include_dirs);
    ss_free(&config->sources);
    ss_free(&config->variables);
    free(config->cc);
    free(config->target);
    free(config->clean_target);
    free(config->artifact);
    config->cc = NULL;
    config->target = NULL;
    config->clean_target = NULL;
    config->artifact = NULL;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cli/option.h"
#include "error.h"
#include "str.h"

static const Option *find_long(const Option *options, const char *name,
                               size_t len) {
    if (!options)
        return NULL;

    for (const Option *o = options; o->long_name || o->short_name; o++) {
        if (o->long_name && strlen(o->long_name) == len &&
            !strncmp(o->long_name, name, len))
            return o;
    }
    return NULL;
}

static const Option *find_short(const Option *options, char name) {
    if (!options)
        return NULL;

    for (const Option *o = options; o->long_name || o->short_name; o++) {
        if (o->short_name == name)
            return o;
    }
    return NULL;
}

static const Option *find_long_everywhere(const char *name, size_t len,
                                          const Option *global,
                                          const Command *commands,
                                          size_t command_count) {
    const Option *found = find_long(global, name, len);
    if (found)
        return found;

    for (size_t i = 0; i < command_count; i++) {
        found = find_long(commands[i].options, name, len);
        if (found)
            return found;
    }
    return NULL;
}

static const Option *find_short_everywhere(char name, const Option *global,
                                           const Command *commands,
                                           size_t command_count) {
    const Option *found = find_short(global, name);
    if (found)
        return found;

    for (size_t i = 0; i < command_count; i++) {
        found = find_short(commands[i].options, name);
        if (found)
            return found;
    }
    return NULL;
}

static const Option *find_long_active(const char *name, size_t len,
                                      const Option *global,
                                      const Command *command) {
    const Option *found = find_long(global, name, len);
    if (found)
        return found;
    return command ? find_long(command->options, name, len) : NULL;
}

static const Option *find_short_active(char name, const Option *global,
                                       const Command *command) {
    const Option *found = find_short(global, name);
    if (found)
        return found;
    return command ? find_short(command->options, name) : NULL;
}

static void set_flag(CliOptions *opts, const Option *option) {
    *(int *)((char *)opts + option->value_offset) = 1;
}

static void set_string(CliOptions *opts, const Option *option,
                       const char *value) {
    *(const char **)((char *)opts + option->value_offset) = value;
}

static int is_option_token(const char *token) {
    return token && token[0] == '-' && token[1] != '\0';
}

static const char *discover_command(int argc, const char **argv,
                                    const Option *global,
                                    const Command *commands,
                                    size_t command_count) {
    int end_of_options = 0;

    for (int i = 1; i < argc; i++) {
        const char *token = argv[i];

        if (!token)
            continue;
        if (!end_of_options && streq(token, "--")) {
            end_of_options = 1;
            continue;
        }
        if (end_of_options || !is_option_token(token))
            return token;

        if (token[1] == '-') {
            const char *body = token + 2;
            const char *eq = strchr(body, '=');
            size_t len = eq ? (size_t)(eq - body) : strlen(body);
            const Option *option = find_long_everywhere(
                body, len, global, commands, command_count);

            if (option && option->type == OPTION_TYPE_STRING && !eq &&
                i + 1 < argc)
                i++;
            continue;
        }

        for (const char *p = token + 1; *p; p++) {
            const Option *option =
                find_short_everywhere(*p, global, commands, command_count);

            if (option && option->type == OPTION_TYPE_STRING) {
                if (!p[1] && i + 1 < argc)
                    i++;
                break;
            }
        }
    }
    return NULL;
}

static const Command *find_command(const Command *commands, size_t count,
                                   const char *name) {
    for (size_t i = 0; i < count; i++) {
        if (streq(commands[i].name, name))
            return &commands[i];
    }
    return NULL;
}

static CtuffErr invalid_args(const Command *command) {
    if (command->arg_help && *command->arg_help)
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                             "Usage: " CTUFF_NAME " %s %s", command->name,
                             command->arg_help);
    return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG, "Usage: " CTUFF_NAME " %s",
                         command->name);
}

static CtuffErr parse_long_option(const char *token, const Option *global,
                                  const Command *command, CliOptions *opts,
                                  int argc, const char **argv, int *index) {
    const char *body = token + 2;
    const char *eq = strchr(body, '=');
    size_t len = eq ? (size_t)(eq - body) : strlen(body);
    const Option *option = find_long_active(body, len, global, command);

    if (!option)
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG, "unknown option '--%.*s'",
                             (int)len, body);

    if (option->type == OPTION_TYPE_FLAG) {
        if (eq)
            return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                                 "option '--%s' does not take a value",
                                 option->long_name);
        set_flag(opts, option);
        return CTUFF_OK;
    }

    if (eq) {
        set_string(opts, option, eq + 1);
        return CTUFF_OK;
    }
    if (*index + 1 >= argc)
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                             "option '--%s' requires a value",
                             option->long_name);

    set_string(opts, option, argv[++(*index)]);
    return CTUFF_OK;
}

static CtuffErr parse_short_options(const char *token, const Option *global,
                                    const Command *command, CliOptions *opts,
                                    int argc, const char **argv, int *index) {
    for (const char *p = token + 1; *p; p++) {
        const Option *option = find_short_active(*p, global, command);

        if (!option)
            return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG, "unknown option '-%c'",
                                 *p);

        if (option->type == OPTION_TYPE_FLAG) {
            set_flag(opts, option);
            continue;
        }

        if (p[1]) {
            set_string(opts, option, p + 1);
        } else {
            if (*index + 1 >= argc)
                return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG,
                                     "option '-%c' requires a value", *p);
            set_string(opts, option, argv[++(*index)]);
        }
        break;
    }
    return CTUFF_OK;
}

CtuffErr cli_parse(int argc, const char **argv, const Command *commands,
                   size_t command_count, const Option *global_options,
                   ParsedCli *out) {
    memset(out, 0, sizeof(*out));

    const char *command_name =
        discover_command(argc, argv, global_options, commands, command_count);
    const Command *command =
        command_name ? find_command(commands, command_count, command_name)
                     : NULL;

    const char **args = NULL;
    if (argc > 0) {
        args = malloc((size_t)argc * sizeof(*args));
        if (!args)
            return ctuff_err_set(CTUFF_ERR_NOMEM);
    }

    int end_of_options = 0;
    int have_command = 0;
    size_t arg_count = 0;

    for (int i = 1; i < argc; i++) {
        const char *token = argv[i];

        if (!token)
            continue;
        if (!end_of_options && streq(token, "--")) {
            end_of_options = 1;
            continue;
        }
        if (!end_of_options && is_option_token(token)) {
            CtuffErr result;

            if (token[1] == '-')
                result = parse_long_option(token, global_options, command,
                                           &out->opts, argc, argv, &i);
            else
                result = parse_short_options(token, global_options, command,
                                             &out->opts, argc, argv, &i);
            if (result != CTUFF_OK) {
                free(args);
                return result;
            }
            continue;
        }
        if (!have_command) {
            have_command = 1;
            continue;
        }

        args[arg_count++] = token;
        if (command && command->passthrough && !end_of_options) {
            for (int j = i + 1; j < argc; j++)
                args[arg_count++] = argv[j];
            break;
        }
    }

    if (command_name && !command && !out->opts.help && !out->opts.version) {
        free(args);
        return ctuff_err_fmt(CTUFF_ERR_INVALID_ARG, "unknown command: %s",
                             command_name);
    }
    if (command && !out->opts.help && !out->opts.version &&
        (arg_count < command->min_args || arg_count > command->max_args)) {
        free(args);
        return invalid_args(command);
    }

    out->command = command;
    out->args = args;
    out->arg_count = arg_count;

    return CTUFF_OK;
}

void cli_free(ParsedCli *parsed) {
    free((void *)parsed->args);
    memset(parsed, 0, sizeof(*parsed));
}

static int option_display_width(const Option *options) {
    int width = 0;

    for (const Option *o = options; o && (o->long_name || o->short_name); o++) {
        int len = 0;
        if (o->short_name)
            len += 2;
        if (o->short_name && o->long_name)
            len += 2;
        if (o->long_name)
            len += (int)strlen(o->long_name) + 2;
        if (o->type == OPTION_TYPE_STRING)
            len += (int)strlen("=<str>");

        len = (len + 3) & ~3;
        if (width < len)
            width = len;
    }
    return width + 4;
}

static void print_option_lines(FILE *stream, const Option *options) {
    int width = option_display_width(options);

    for (const Option *o = options; o && (o->long_name || o->short_name); o++) {
        int pos = fprintf(stream, "    ");
        if (o->short_name)
            pos += fprintf(stream, "-%c", o->short_name);
        if (o->short_name && o->long_name)
            pos += fprintf(stream, ", ");
        if (o->long_name)
            pos += fprintf(stream, "--%s", o->long_name);
        if (o->type == OPTION_TYPE_STRING)
            pos += fprintf(stream, "=<str>");

        if (pos < width)
            fprintf(stream, "%*s%s\n", width - pos, "", o->help);
        else
            fprintf(stream, "\n%*s%s\n", width, "", o->help);
    }
}

static void print_commands(FILE *stream, const Command *commands,
                           size_t command_count) {
    int width = 6;

    for (size_t i = 0; i < command_count; i++) {
        int len = (int)strlen(commands[i].name) + 4;
        if (width < len)
            width = len;
    }
    width += 2;

    for (size_t i = 0; i < command_count; i++) {
        fprintf(stream, "    %s", commands[i].name);
        int pos = 4 + (int)strlen(commands[i].name);
        fprintf(stream, "%*s%s\n", width - pos, "", commands[i].brief);
    }
}

void cli_print_usage(FILE *stream, const Command *commands,
                     size_t command_count, const Option *global_options,
                     const Command *command) {
    (void)commands;
    (void)command_count;
    (void)global_options;

    if (!command) {
        fprintf(stream,
                "Usage: " CTUFF_NAME " [options] <command> [args...]\n");
        return;
    }

    fprintf(stream, "Usage: " CTUFF_NAME " [options] %s", command->name);
    if (command->arg_help && *command->arg_help)
        fprintf(stream, " %s", command->arg_help);
    fputc('\n', stream);
}

void cli_print_help(FILE *stream, const Command *commands, size_t command_count,
                    const Option *global_options, const Command *command) {
    cli_print_usage(stream, commands, command_count, global_options, command);

    if (!command) {
        fprintf(stream, "\nCommands:\n");
        print_commands(stream, commands, command_count);
        fprintf(stream, "\nGlobal options:\n");
        print_option_lines(stream, global_options);
        return;
    }

    fprintf(stream, "\n%s\n", command->brief);
    if (command->options &&
        (command->options[0].long_name || command->options[0].short_name)) {
        fprintf(stream, "\nOptions:\n");
        print_option_lines(stream, command->options);
    }
    fprintf(stream, "\nGlobal options:\n");
    print_option_lines(stream, global_options);
}

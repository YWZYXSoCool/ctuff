#ifndef CTUFF_OPTION_H
#define CTUFF_OPTION_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "error.h"

#define CTUFF_NAME "ctuff"
#define CTUFF_VERSION "0.0.1"

typedef struct {
    int help;
    int version;
    int verbose;
    const char *cc;
    int release;
    int check;
} CliOptions;

typedef struct {
    char *cwd;
    CliOptions opts;
} Global;

typedef enum {
    OPTION_TYPE_FLAG,
    OPTION_TYPE_STRING,
} OptionType;

typedef struct {
    char short_name;
    const char *long_name;
    OptionType type;
    size_t value_offset;
    const char *help;
} Option;

#define OPTION_FLAG(short_name, long_name, field, help)                        \
    {short_name, long_name, OPTION_TYPE_FLAG, offsetof(CliOptions, field), help}
#define OPTION_STRING(short_name, long_name, field, help)                      \
    {short_name, long_name, OPTION_TYPE_STRING, offsetof(CliOptions, field),   \
     help}
#define OPTION_END() {0, NULL, OPTION_TYPE_FLAG, 0, NULL}

typedef struct {
    const Global *global;
    const char *const *args;
    size_t count;
} CommandArgs;

typedef CtuffErr (*CommandHandler)(const CommandArgs *args);

typedef struct {
    const char *name;
    const char *brief;
    const char *arg_help;
    const Option *options;
    size_t min_args;
    size_t max_args;
    int passthrough;
    CommandHandler handler;
} Command;

typedef struct {
    const Command *command;
    CliOptions opts;
    const char **args;
    size_t arg_count;
} ParsedCli;

CtuffErr cli_parse(int argc, const char **argv, const Command *commands,
                   size_t command_count, const Option *global_options,
                   ParsedCli *out);
void cli_free(ParsedCli *parsed);
void cli_print_usage(FILE *stream, const Command *commands,
                     size_t command_count, const Option *global_options,
                     const Command *command);
void cli_print_help(FILE *stream, const Command *commands, size_t command_count,
                    const Option *global_options, const Command *command);

#endif

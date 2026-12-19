#define _CRT_SECURE_NO_WARNINGS

#include <stdio.h>

#include "cli/command.h"
#include "error.h"
#include "log.h"
#include "platform/fs.h"

static const Option global_options[] = {
    OPTION_FLAG('h', "help", help, "show this help message and exit"),
    OPTION_FLAG('v', "version", version, "show version and exit"),
    OPTION_FLAG('V', "verbose", verbose,
                "print executed commands and extra details"),
    OPTION_STRING(0, "cc", cc, "C compiler"),
    OPTION_END(),
};

int main(int argc, const char **argv) {
    if (argc < 2) {
        cli_print_help(stdout, commands, command_count, global_options, NULL);
        return 0;
    }

    global.cwd = get_cwd();
    if (!global.cwd) {
        error("%s\n", ctuff_last_msg());
        return ctuff_exit_code(g_last_err);
    }

    ParsedCli parsed = {0};
    CtuffErr parse_result =
        cli_parse(argc, argv, commands, command_count, global_options, &parsed);
    if (parse_result != CTUFF_OK) {
        error("%s\n", ctuff_last_msg());
        cli_print_usage(stderr, commands, command_count, global_options,
                        parsed.command);
        return ctuff_exit_code(parse_result);
    }

    global.cc = parsed.opts.cc;
    global.verbose = parsed.opts.verbose;
    g_log_verbose = parsed.opts.verbose;

    CtuffErr result = CTUFF_OK;

    if (parsed.opts.help) {
        cli_print_help(stdout, commands, command_count, global_options,
                       parsed.command);
    } else if (parsed.opts.version) {
        printf(CTUFF_NAME " v" CTUFF_VERSION "\n");
    } else if (!parsed.command) {
        cli_print_help(stdout, commands, command_count, global_options, NULL);
    } else {
        CommandArgs args = {&parsed.opts, parsed.args, parsed.arg_count};
        result = parsed.command->handler(&args);
        if (result != CTUFF_OK && g_last_err != CTUFF_OK)
            error("%s\n", ctuff_last_msg());
    }

    cli_free(&parsed);
    return ctuff_exit_code(result);
}

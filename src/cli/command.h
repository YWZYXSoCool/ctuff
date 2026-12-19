#ifndef CTUFF_COMMAND_H
#define CTUFF_COMMAND_H

#include "cli/option.h"
#include "error.h"

typedef struct {
    char *cwd;
    const char *cc;
    int verbose;
} Global;

extern Global global;
extern int g_log_verbose;

extern Command commands[];
extern size_t command_count;

CtuffErr new_handler(const CommandArgs *args);
CtuffErr init_handler(const CommandArgs *args);

#endif

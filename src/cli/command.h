#ifndef CTUFF_COMMAND_H
#define CTUFF_COMMAND_H

#include "cli/option.h"
#include "error.h"

extern int g_log_verbose;

extern Command commands[];
extern size_t command_count;

CtuffErr new_handler(const CommandArgs *args);
CtuffErr init_handler(const CommandArgs *args);

#endif

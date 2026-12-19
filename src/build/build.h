#ifndef CTUFF_BUILD_H
#define CTUFF_BUILD_H

#include "cli/option.h"
#include "error.h"

CtuffErr ctuff_build(const Global *global, int use_release, char **artifact);

#endif

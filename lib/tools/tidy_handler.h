#pragma once

#include <stddef.h>

// Limits of the functions (defaults in config.h)
void TidySetLimits(size_t max_lines, size_t max_args);

// Check only. Number of problems found
int TidyTree(const char *folder);

// Fix include guards, #endif comments and final newline, report the others
// Number of problems left
int TidyTreeFix(const char *folder);

// After a check : problems left which --fix can / can't repair
size_t TidyLastFixable(void);
size_t TidyLastUnfixable(void);

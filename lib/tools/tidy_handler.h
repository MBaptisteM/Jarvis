#ifndef TIDY_HANDLER_H
#define TIDY_HANDLER_H

#include <stddef.h>

// Limits of the functions (defaults in config.h)
void TidySetLimits(int max_lines, int max_args);

// Check only. Number of problems found
int TidyTree(const char *folder);

// Fix safe problems, returns remaining count
int TidyTreeFix(const char *folder);

// After a check : problems left which --fix can / can't repair
size_t TidyLastFixable(void);
size_t TidyLastUnfixable(void);

#endif /* TIDY_HANDLER_H */

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "choice.h"
#include "config.h"
#include "tidy_handler.h"
#include "ui.h"

#define USAGE                                                                  \
    "Usage: jarvis tidy [-f | --fix] [--max-lines <n>] [--max-args <n>] "      \
    "[<path> | -p <path>]"

// Value of "name <n>" or "name=<n>", NULL if argv[*k] is not this option
static const char *__LimitValue(int argc, char *argv[], int *k,
                                const char *name)
{
    size_t length = strlen(name);
    if (strncmp(argv[*k], name, length) != 0)
        return NULL;
    if (argv[*k][length] == '=')
        return argv[*k] + length + 1;
    if (argv[*k][length] != '\0')
        return NULL;
    if (*k + 1 >= argc)
        errx(EXIT_FAILURE, "ERROR The option %s needs a value\n" USAGE, name);
    return argv[++(*k)];
}

static int __ParseLimit(const char *value)
{
    int limit;
    if (ParseTidyLimit(value, &limit) != EXIT_SUCCESS)
        errx(EXIT_FAILURE, "ERROR \"%s\" is not a number from 1 to %d\n" USAGE,
             value, TIDY_LIMIT_MAX);
    return limit;
}

// Offer to fix problems, returns remaining count
static int __OfferFix(const char *path, int problems)
{
    if (problems <= 0 || TidyLastFixable() == 0 || !isatty(STDIN_FILENO))
        return problems;

    UiQuestion("Fix automatically what can be fixed (include guard names, "
               "#endif comments, final newline) ?");

    const char *options[] = { "No, leave the files as they are",
                              "Yes, fix what can be fixed" };

    if (ChoiceMCQ(options, 2) != 1)
        return problems;

    return TidyTreeFix(path);
}

int main(int argc, char *argv[])
{
    const char *path = ".";
    int path_given = 0;
    int fix = 0;
    int max_lines = 0; // 0 : setting of the root repository
    int max_args = 0;

    for (int k = 1; k < argc; k++)
    {
        const char *value = argv[k];

        if (strcmp(argv[k], "-f") == 0 || strcmp(argv[k], "--fix") == 0)
        {
            fix = 1;
            continue;
        }

        const char *limit;
        if ((limit = __LimitValue(argc, argv, &k, "--max-lines")) != NULL)
        {
            max_lines = __ParseLimit(limit);
            continue;
        }
        if ((limit = __LimitValue(argc, argv, &k, "--max-args")) != NULL)
        {
            max_args = __ParseLimit(limit);
            continue;
        }

        if (strcmp(argv[k], "-p") == 0 || strcmp(argv[k], "--path") == 0)
        {
            if (k + 1 >= argc)
                errx(EXIT_FAILURE, "ERROR The option %s needs a value\n" USAGE,
                     argv[k]);
            value = argv[++k];
        }
        else if (strncmp(argv[k], "--path=", 7) == 0)
            value = argv[k] + 7;
        else if (argv[k][0] == '-' && argv[k][1] != '\0')
            errx(EXIT_FAILURE, "ERROR Unknown option %s\n" USAGE, argv[k]);

        if (path_given)
            errx(EXIT_FAILURE, "ERROR Only one path can be given\n" USAGE);
        if (value[0] == '\0')
            errx(EXIT_FAILURE, "ERROR The path is empty\n" USAGE);

        path = value;
        path_given = 1;
    }

    struct stat info;
    if (stat(path, &info) != 0)
    {
        UiError("%s does not exist.", path);
        return EXIT_FAILURE;
    }
    if (!S_ISDIR(info.st_mode))
    {
        UiError("%s is not a folder.", path);
        return EXIT_FAILURE;
    }

    TidySetLimits(max_lines ? max_lines : GetTidyMaxLines(),
                  max_args ? max_args : GetTidyMaxArgs());

    int problems = fix ? TidyTreeFix(path) : __OfferFix(path, TidyTree(path));
    return problems == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
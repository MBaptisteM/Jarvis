#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "root_repo.h"
#include "ui.h"

#define REPO_MARK "[repo]"
#define REPO_COLOR "\033[1;34m"
#define NO_COLOR_CODE "\033[0m"

typedef struct
{
    size_t folders;
    size_t repos;
    size_t files;
} Count;

static int use_color = 0;

// Folder with .git (folder, or file for submodules)
static int __IsRepo(const char *path)
{
    char *git = NULL;
    if (asprintf(&git, "%s/.git", path) < 0)
        UiErr(EXIT_FAILURE, "ERROR Not enough memory");

    struct stat info;
    int found = lstat(git, &info) == 0;
    free(git);
    return found;
}

// Skip hidden entries, like tree
static int __IsVisible(const struct dirent *entry)
{
    return entry->d_name[0] != '.';
}

static void __PrintRepo(const char *name)
{
    if (use_color)
        printf(REPO_COLOR "%s" NO_COLOR_CODE " " REPO_MARK "\n", name);
    else
        printf("%s " REPO_MARK "\n", name);
}

static void __PrintLink(const char *name, const char *path)
{
    char target[4096];
    ssize_t length = readlink(path, target, sizeof(target) - 1);
    target[length < 0 ? 0 : length] = '\0';
    printf("%s -> %s\n", name, target);
}

static void __ListFolder(const char *path, const char *prefix, Count *count);

// Print one entry, enter it only if plain folder
static void __ListEntry(const char *path, const char *name, const char *prefix,
                        Count *count)
{
    struct stat info;
    if (lstat(path, &info) != 0 || (!S_ISDIR(info.st_mode)
                                    && !S_ISLNK(info.st_mode)))
    {
        printf("%s\n", name);
        count->files++;
    }
    else if (S_ISLNK(info.st_mode))
    {
        __PrintLink(name, path);
        count->files++;
    }
    else if (__IsRepo(path))
    {
        __PrintRepo(name);
        count->repos++;
    }
    else
    {
        printf("%s\n", name);
        count->folders++;
        __ListFolder(path, prefix, count);
    }
}

// Print content of folder as tree branches
static void __ListFolder(const char *path, const char *prefix, Count *count)
{
    struct dirent **entries = NULL;
    int size = scandir(path, &entries, __IsVisible, versionsort);
    if (size < 0)
    {
        printf("%s└── [cannot open folder]\n", prefix);
        return;
    }

    for (int i = 0; i < size; i++)
    {
        int last = i == size - 1;
        char *child = NULL;
        char *child_prefix = NULL;
        if (asprintf(&child, "%s/%s", path, entries[i]->d_name) < 0
            || asprintf(&child_prefix, "%s%s", prefix,
                        last ? "    " : "│   ")
                < 0)
            UiErr(EXIT_FAILURE, "ERROR Not enough memory");

        printf("%s%s", prefix, last ? "└── " : "├── ");
        __ListEntry(child, entries[i]->d_name, child_prefix, count);

        free(child);
        free(child_prefix);
        free(entries[i]);
    }
    free(entries);
}

// Root repository path, exit if none
static char *__RootPath(void)
{
    char *root = RootFind();
    if (root == NULL)
        UiErrx(EXIT_FAILURE,
               "ERROR No root repository found, give a folder : jarvis list "
               "<path>");

    size_t length = strlen(root);
    while (length > 1 && root[length - 1] == '/')
        root[--length] = '\0';
    return root;
}

// Folder asked by the arguments, NULL for root
static const char *__ParseArguments(int argc, char *argv[])
{
    const char *path = NULL;
    for (int k = 1; k < argc; k++)
    {
        const char *value = argv[k];
        if (strcmp(value, "-p") == 0 || strcmp(value, "--path") == 0)
        {
            if (++k >= argc)
                UiErrx(EXIT_FAILURE, "ERROR The option %s needs a value",
                       value);
            value = argv[k];
        }
        else if (strncmp(value, "--path=", 7) == 0)
            value += 7;
        else if (value[0] == '-')
            UiErrx(EXIT_FAILURE, "ERROR Unknown option %s (use -p/--path)",
                   value);

        if (value[0] == '\0')
            UiErrx(EXIT_FAILURE, "ERROR The path is empty");
        if (path != NULL)
            UiErrx(EXIT_FAILURE, "ERROR Only one folder can be listed");
        path = value;
    }

    if (path != NULL && strcasecmp(path, "root") == 0)
        return NULL;
    return path;
}

// Same folder as root repository ?
static int __IsRoot(const struct stat *folder)
{
    char *root = RootFind();
    struct stat info;
    int same = root != NULL && stat(root, &info) == 0
        && info.st_dev == folder->st_dev && info.st_ino == folder->st_ino;
    free(root);
    return same;
}

int main(int argc, char *argv[])
{
    const char *asked = __ParseArguments(argc, argv);
    char *root = asked == NULL ? __RootPath() : NULL;
    const char *start = asked == NULL ? root : asked;

    struct stat info;
    if (stat(start, &info) != 0 || !S_ISDIR(info.st_mode))
        UiErrx(EXIT_FAILURE, "ERROR %s is not an existing folder", start);

    use_color = isatty(STDOUT_FILENO) && getenv("NO_COLOR") == NULL;

    Count count = { 0, 0, 0 };

    if (__IsRepo(start) && !__IsRoot(&info))
    {
        __PrintRepo(start);
        count.repos++;
    }
    else
    {
        printf("%s\n", start);
        __ListFolder(start, "", &count);
    }

    printf("\n%zu folder%s, %zu repositor%s, %zu file%s\n", count.folders,
           count.folders == 1 ? "" : "s", count.repos,
           count.repos == 1 ? "y" : "ies", count.files,
           count.files == 1 ? "" : "s");

    free(root);
    return EXIT_SUCCESS;
}

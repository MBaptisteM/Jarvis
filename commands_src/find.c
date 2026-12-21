#include "find.h"

// Root repository path (malloc'd), exits when there is none
static char *__RequireRoot(void)
{
    char *root = RootFind();
    if (root == NULL)
        errx(EXIT_FAILURE,
             "ERROR Impossible to find the root repository (did you clone "
             "anything yet?)");
    return root;
}

// Join a parent folder (as returned by FindFileBFS) and a folder name
static char *__JoinFound(const char *parent, const char *name)
{
    size_t size = strlen(parent) + strlen(name) + 2;
    char *path = malloc(size);
    if (path == NULL)
        err(EXIT_FAILURE, "malloc");
    snprintf(path, size, "%s/%s", parent, name);
    return path;
}

int main(int argc, char *argv[])
{
    // Case no argument, or "root": print the url of the root repository
    if (argc < 2 || strcasecmp(argv[1], "root") == 0)
    {
        __FindRoot();
        return EXIT_SUCCESS;
    }

    // Case current: find the repository saved as "current" in the logs
    if (IsCurrentKeyword(argv[1]))
    {
        __FindCurrent();
        return EXIT_SUCCESS;
    }

    // Case a specific git repo (already cloned, or an EPITA url not yet
    // registered), or a keyword to look for in repo titles
    __FindRepository(argv[1]);

    return EXIT_SUCCESS;
}

// Find and print the path of the root repository (saved as "main_path"
// in the info files)
void __FindRoot(void)
{
    char *main_folder_path = __RequireRoot();

    __TrimTrailing(main_folder_path);

    printf("%s\n", main_folder_path);

    free(main_folder_path);
}

// Strip trailing '\n', '\r', spaces or tabs that might have slipped into a
// value read from the info files
void __TrimTrailing(char *str)
{
    size_t len = strlen(str);
    while (len > 0
           && (str[len - 1] == '\n' || str[len - 1] == '\r'
               || str[len - 1] == ' ' || str[len - 1] == '\t'))
    {
        str[len - 1] = 0;
        len--;
    }
}

// Find and print the path of the repository saved as "current"
// ("current" can be stored either as an absolute path, or as a path
// relative to the root repository, i.e. "main_path")
void __FindCurrent(void)
{
    char *main_folder_path = __RequireRoot();

    __TrimTrailing(main_folder_path);

    char *current_value;
    if (ReadInfo("current", &current_value))
    {
        free(main_folder_path);
        errx(EXIT_FAILURE,
             "ERROR Trying to find the current repository but no current "
             "repository found");
    }

    __TrimTrailing(current_value);

    char *path;
    if (current_value[0] == '/')
    {
        // Already an absolute path
        path = current_value;
    }
    else
    {
        // Relative to the root repository
        size_t main_len = strlen(main_folder_path);
        int need_slash =
            (main_len > 0 && main_folder_path[main_len - 1] != '/');

        size_t size_path =
            main_len + strlen(current_value) + (need_slash ? 2 : 1);
        path = malloc(size_path);
        if (path == NULL)
        {
            free(current_value);
            free(main_folder_path);
            err(EXIT_FAILURE, "malloc");
        }
        snprintf(path, size_path, "%s%s%s", main_folder_path,
                 need_slash ? "/" : "", current_value);

        free(current_value);
    }

    // Get the repo name from the path, used as a fallback if it moved
    char repo_name[SIZE_OF_STRING];
    int i = 0;
    char *c = path;
    while (*c != 0)
    {
        if (*c != '/')
            repo_name[i++] = *c;
        else
            i = 0;
        c++;
    }
    repo_name[i] = 0;

    // Get the path again if the folder moved
    if (access(path, F_OK) != 0)
    {
        free(path);
        path = FindFileBFS(repo_name);

        if (path == NULL)
        {
            free(main_folder_path);
            errx(EXIT_FAILURE,
                 "ERROR Impossible to find the current repository %s locally "
                 "(try to re-clone it)",
                 repo_name);
        }

        // FindFileBFS returns the parent folder of what was found
        char *parent_path = path;
        path = __JoinFound(parent_path, repo_name);
        free(parent_path);

        // Keep the current repository up to date in the logs
        WriteInfo("current", path);
    }

    printf("%s\n", path);

    free(path);
    free(main_folder_path);
}

// Find a specific repository, in three steps :
// 1. repo_arg is a git remote already registered in the info files (same
//    lookup pattern as __PullRepository in pull.c)
// 2. repo_arg looks like an EPITA git url, but isn't registered under this
//    exact key yet -> recompute its expected place in the arborescence
// 3. repo_arg is not a git remote at all -> treat it as a keyword and search
//    it inside every repo title
void __FindRepository(char *repo_arg)
{
    char *repo_name;

    // Case 1: repo_arg is a git url already registered in the info files
    if (IsEpitaUrl(repo_arg) && ReadInfo(repo_arg, &repo_name) == 0)
    {
        __TrimTrailing(repo_name);

        char *root = __RequireRoot();
        char *repo_path = LocateRepository(root, repo_arg, repo_name);
        if (repo_path == NULL)
            errx(EXIT_FAILURE,
                 "ERROR Impossible to find the repository %s locally (try "
                 "to re-clone it)",
                 repo_name);
        printf("%s\n", repo_path);

        free(repo_path);
        free(repo_name);
        free(root);
        return;
    }

    // Case 2: repo_arg looks like an EPITA git url (e.g. not yet cloned
    // under this exact key, or the info file entry got lost) -> recompute
    // its expected place in the arborescence instead of a useless full-url
    // keyword search
    if (IsEpitaUrl(repo_arg))
    {
        __FindEpitaUrlInTree(repo_arg);
        return;
    }

    // Case 3: repo_arg is not a git remote at all, treat it as a keyword
    // and search it inside every repo title
    __FindByKeyword(repo_arg);
}

// Url not registered : look in its course folder for its folder name
void __FindEpitaUrlInTree(char *url)
{
    char *root = __RequireRoot();

    char folder[SIZE_OF_STRING];
    CourseFolder(url, folder, sizeof(folder));

    char *target = __JoinFound(root, folder);
    free(root);
    size_t length = strlen(target);
    while (length > 1 && target[length - 1] == '/')
        target[--length] = '\0';

    if (access(target, F_OK) != 0)
        errx(EXIT_FAILURE,
             "ERROR Impossible to find the %s folder, this repository doesn't "
             "seem to have been cloned yet.",
             target);

    int found_any = 0;
    CourseId id;
    if (ParseCourseId(url, &id) == EXIT_SUCCESS)
    {
        DIR *dir = opendir(target);
        struct dirent *entry;
        while (dir != NULL && (entry = readdir(dir)) != NULL)
        {
            if (!IsCourseFolder(entry->d_name, &id))
                continue;
            char *path = __JoinFound(target, entry->d_name);
            if (IsDirectory(path))
            {
                printf("%s\n", path);
                found_any = 1;
            }
            free(path);
        }
        if (dir != NULL)
            closedir(dir);
    }

    // Not renamed : the folder keeps the name of the git repository
    if (!found_any)
    {
        const char *last = strrchr(url, '/');
        last = last == NULL ? url : last + 1;
        char name[SIZE_OF_STRING];
        snprintf(name, sizeof(name), "%s", last);
        size_t name_length = strlen(name);
        if (name_length > 4 && strcmp(name + name_length - 4, ".git") == 0)
            name[name_length - 4] = '\0';
        __SearchTree(target, name, &found_any);
    }

    if (!found_any)
        UiWarning("Impossible to find this repository's title in %s (it "
                  "might not be cloned yet, or the tree structure is "
                  "unexpected).",
                  target);
    free(target);
}

// Search every repo title for "word" as a case-insensitive substring,
// printing the path of every match. The search is strictly bounded to the
// children of the root repository (main_path) - it never looks outside of it.
void __FindByKeyword(char *word)
{
    char *main_folder_path = __RequireRoot();

    __TrimTrailing(main_folder_path);

    // Fail loudly instead of silently if the recorded root doesn't exist
    // anymore, instead of just printing a confusing "not found" at the end
    if (access(main_folder_path, F_OK) != 0)
        errx(EXIT_FAILURE,
             "ERROR The root repository %s doesn't exist (anymore), check your "
             "Jarvis setup.",
             main_folder_path);

    int found_any = 0;
    __SearchTree(main_folder_path, word, &found_any);

    if (!found_any)
        UiWarning("No repository title contains \"%s\" (searched from %s).",
                  word, main_folder_path);

    free(main_folder_path);
}

// Case-insensitive substring search: is "word" contained in "haystack" ?
int __ContainsWord(const char *haystack, const char *word)
{
    size_t len_haystack = strlen(haystack);
    size_t len_word = strlen(word);

    if (len_word == 0 || len_word > len_haystack)
        return 0;

    for (size_t i = 0; i + len_word <= len_haystack; i++)
    {
        size_t j = 0;
        while (j < len_word
               && tolower((unsigned char)haystack[i + j])
                   == tolower((unsigned char)word[j]))
            j++;

        if (j == len_word)
            return 1;
    }

    return 0;
}

// Recursively walk the tree starting at "path", printing the path of every
// folder
void __SearchTree(const char *path, const char *word, int *found_any)
{
    DIR *dir = opendir(path);
    if (dir == NULL)
        return;

    struct dirent *entry;
    struct stat info;

    while ((entry = readdir(dir)) != NULL)
    {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0
            || strcmp(entry->d_name, ".git") == 0)
            continue;

        // Build the child path, avoiding a double '/' when "path" already ends
        // with one
        size_t path_len = strlen(path);
        int need_slash = (path_len > 0 && path[path_len - 1] != '/');

        size_t size_full_path =
            path_len + strlen(entry->d_name) + (need_slash ? 2 : 1);
        char full_path[size_full_path];
        snprintf(full_path, size_full_path, "%s%s%s", path,
                 need_slash ? "/" : "", entry->d_name);

        if (stat(full_path, &info) != 0 || !S_ISDIR(info.st_mode))
            continue;

        if (__ContainsWord(entry->d_name, word))
        {
            printf("%s\n", full_path);
            (*found_any) = 1;
            continue;
        }

        __SearchTree(full_path, word, found_any);
    }

    closedir(dir);
}
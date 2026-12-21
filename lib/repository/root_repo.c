#include "root_repo.h"

#include <err.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "choice.h"
#include "config.h"
#include "info_file.h"
#include "install_handler.h"
#include "tree_structure.h"
#include "ui.h"

#define ROOT_SEARCH_DEPTH 3
#define MAIN_PATH_KEY "main_path"

// Number of submodules cloned at the same time : JARVIS_JOBS, 8 by default
static unsigned __CloneJobs(void)
{
    const char *value = getenv("JARVIS_JOBS");
    if (value == NULL || value[0] == '\0')
        return 8;

    char *end = NULL;
    long jobs = strtol(value, &end, 10);
    if (*end != '\0' || jobs < 1)
        return 8;
    return jobs > 64 ? 64 : (unsigned)jobs;
}

// printf into a new string
static char *__Format(const char *format, ...)
    __attribute__((format(printf, 1, 2)));

static char *__Format(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    char *text = NULL;
    if (vasprintf(&text, format, args) < 0)
        err(EXIT_FAILURE, "vasprintf");
    va_end(args);
    return text;
}

// Run a shell command, 1 on success. The command is freed
static int __Run(char *command)
{
    fflush(stdout);
    fflush(stderr);
    int result = system(command);
    free(command);
    return result == 0;
}

static int __HasGit(const char *path)
{
    char *git_path = __Format("%s/.git", path);
    int result = access(git_path, F_OK) == 0;
    free(git_path);
    return result;
}

// "path" or "path/EPITA-TPs" when it is a repository, ending with '/'
static char *__Normalize(const char *path)
{
    size_t length = strlen(path);
    while (length > 1 && path[length - 1] == '/')
        length--;

    char *direct = __Format("%.*s", (int)length, path);
    char *nested = __Format("%s/%s", direct, ROOT_REPO_NAME);
    char *root = NULL;
    if (__HasGit(direct))
        root = __Format("%s/", direct);
    else if (__HasGit(nested))
        root = __Format("%s/", nested);
    free(direct);
    free(nested);
    return root;
}

// Save the root path found for a candidate folder, NULL if not a root
static char *__Register(char *candidate)
{
    char *root = __Normalize(candidate);
    free(candidate);
    if (root != NULL)
        WriteInfo(MAIN_PATH_KEY, root);
    return root;
}

// Repository found by name under a parent folder (freed)
static char *__RegisterInParent(char *parent)
{
    if (parent == NULL)
        return NULL;
    char *candidate = __Format("%s/%s", parent, ROOT_REPO_NAME);
    free(parent);
    return __Register(candidate);
}

char *RootFind(void)
{
    char *stored = NULL;
    if (ReadInfo(MAIN_PATH_KEY, &stored) == EXIT_SUCCESS && stored != NULL)
    {
        char *root = __Normalize(stored);
        if (root != NULL)
        {
            if (strcmp(root, stored) != 0)
                WriteInfo(MAIN_PATH_KEY, root);
            free(stored);
            return root;
        }
        free(stored);
    }

    char *root = __RegisterInParent(
        FindRootRepoNear(ROOT_REPO_NAME, ROOT_SEARCH_DEPTH));

    // EPITA : persistent folder, may be a link the search does not follow
    const char *home = getenv("HOME");
    if (root == NULL && home != NULL)
        root = __Register(__Format("%s/afs/%s", home, ROOT_REPO_NAME));
    return root;
}

int RootHasBackup(const char *root)
{
    return __Run(__Format(
        "git -C \"%s\" remote get-url origin >/dev/null 2>&1", root));
}

// Try to detect the currently connected GitHub account by parsing the
// greeting ssh sends back when authenticating over the git protocol.
// Returns a malloc'd string (caller must free), or NULL if it couldn't be
// determined.
static char *__GetGithubUsername(void)
{
    FILE *fp = popen("GIT_SSH_COMMAND='ssh -o StrictHostKeyChecking=no' "
                     "ssh -o StrictHostKeyChecking=no -T git@github.com 2>&1",
                     "r");
    if (fp == NULL)
        return NULL;

    char line[256];
    char *username = NULL;
    while (fgets(line, sizeof(line), fp) != NULL)
    {
        char buffer[256];
        if (sscanf(line, "Hi %255[^!]!", buffer) == 1)
        {
            username = strdup(buffer);
            if (username == NULL)
            {
                pclose(fp);
                err(EXIT_FAILURE, "strdup");
            }
            break;
        }
    }
    pclose(fp);
    return username;
}

// Check whether a git remote actually exists and is reachable
static int __RemoteRepoExists(const char *url)
{
    size_t cmd_size = strlen(url) + SIZE_OF_STRING;
    char cmd[cmd_size];
    snprintf(cmd, cmd_size,
             "GIT_SSH_COMMAND='ssh -o StrictHostKeyChecking=no' git ls-remote "
             "\"%s\" > /dev/null 2>&1",
             url);
    return system(cmd) == 0;
}

// gh installed, signed in and usable by git. 1 when ready
static int __EnsureGithub(void)
{
    if (InstallPackage("gh", "gh") != 0)
        return 0;

    if (!__Run(__Format("gh auth status >/dev/null 2>&1")))
    {
        UiInfo("Signing in to GitHub (follow the instructions below)...");
        if (!__Run(__Format("gh auth login --hostname github.com "
                            "--git-protocol https --web"))
            || !__Run(__Format("gh auth status >/dev/null 2>&1")))
        {
            UiError("The GitHub authentication failed.");
            return 0;
        }
    }

    return __Run(__Format("gh auth setup-git >/dev/null 2>&1"));
}

// Write a file of the new root, existing one kept
static int __WriteIfMissing(const char *root, const char *name,
                            const char *content)
{
    char *path = __Format("%s/%s", root, name);
    int result = 1;
    if (access(path, F_OK) != 0)
    {
        FILE *file = fopen(path, "w");
        result = file != NULL && fputs(content, file) >= 0;
        if (file != NULL && fclose(file) != 0)
            result = 0;
    }
    free(path);
    return result;
}

static int __InitRepository(const char *root)
{
    // "git init -b" does not exist in old versions of git
    return __HasGit(root)
        || __Run(__Format("mkdir -p \"%s\" && { git -C \"%s\" init -q -b "
                          "main 2>/dev/null || git -C \"%s\" init -q; }",
                          root, root, root));
}

// First commit : README, .gitignore and settings
static int __Populate(const char *root)
{
    if (!__InitRepository(root)
        || !__WriteIfMissing(root, "README.md",
                             "All the TPs cloned with Jarvis\n")
        || !__WriteIfMissing(root, ".gitignore",
                             "# This file should be filled depending on your "
                             "Tps language\n**/.git\n")
        || ConfigCreate(root) != EXIT_SUCCESS)
        return 0;

    // A default identity is used only when git has none
    return __Run(__Format(
        "cd \"%s\" && git add -f -- README.md .gitignore .jarvis_config && "
        "{ git diff --cached --quiet || { if git config user.email "
        ">/dev/null; then git commit -q -m \"Initial commit\"; else "
        "git -c user.name=Jarvis -c user.email=jarvis@localhost commit -q "
        "-m \"Initial commit\"; fi; }; }",
        root));
}

// Url of the root repository reachable with ssh (malloc'd), else NULL
static char *__SshRemote(void)
{
    char *username = __GetGithubUsername();
    if (username == NULL)
        return NULL;

    char *url = __Format("git@github.com:%s/%s.git", username, ROOT_REPO_NAME);
    free(username);
    if (!__RemoteRepoExists(url))
    {
        free(url);
        return NULL;
    }
    return url;
}

// Clone the existing GitHub repository, or create it and link the folder
static int __LinkGithub(const char *root)
{
    char *url = __SshRemote();
    if (url != NULL)
    {
        UiInfo("Cloning the root repository:\n%s", url);
        int cloned = __Run(__Format("git clone \"%s\" \"%s\"", url, root));
        free(url);
        return cloned;
    }

    if (!__EnsureGithub())
        return 0;

    if (__Run(__Format("gh repo view \"%s\" >/dev/null 2>&1",
                       ROOT_REPO_NAME)))
    {
        UiInfo("Cloning your GitHub repository %s...", ROOT_REPO_NAME);
        return __Run(__Format("gh repo clone \"%s\" \"%s\"", ROOT_REPO_NAME,
                              root));
    }

    UiInfo("Creating the private GitHub repository %s...", ROOT_REPO_NAME);
    return __Populate(root)
        && __Run(__Format("gh repo create \"%s\" --private "
                          "--source=\"%s\" --remote=origin",
                          ROOT_REPO_NAME, root));
}

// Root linked to GitHub and pushed. 0 on any failure
static int __CreateWithBackup(const char *root)
{
    if (!__LinkGithub(root) || !RootHasBackup(root))
        return 0;

    // Empty GitHub repository : give it a first commit
    if (!__Run(__Format("git -C \"%s\" rev-parse -q --verify HEAD "
                        ">/dev/null 2>&1",
                        root))
        && !__Populate(root))
        return 0;

    // Also checks that this account can write on the repository
    if (!__Run(__Format("git -C \"%s\" push -q -u origin HEAD", root)))
        return 0;

    if (!__Run(__Format("GIT_SSH_COMMAND='ssh -o StrictHostKeyChecking=no' "
                        "git -C \"%s\" submodule update --init --recursive "
                        "--jobs %u",
                        root, __CloneJobs())))
        UiWarning("Some repositories could not be downloaded, run 'jarvis "
                  "pull' to try again.");
    return 1;
}

// Remove only what a failed creation added
static void __Rollback(const char *root, int existed, int had_git)
{
    if (!existed)
        __Run(__Format("rm -rf -- \"%s\"", root));
    else if (!had_git)
        __Run(__Format("rm -rf -- \"%s/.git\"", root));
}

// 1 : backups | 0 : local only | -1 : no answer
static int __AskBackup(const char *root)
{
    UiQuestion("A new root repository will be created in:\n%s\n\n"
               "Do you want to enable backups ? The repository is then "
               "connected to your GitHub repository %s (created if needed). "
               "This is only asked now.",
               root, ROOT_REPO_NAME);
    const char *options[] = { "Yes, enable backups (connect to GitHub now)",
                              "No, keep it on this computer only" };
    int choice = ChoiceMCQ(options, 2);
    return choice < 0 ? -1 : choice == 0;
}

static int __AskRetry(void)
{
    UiError("The root repository could not be connected to GitHub (see the "
            "messages above).");
    const char *options[] = { "Try again",
                              "Cancel (the root repository is not created)" };
    return ChoiceMCQ(options, 2) == 0;
}

// Create "root" as chosen by the user. 1 on success
static int __Build(const char *root)
{
    int backup = __AskBackup(root);
    if (backup < 0)
        return 0;

    int existed = access(root, F_OK) == 0;
    int had_git = __HasGit(root);
    do
    {
        if (backup ? __CreateWithBackup(root) : __Populate(root))
            return 1;
        __Rollback(root, existed, had_git);
    } while (backup && __AskRetry());

    return 0;
}

// Current folder, or the persistent home when inside a git repository
static char *__CreationFolder(void)
{
    const char *home = getenv("HOME");
    if (home != NULL
        && __Run(__Format("git rev-parse --is-inside-work-tree 2>/dev/null "
                          "| grep -qx true")))
    {
        char *afs = __Format("%s/afs", home);
        if (IsDirectory(afs))
            return afs;
        free(afs);
        return __Format("%s", home);
    }

    char *cwd = getcwd(NULL, 0);
    if (cwd == NULL)
        err(EXIT_FAILURE, "getcwd");
    return cwd;
}

static char *__Create(void)
{
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO))
    {
        UiError("There is no root repository yet. Run 'jarvis auth' in a "
                "terminal to create it.");
        return NULL;
    }

    char *parent = __CreationFolder();
    char *path = __Format("%s/%s", parent, ROOT_REPO_NAME);
    free(parent);

    if (!__Build(path))
    {
        UiWarning("The root repository was not created.");
        free(path);
        return NULL;
    }

    char *root = __Register(path);
    if (root == NULL)
        return NULL;
    WriteInfo("current", root);

    int backup = RootHasBackup(root);
    UiSuccess("Root repository ready (backups %s) at:\n%s",
              backup ? "enabled" : "disabled", root);
    if (!backup && getenv("HOME") != NULL)
    {
        // EPITA : only ~/afs survives a reboot
        char *afs = __Format("%s/afs", getenv("HOME"));
        char *inside = __Format("%s/", afs);
        if (IsDirectory(afs) && strncmp(root, inside, strlen(inside)) != 0)
            UiWarning("This folder is outside ~/afs and backups are disabled "
                      ": it will be lost at the next reboot.");
        free(afs);
        free(inside);
    }
    return root;
}

char *RootEnsure(void)
{
    char *root = RootFind();
    if (root != NULL)
        return root;

    // Deeper search before creating a second one
    root = __RegisterInParent(FindFileBFS(ROOT_REPO_NAME));
    return root != NULL ? root : __Create();
}

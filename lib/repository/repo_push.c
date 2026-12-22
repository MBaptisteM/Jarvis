#include "repo_push.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "config.h"
#include "info_file.h"
#include "root_repo.h"
#include "tree_structure.h"
#include "ui.h"

void CleanupOnExit(void)
{
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;

    if (isatty(STDIN_FILENO) && system("stty sane") == -1)
        errx(EXIT_FAILURE, "ERROR Impossible to reset the terminal");
}

// Add missing gitlinks to .gitmodules (paths read once)
static const char *HEAL_SUBMODULES_SCRIPT =
    "registered=$(git config -f .gitmodules --get-regexp "
    "'^submodule\\..*\\.path$' 2>/dev/null | sed 's/^[^ ]* //'); "
    "git ls-files --stage | awk -F'\\t' '$1 ~ /^160000/ {print $2}' | "
    "while IFS= read -r p; do "
    "case \"\n$registered\n\" in *\"\n$p\n\"*) continue;; esac; "
    "url=''; "
    "if [ -e \"$p/.git\" ]; then "
    "url=$(git -C \"$p\" remote get-url origin 2>/dev/null); fi; "
    "if [ -n \"$url\" ]; then "
    "echo \"Jarvis: registering submodule $p in .gitmodules\"; "
    "git config -f .gitmodules \"submodule.$p.path\" \"$p\" && "
    "git config -f .gitmodules \"submodule.$p.url\" \"$url\" && "
    "git add .gitmodules && git submodule --quiet init -- \"$p\"; "
    "else "
    "echo \"Jarvis: removing orphan submodule entry $p (no url, no git "
    "repo)\"; "
    "git rm --cached -q -f -- \"$p\"; "
    "fi; done; true";

int HealSubmodules(const char *repo_path)
{
    int previous = -1;
    if (repo_path != NULL)
    {
        previous = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (previous < 0 || chdir(repo_path) != 0)
        {
            if (previous >= 0)
                close(previous);
            return -1;
        }
    }

    int result = system(HEAL_SUBMODULES_SCRIPT);

    if (previous >= 0)
    {
        if (fchdir(previous) != 0)
            result = -1;
        close(previous);
    }
    return result == 0 ? 0 : -1;
}

// Steps report errors, never exit

static void __AddOneToTag(char **tag)
{
    char *c = *tag;

    char stubborn[SIZE_OF_STRING] = "";

    int i = 0;
    char num_str[SIZE_OF_STRING];
    while (*c != 0)
    {
        if (*c != '-')
        {
            num_str[i++] = *c;
        }
        else
        {
            num_str[i] = 0;
            i = 0;
            strcat(stubborn, num_str);
            strcat(stubborn, "-");
        }

        c++;
    }
    num_str[i] = 0;

    i = 0;

    int num = 0;
    while (num_str[i] != 0)
    {
        num = num * 10 + num_str[i++] - '0';
    }
    num++;

    snprintf(*tag, strlen(stubborn) + log10(num) + 2, "%s%d", stubborn, num);
}

// Run "git <argv>" without a shell. EXIT_SUCCESS if git succeeded.
static int __RunGit(char *const argv[], int quiet)
{
    fflush(stdout);
    fflush(stderr);

    pid_t pid = fork();
    if (pid < 0)
        return EXIT_FAILURE;
    if (pid == 0)
    {
        if (quiet)
        {
            int null_fd = open("/dev/null", O_WRONLY);
            if (null_fd >= 0)
            {
                dup2(null_fd, STDOUT_FILENO);
                dup2(null_fd, STDERR_FILENO);
            }
        }
        execvp("git", argv);
        _exit(127);
    }

    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            return EXIT_FAILURE;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? EXIT_SUCCESS
                                                         : EXIT_FAILURE;
}

// First output line, EXIT_SUCCESS if not empty
static int __FirstLine(const char *command, char *buffer, size_t size)
{
    FILE *pipe = popen(command, "r");
    if (pipe == NULL)
        return EXIT_FAILURE;

    int has_output = fgets(buffer, (int)size, pipe) != NULL;
    int result = pclose(pipe);
    if (!has_output || result != 0)
        return EXIT_FAILURE;

    buffer[strcspn(buffer, "\r\n")] = '\0';
    return EXIT_SUCCESS;
}

// Unpushed commits count, fails without upstream
static int __UnpushedCommits(long *count)
{
    char line[64];
    if (__FirstLine("git rev-list --count '@{u}..HEAD' 2>/dev/null", line,
                    sizeof(line))
        != EXIT_SUCCESS)
        return EXIT_FAILURE;

    char *end = NULL;
    long value = strtol(line, &end, 10);
    if (end == line || *end != '\0' || value < 0)
        return EXIT_FAILURE;

    *count = value;
    return EXIT_SUCCESS;
}

// Print file list of last commit
static void __ShowCommit(void)
{
    char *show[] = { "git",
                     "--no-pager",
                     "-c",
                     "core.quotepath=false",
                     "show",
                     "-m",
                     "--first-parent",
                     "--name-status",
                     "--format=Commit %h : %s",
                     "HEAD",
                     NULL };
    if (__RunGit(show, 0) != EXIT_SUCCESS)
        UiWarning("Impossible to display the files of the commit.");
}

// -1 : error | 0 : nothing staged | 1 : committed
static int __CommitStaged(const char *label, const char *commit_name)
{
    int staged = system("git diff --cached --quiet");
    if (staged == -1 || !WIFEXITED(staged) || WEXITSTATUS(staged) > 1)
    {
        UiError("Impossible to check the changes of the %s.", label);
        return -1;
    }
    if (WEXITSTATUS(staged) == 0)
        return 0;

    char *commit[] = { "git",
                       "commit",
                       "-q",
                       "-v",
                       "-m",
                       (char *)commit_name,
                       NULL };
    if (__RunGit(commit, 0) != EXIT_SUCCESS)
    {
        UiError("Impossible to commit the %s.", label);
        return -1;
    }
    __ShowCommit();
    return 1;
}

// Push HEAD and check remote, pushed = count or -1
static int __PushHead(const char *label, int force_push, long *pushed)
{
    *pushed = -1;

    if (system("git rev-parse --verify -q HEAD > /dev/null 2>&1") != 0)
        return JARVIS_PUSH_NOTHING;

    long ahead = 0;
    int tracked = __UnpushedCommits(&ahead) == EXIT_SUCCESS;
    if (tracked && ahead == 0)
        return JARVIS_PUSH_NOTHING;

    int result;
    if (tracked)
        result =
            system(force_push ? "git push --force-with-lease" : "git push");
    else
        result =
            system(force_push ? "git push --force-with-lease -u origin HEAD"
                              : "git push -u origin HEAD");
    if (result != 0)
    {
        UiError("Impossible to push the %s (see the git message above). If "
                "the remote has new commits, run 'jarvis pull' first.",
                label);
        return JARVIS_PUSH_FAILED;
    }

    long remaining = -1;
    if (__UnpushedCommits(&remaining) != EXIT_SUCCESS || remaining != 0)
    {
        UiError("git did not report an error, but the %s still has commits "
                "that are not on the remote.",
                label);
        return JARVIS_PUSH_FAILED;
    }

    if (tracked)
        *pushed = ahead;
    return JARVIS_PUSH_PUSHED;
}

// Hint for ignored or empty folders not pushed
#define HINT_MAX_LINES 5
static size_t __CollectLines(const char *command, const char *skip_prefix,
                             char *out, size_t out_size)
{
    FILE *pipe = popen(command, "r");
    if (pipe == NULL)
        return 0;

    size_t count = 0;
    size_t used = strlen(out);
    char line[1024];
    while (fgets(line, sizeof(line), pipe) != NULL)
    {
        line[strcspn(line, "\r\n")] = '\0';
        char *entry = line + (skip_prefix != NULL ? strlen(skip_prefix) : 0);
        if (skip_prefix != NULL
            && strncmp(line, skip_prefix, strlen(skip_prefix)) != 0)
            continue;
        if (strstr(entry, ".git.jarvis-tmp") != NULL || entry[0] == '\0')
            continue;

        if (count < HINT_MAX_LINES)
            used += (size_t)snprintf(out + used,
                                     used < out_size ? out_size - used : 0,
                                     "\n  %s", entry);
        count++;
    }
    pclose(pipe);
    return count;
}

static void __HintUntrackedContent(void)
{
    char empty[2048] = "";
    char ignored[2048] = "";

    size_t empty_count = __CollectLines(
        "find . -name .git -prune -o -type d -empty -print 2>/dev/null", NULL,
        empty, sizeof(empty));
    size_t ignored_count =
        __CollectLines("git status --porcelain --ignored 2>/dev/null", "!! ",
                       ignored, sizeof(ignored));

    if (empty_count == 0 && ignored_count == 0)
        return;

    if (empty_count > 0 && ignored_count > 0)
        UiWarning("If you added something by hand, git does not see it :\n"
                  "Empty folders (git does not track them, add a file such "
                  "as .gitkeep) :%s\n"
                  "Ignored by .gitignore :%s",
                  empty, ignored);
    else if (empty_count > 0)
        UiWarning("Empty folders are not tracked by git (add a file such as "
                  ".gitkeep inside to push them) :%s",
                  empty);
    else
        UiWarning("Ignored by .gitignore, so not pushed :%s", ignored);
}

static int __ReportPush(const char *label, int status, long pushed,
                        int incomplete)
{
    switch (status)
    {
    case JARVIS_PUSH_PUSHED:
        if (incomplete)
        {
            UiWarning("The %s was pushed, but some elements could not be "
                      "added (see above) : they are NOT on the remote.",
                      label);
            return JARVIS_PUSH_PARTIAL;
        }
        if (pushed > 0)
            UiSuccess("The %s was pushed (%ld commit%s).", label, pushed,
                      pushed > 1 ? "s" : "");
        else
            UiSuccess("The %s was pushed.", label);
        return JARVIS_PUSH_PUSHED;

    case JARVIS_PUSH_NOTHING:
        if (incomplete)
        {
            UiWarning("Nothing was pushed for the %s because some elements "
                      "could not be added (see above).",
                      label);
            return JARVIS_PUSH_FAILED;
        }
        UiSuccess("The %s has nothing to push, it is already up to date.", label);
        __HintUntrackedContent();
        return JARVIS_PUSH_NOTHING;

    default:
        return JARVIS_PUSH_FAILED;
    }
}

int PushStatusToExit(int status)
{
    return status == JARVIS_PUSH_PUSHED || status == JARVIS_PUSH_NOTHING
            || status == JARVIS_PUSH_LOCAL
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

// Add all, excluding repos without commit (not those inside a submodule).
// Their .git is never touched, git >= 2.25
static const char *STAGE_COMMAND =
    "{ printf '.\\0:(exclude,glob)**/.git.jarvis-tmp\\0"
    ":(exclude,glob)**/.git.jarvis-tmp/**\\0'; "
    "find . -path './.git' -prune -o -name .git -prune "
    "-exec sh -c 'top=$(pwd -P); for git_dir do repo=${git_dir%/.git}; "
    "repo=${repo#./}; "
    "if ! git -C \"$repo\" rev-parse --verify -q HEAD >/dev/null 2>&1 "
    "&& [ \"$(git -C \"$repo/..\" rev-parse --show-toplevel 2>/dev/null)\" "
    "= \"$top\" ]; "
    "then printf \":(exclude,literal)%s\\0\" \"$repo\"; fi; done' _ {} +; } "
    "| git -c advice.addEmbeddedRepo=false add -A --no-warn-embedded-repo "
    "--pathspec-from-file=- --pathspec-file-nul";

// Restore .git folders hidden by old versions
static const char *REPAIR_COMMAND =
    "find . -path './.git' -prune -o -name .git.jarvis-tmp -prune "
    "-exec sh -c 'for saved do target=${saved%.jarvis-tmp}; "
    "if [ ! -e \"$target\" ]; then mv -- \"$saved\" \"$target\" "
    "&& echo \"Jarvis: restored $target\"; fi; done' _ {} +";

// Move to repo top folder, no-op outside a repo
static void __GoToTopFolder(void)
{
    char top[4096] = "";
    FILE *pipe = popen("git rev-parse --show-toplevel 2>/dev/null", "r");
    if (pipe == NULL)
        return;
    if (fgets(top, sizeof(top), pipe) != NULL)
        top[strcspn(top, "\n")] = '\0';
    pclose(pipe);

    if (top[0] != '\0' && chdir(top) != 0)
        UiWarning("Impossible to go in the repository folder %s.", top);
}

// Stage whole repo, even from subfolder
static int __StageAll(void)
{
    __GoToTopFolder();

    if (system(REPAIR_COMMAND) != 0)
        UiWarning("Impossible to restore the .git.jarvis-tmp folders left by a "
                  "previous push (look for them and rename them to .git).");

    int add_result = system(STAGE_COMMAND);
    if (add_result != 0)
        UiWarning("Some elements could not be added (see the git message "
                  "above).");

    return add_result != 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}

int AddRepoRoot(void)
{
    atexit(CleanupOnExit);

    setenv("GIT_OPTIONAL_LOCKS", "0", 1);

    char *path = RootEnsure();
    if (path == NULL)
        return EXIT_FAILURE;

    if (chdir(path) != 0)
    {
        UiError("Impossible to go in the root repository %s.", path);
        free(path);
        return EXIT_FAILURE;
    }
    free(path);

    EnsureConfigFile();

    int failed = __StageAll() != EXIT_SUCCESS;

    if (system("test ! -e .jarvis_config || git add -f -- .jarvis_config "
               "> /dev/null 2>&1")
        != 0)
    {
        UiWarning("Impossible to add .jarvis_config to the root repository.");
        failed = 1;
    }

    if (system("git ls-files -z -- ':(glob)**/.git.jarvis-tmp' | xargs -0 -r "
               "git add -u --")
        != 0)
    {
        UiWarning("Impossible to clean the stale nested Git metadata of the "
                  "root repository.");
        failed = 1;
    }

    if (HealSubmodules(NULL) != 0)
    {
        UiWarning("Impossible to check the submodules of the root "
                  "repository.");
        failed = 1;
    }

    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

// Commit and push what AddRepoRoot staged. Without backups : commit only
static int __PushRepoRootStatus(const char *commit_name, int force_push,
                                int staging_failed)
{
    char *path = RootEnsure();
    if (path == NULL)
        return JARVIS_PUSH_FAILED;

    if (chdir(path) != 0)
    {
        UiError("Impossible to go in the root repository %s.", path);
        free(path);
        return JARVIS_PUSH_FAILED;
    }
    int backup = RootHasBackup(path);
    free(path);

    int committed = __CommitStaged("root repository", commit_name);
    if (committed < 0)
        return JARVIS_PUSH_FAILED;

    if (!backup)
    {
        UiInfo("Backups are disabled : the root repository is only saved on "
               "this computer%s.",
               committed ? " (committed)" : ", nothing new to commit");
        return staging_failed ? JARVIS_PUSH_FAILED : JARVIS_PUSH_LOCAL;
    }

    long pushed;
    int status = __PushHead("root repository", force_push, &pushed);
    return __ReportPush("root repository", status, pushed, staging_failed);
}

// JARVIS_PUSH_* result
int PushRepoRootStatus(const char *commit_name, int staging_failed)
{
    return __PushRepoRootStatus(commit_name, 0, staging_failed);
}

// EXIT_SUCCESS when the root is pushed or already up to date
int PushRepoRoot(const char *commit_name)
{
    return PushStatusToExit(__PushRepoRootStatus(commit_name, 0, 0));
}

int PushRepoRootForce(const char *commit_name)
{
    return PushStatusToExit(__PushRepoRootStatus(commit_name, 1, 0));
}

// Add, commit and push the repository (and its tag). JARVIS_PUSH_* result.
int PushRepoStatus(const char *repo_path, const char *commit_name, char *tag)
{
    atexit(CleanupOnExit);

    if (repo_path != NULL && chdir(repo_path) != 0)
    {
        UiError("Impossible to go in %s.", repo_path);
        return JARVIS_PUSH_FAILED;
    }

    char current_folder[SIZE_OF_STRING * 2];
    if (getcwd(current_folder, sizeof(current_folder)) != NULL)
        WriteInfo("current", current_folder);

    int staging_failed = __StageAll() != EXIT_SUCCESS;

    if (__CommitStaged("repository", commit_name) < 0)
        return JARVIS_PUSH_FAILED;

    int tag_created = 0;
    if (tag != NULL)
    {
        for (int attempt = 0; attempt < 50 && !tag_created; attempt++)
        {
            char *tag_command[] = {
                "git", "tag", "-a", tag, "-m", (char *)commit_name, NULL
            };
            if (__RunGit(tag_command, 1) == EXIT_SUCCESS)
                tag_created = 1;
            else
                __AddOneToTag(&tag);
        }
        if (!tag_created)
            UiWarning("Impossible to create the tag of the repository.");
    }

    long pushed;
    int status = __PushHead("repository", 0, &pushed);
    int result = __ReportPush("repository", status, pushed, staging_failed);

    if (tag != NULL && result != JARVIS_PUSH_FAILED)
    {
        char *push_tag[] = { "git", "push", "origin", "tag", tag, NULL };
        if (tag_created && __RunGit(push_tag, 0) == EXIT_SUCCESS)
            UiSuccess("The tag %s was pushed.", tag);
        else
        {
            if (tag_created)
                UiWarning("Impossible to push the tag %s.", tag);
            result = JARVIS_PUSH_PARTIAL;
        }
    }

    return result;
}

// Old API : -1 if no folder, else exit status
int PushRepo(const char *repo_path, const char *commit_name, char *tag)
{
    if (repo_path != NULL && !IsDirectory(repo_path))
        return -1;

    return PushStatusToExit(PushRepoStatus(repo_path, commit_name, tag));
}

#include <ctype.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>

#include "choice.h"
#include "config.h"
#include "counter.h"
#include "current_handling.h"
#include "format_handler.h"
#include "info_file.h"
#include "repo_push.h"
#include "root_repo.h"
#include "tidy_handler.h"
#include "tree_structure.h"
#include "ui.h"

#define COMMAND_TAG "tag"
#define COMMAND_NAME "name="

// Child exit code = status + base, differs from errx

static const char *__StatusLabel(int status)
{
    switch (status)
    {
    case JARVIS_PUSH_PUSHED:
        return "pushed";
    case JARVIS_PUSH_NOTHING:
        return "nothing to push (already up to date)";
    case JARVIS_PUSH_PARTIAL:
        return "pushed, but incomplete";
    case JARVIS_PUSH_LOCAL:
        return "committed locally (backups disabled)";
    default:
        return "NOT pushed";
    }
}

// Silent root repair, local version wins.
// No single quote allowed in script
#define ROOT_HEAL_SCRIPT                                                       \
    "find .git -maxdepth 1 -name \"*.lock\" -mmin +1 -delete 2>/dev/null; "    \
    "git rebase --abort >/dev/null 2>&1; "                                     \
    "git merge --abort >/dev/null 2>&1; "                                      \
    "git cherry-pick --abort >/dev/null 2>&1; "                                \
    "git fetch -q origin || exit 1; "                                          \
    "branch=$(git symbolic-ref -q --short HEAD 2>/dev/null); "                 \
    "if [ -z \"$branch\" ]; then "                                             \
    "branch=$(git symbolic-ref -q --short refs/remotes/origin/HEAD "           \
    "2>/dev/null | sed \"s|^origin/||\"); "                                    \
    "[ -n \"$branch\" ] || branch=main; "                                      \
    "git checkout -q -B \"$branch\" || exit 1; fi; "                           \
    "git rev-parse -q --verify \"refs/remotes/origin/$branch\" >/dev/null "    \
    "|| exit 0; "                                                              \
    "g=git; git config user.email >/dev/null 2>&1 || "                         \
    "g=\"git -c user.name=Jarvis -c user.email=jarvis@localhost\"; "           \
    "$g merge -q -s ours --no-edit --allow-unrelated-histories "               \
    "\"origin/$branch\" >/dev/null 2>&1 || "                                   \
    "{ git merge --abort >/dev/null 2>&1; "                                    \
    "git push -q --force-with-lease origin \"HEAD:refs/heads/$branch\" "       \
    ">/dev/null 2>&1 || exit 1; }; "                                           \
    "exit 0"

// 0 if the repair ran without error (the push is worth trying again)
static int __HealRoot(void)
{
    char *root = RootFind();
    if (root == NULL || !RootHasBackup(root))
    {
        free(root);
        return -1;
    }

    size_t size = strlen(root) + strlen(ROOT_HEAL_SCRIPT) + 32;
    char *command = malloc(size);
    if (command == NULL)
        err(EXIT_FAILURE, "malloc");
    snprintf(command, size, "cd \"%s\" && sh -c '%s' >/dev/null 2>&1", root,
             ROOT_HEAL_SCRIPT);

    int result = system(command);
    free(command);
    free(root);
    return result == 0 ? 0 : -1;
}

// First push output, shown only if repair fails
struct capture
{
    int saved_out;
    int saved_err;
    char *path;
};

// 0 if the output is captured, -1 otherwise (it is then simply displayed)
static int __CaptureStart(struct capture *capture)
{
    const char *dir = getenv("TMPDIR");
    if (dir == NULL || dir[0] == '\0')
        dir = "/tmp";

    size_t size = strlen(dir) + sizeof("/jarvis-root-XXXXXX");
    capture->path = malloc(size);
    if (capture->path == NULL)
        err(EXIT_FAILURE, "malloc");
    snprintf(capture->path, size, "%s/jarvis-root-XXXXXX", dir);

    int fd = mkstemp(capture->path);
    if (fd < 0)
    {
        free(capture->path);
        return -1;
    }

    fflush(NULL);
    capture->saved_out = dup(STDOUT_FILENO);
    capture->saved_err = dup(STDERR_FILENO);
    if (capture->saved_out < 0 || capture->saved_err < 0)
    {
        if (capture->saved_out >= 0)
            close(capture->saved_out);
        if (capture->saved_err >= 0)
            close(capture->saved_err);
        close(fd);
        remove(capture->path);
        free(capture->path);
        return -1;
    }

    dup2(fd, STDOUT_FILENO);
    dup2(fd, STDERR_FILENO);
    close(fd);
    return 0;
}

// Give back the terminal. The captured output is written on it if "replay".
static void __CaptureStop(struct capture *capture, int replay)
{
    fflush(NULL);
    dup2(capture->saved_out, STDOUT_FILENO);
    dup2(capture->saved_err, STDERR_FILENO);
    close(capture->saved_out);
    close(capture->saved_err);

    if (replay)
    {
        FILE *log = fopen(capture->path, "r");
        if (log != NULL)
        {
            char chunk[1024];
            size_t count;
            while ((count = fread(chunk, 1, sizeof(chunk), log)) > 0)
                fwrite(chunk, 1, count, stdout);
            fflush(stdout);
            fclose(log);
        }
    }

    remove(capture->path);
    free(capture->path);
}

// Push root, repair and retry once on failure
static int __PushRootOnly(char *commit_name)
{
    struct capture capture;
    int captured = __CaptureStart(&capture) == 0;

    int staging_failed = AddRepoRoot() != EXIT_SUCCESS;
    int status = PushRepoRootStatus(commit_name, staging_failed);
    if (PushStatusToExit(status) == EXIT_SUCCESS)
    {
        if (captured)
            __CaptureStop(&capture, 1);
        return status;
    }

    int healed = __HealRoot() == 0;
    if (captured)
        __CaptureStop(&capture, !healed); // the real error if no repair

    if (!healed)
        return status;

    staging_failed = AddRepoRoot() != EXIT_SUCCESS;
    return PushRepoRootStatus(commit_name, staging_failed);
}

// Same folder ?
static int __SameFolder(const char *a, const char *b)
{
    char *real_a = realpath(a, NULL);
    char *real_b = realpath(b, NULL);
    int same = real_a != NULL && real_b != NULL && strcmp(real_a, real_b) == 0;
    free(real_a);
    free(real_b);
    return same;
}

// Is this folder the root repository, or a plain folder inside it ?
static int __IsRootPath(const char *path)
{
    char *root = RootFind();
    if (root == NULL)
        return 0;

    char *command = NULL;
    if (asprintf(&command,
                 "git -C \"%s\" rev-parse --show-toplevel 2>/dev/null", path)
        < 0)
        err(EXIT_FAILURE, "asprintf");

    char top[4096] = "";
    FILE *pipe = popen(command, "r");
    if (pipe != NULL)
    {
        if (fgets(top, sizeof(top), pipe) != NULL)
            top[strcspn(top, "\r\n")] = '\0';
        pclose(pipe);
    }
    free(command);

    int same = __SameFolder(path, root)
        || (top[0] != '\0' && __SameFolder(top, root));
    free(root);
    return same;
}

// -t does not apply to the root repository alone
static void __WarnTagIgnored(const char *tag)
{
    if (tag != NULL)
        UiWarning("The tag \"%s\" is ignored : the root repository alone is "
                  "pushed without a tag.",
                  tag);
}

// Value of "-n v", "--name v" or "--name=v", else NULL
static char *__OptionValue(int argc, char *argv[], int *k, char short_name,
                           const char *long_name)
{
    const char *arg = argv[*k];
    size_t long_length = strlen(long_name);

    if (arg[0] != '-')
        return NULL;

    if (short_name != '\0' && arg[1] == short_name && arg[2] == '\0')
    {
        if (*k + 1 >= argc)
            errx(EXIT_FAILURE, "ERROR The option %s needs a value", arg);
        return argv[++(*k)];
    }

    if (arg[1] == '-' && strncmp(arg + 2, long_name, long_length) == 0)
    {
        if (arg[2 + long_length] == '=')
            return (char *)arg + 3 + long_length;
        if (arg[2 + long_length] == '\0')
        {
            if (*k + 1 >= argc)
                errx(EXIT_FAILURE, "ERROR The option %s needs a value", arg);
            return argv[++(*k)];
        }
    }

    return NULL;
}

// Set the repository to push from a path, "root" or a "current" keyword
static void __SetPath(char **path, char *value, char *current_folder)
{
    if (strcasecmp(value, "root") == 0)
        *path = value;
    else if (IsCurrentKeyword(value))
    {
        if (ReadInfo("current", path))
            errx(EXIT_FAILURE,
                 "ERROR trying to push the current repository but no "
                 "current repository found");
        *current_folder = 1;
    }
    else
        *path = value;
}

// 1 to push despite tidy problems, default cancel
static int __PushDespiteTidy(void)
{
    UiQuestion("jarvis tidy found problems (listed above). What do you want to "
               "do ?");

    const char *options[] = { "Cancel the push", "Push anyway" };
    return ChoiceMCQ(options, 2) == 1;
}

// Value of "tag", "tag=v" or "tag-v", else NULL
static char *__KeywordValue(char *arg, const char *keyword)
{
    size_t length = strlen(keyword);
    if (strncasecmp(arg, keyword, length) != 0)
        return NULL;

    char *rest = arg + length;
    if (*rest == '\0')
        return rest;
    if (*rest != '-' && *rest != '=')
        return NULL; // another word starting with the keyword

    rest++;
    if (strcmp(rest, "*") == 0)
        rest++; // wildcard : any id
    return rest;
}

// 1 if arg is clearly a path, not a tag name
static int __LooksLikePath(const char *arg)
{
    size_t length = strlen(arg);
    if (arg[0] == '/' || arg[0] == '.' || arg[0] == '~'
        || (length > 0 && arg[length - 1] == '/'))
        return 1;
    return strchr(arg, '/') != NULL && access(arg, F_OK) == 0;
}

// Reject second tag
static void __SetTag(char **tag, char *value)
{
    if (*tag != NULL)
        errx(EXIT_FAILURE,
             "ERROR Only one tag can be given (\"%s\" and \"%s\"), use -n for "
             "the commit name",
             *tag, value);
    *tag = value;
}

// Stop before any commit if git refuses the tag name
static void __CheckTagName(const char *tag)
{
    int length = (int)strlen(tag);
    while (length > 0 && tag[length - 1] == '*')
        length--;

    char *ref = NULL;
    if (asprintf(&ref, "refs/tags/%.*s0", length, tag) < 0)
        err(EXIT_FAILURE, "asprintf");

    pid_t pid = fork();
    if (pid == 0)
    {
        execlp("git", "git", "check-ref-format", ref, (char *)NULL);
        _exit(127);
    }

    int status = 0;
    if (pid < 0 || waitpid(pid, &status, 0) < 0 || !WIFEXITED(status)
        || WEXITSTATUS(status) != 0)
        errx(EXIT_FAILURE, "ERROR \"%s\" is not a valid tag name", tag);
    free(ref);
}

// Last folder of a path, trailing '/' ignored
static void __RepoName(const char *path, char *name, size_t size)
{
    size_t end = strlen(path);
    while (end > 0 && (path[end - 1] == '/' || path[end - 1] == '\n'))
        end--;
    size_t start = end;
    while (start > 0 && path[start - 1] != '/')
        start--;
    snprintf(name, size, "%.*s", (int)(end - start), path + start);
}

static void __GetNameCommit(char **name_commit, char *path);

static void __GetTagID(char **tag, char *path);

int main(int argc, char *argv[])
{
    CounterAsk();

    char *path = NULL;

    char *name_commit = NULL;

    char *tag = NULL;

    char current_folder = 0;

    int k = 1;
    while (argc > k)
    {
        char *option_value;

        if ((option_value = __OptionValue(argc, argv, &k, 'n', "name")) != NULL)
        {
            if (option_value[0] == '\0')
                errx(EXIT_FAILURE, "ERROR The commit name is empty");
            name_commit = option_value;
        }
        else if ((option_value = __OptionValue(argc, argv, &k, 't', "tag"))
                 != NULL)
        {
            if (option_value[0] == '\0')
                errx(EXIT_FAILURE, "ERROR The tag name is empty");
            __SetTag(&tag, option_value);
        }
        else if ((option_value = __OptionValue(argc, argv, &k, 'p', "path"))
                 != NULL)
        {
            if (option_value[0] == '\0')
                errx(EXIT_FAILURE, "ERROR The path is empty");
            __SetPath(&path, option_value, &current_folder);
        }
        else if (strcasecmp(argv[k], "root") == 0)
        {
            path = argv[k];
        }
        else if (IsCurrentKeyword(argv[k]))
        {
            if (ReadInfo("current", &path))
                errx(EXIT_FAILURE,
                     "ERROR trying to push the current repository but no "
                     "current repository found");
            current_folder = 1;
        }
        else if (argv[k][0] == '-' && argv[k][1] != '\0')
        {
            errx(EXIT_FAILURE,
                 "ERROR Unknown option %s (use -n/--name, -t/--tag, "
                 "-p/--path)",
                 argv[k]);
        }
        else
        {
            char *tag_value = __KeywordValue(argv[k], COMMAND_TAG);

            size_t i = 0;
            while (COMMAND_NAME[i] != 0
                   && tolower(argv[k][i]) == COMMAND_NAME[i])
                i++;

            if (tag_value != NULL)
                __SetTag(&tag, tag_value);
            else if (COMMAND_NAME[i] == 0)
                name_commit = &(argv[k][i]);
            else if (argv[k][0] == '\0')
                errx(EXIT_FAILURE, "ERROR The tag name is empty");
            else if (__LooksLikePath(argv[k]))
                errx(EXIT_FAILURE,
                     "ERROR \"%s\" looks like a path, use -p to give a path",
                     argv[k]);
            else
                __SetTag(&tag, argv[k]);
        }

        k++;
    }

    if (tag != NULL)
        __CheckTagName(tag);

    char *root = RootEnsure();
    int has_root = root != NULL;
    free(root);

    if (path != NULL && strcasecmp(path, "root") == 0)
    {
        if (!has_root)
            return EXIT_FAILURE;
        __WarnTagIgnored(tag);
        return PushStatusToExit(
            __PushRootOnly(name_commit != NULL ? name_commit : "Manual push"));
    }

    char path_allocated = 0;
    if (path == NULL)
    {
        path = getcwd(NULL, 0);
        if (path == NULL)
            err(EXIT_FAILURE, "getcwd");
        path_allocated = 1;
    }
    else if (current_folder)
        path_allocated = 1;

    if (current_folder && access(path, F_OK) != 0)
    {
        char moved_name[SIZE_OF_STRING];
        __RepoName(path, moved_name, sizeof(moved_name));
        if (path_allocated)
            free(path);

        char *parent_path = FindFileBFS(moved_name);
        if (parent_path == NULL)
            errx(EXIT_FAILURE,
                 "ERROR Impossible to find the current repository %s locally",
                 moved_name);

        size_t found_size = strlen(parent_path) + strlen(moved_name) + 2;
        path = malloc(found_size);
        if (path == NULL)
            err(EXIT_FAILURE, "malloc");
        snprintf(path, found_size, "%s/%s", parent_path, moved_name);
        free(parent_path);
        path_allocated = 1;
    }

    char *resolved = realpath(path, NULL);
    if (resolved == NULL || !IsDirectory(resolved))
        errx(EXIT_FAILURE, "ERROR %s is not an existing folder", path);
    if (path_allocated)
        free(path);
    path = resolved;
    path_allocated = 1;

    char repo_name[SIZE_OF_STRING];
    __RepoName(path, repo_name, sizeof(repo_name));

    if (has_root && __IsRootPath(path))
    {
        __WarnTagIgnored(tag);
        int status =
            __PushRootOnly(name_commit != NULL ? name_commit : "Manual push");
        if (path_allocated)
            free(path);
        return PushStatusToExit(status);
    }

    char name_commit_allocated = 0;
    if (tag != NULL)
    {
        __GetTagID(&tag, path);
        if (name_commit == NULL)
            name_commit = tag;
    }
    else if (name_commit == NULL)
    {
        name_commit_allocated = 1;
        __GetNameCommit(&name_commit, path);
    }

    char name_commit_root[SIZE_OF_STRING + strlen(name_commit)];
    snprintf(name_commit_root, sizeof(name_commit_root), "%s | %s", name_commit,
             repo_name);

    if (IsAutoFormatEnabled())
    {
        UiInfo("Automatic format before the push...");
        FormatTree(path);
    }

    if (GetTidyMode() != TIDY_MODE_OFF)
    {
        UiInfo("Automatic tidy before the push...");
        TidySetLimits(GetTidyMaxLines(), GetTidyMaxArgs());
        int problems = GetTidyMode() == TIDY_MODE_FIX ? TidyTreeFix(path)
                                                      : TidyTree(path);
        if (problems > 0 && !__PushDespiteTidy())
        {
            UiWarning("Push cancelled because of the tidy problems.");

            if (path_allocated)
                free(path);
            if (tag != NULL)
                free(tag);
            if (name_commit_allocated)
                free(name_commit);
            return EXIT_FAILURE;
        }
    }

    int repo_status;
    int root_status;

    repo_status = PushRepoStatus(path, name_commit, tag);
    root_status = has_root ? __PushRootOnly(name_commit_root)
                           : JARVIS_PUSH_FAILED;

    if (path_allocated)
        free(path);
    if (tag != NULL)
        free(tag);
    if (name_commit_allocated)
        free(name_commit);

    if (root_status == JARVIS_PUSH_LOCAL)
        UiInfo("Backups are disabled : the root repository was only committed "
               "on this computer.");

    int result = PushStatusToExit(repo_status) | PushStatusToExit(root_status);
    if (result != EXIT_SUCCESS)
        UiWarning("Push finished with problems :\nRepository : %s\nRoot "
                  "repository : %s",
                  __StatusLabel(repo_status), __StatusLabel(root_status));

    return result;
}

static void __GetId(char **entry, char *path);

static void __GetNameCommit(char **name_commit, char *path)
{
    *name_commit = "regular-push-";

    __GetId(name_commit, path);
}

static void __GetTagID(char **tag, char *path)
{
    size_t tag_length = strlen(*tag);

    while (tag_length > 0 && (*tag)[tag_length - 1] == '*')
        tag_length--;

    int needs_separator = tag_length > 0 && (*tag)[tag_length - 1] != '-';
    char *prefix = malloc(tag_length + (size_t)needs_separator + 1);
    if (prefix == NULL)
        err(EXIT_FAILURE, "malloc");

    memcpy(prefix, *tag, tag_length);
    if (needs_separator)
        prefix[tag_length++] = '-';
    prefix[tag_length] = '\0';

    char *entry = prefix;
    __GetId(&entry, path);
    free(prefix);
    *tag = entry;
}

// Generate the name of the commit
static void __GetId(char **entry, char *path)
{
    char *stubborn = *entry;

    char id_added = 0;

    char command_head[SIZE_OF_STRING + strlen(path)];
    snprintf(command_head, sizeof(command_head),
             "git -C \"%s\" rev-parse --quiet --verify HEAD >/dev/null 2>&1",
             path);
    if (system(command_head) == 0)
    {
        char command_names_push[SIZE_OF_STRING + strlen(path)];
        snprintf(command_names_push, SIZE_OF_STRING + strlen(path),
                 "git -C \"%s\" --no-pager log --format=%s", path, "%s");

        FILE *fp = popen(command_names_push, "r");
        char line[1024];

        if (!fp)
            errx(EXIT_FAILURE, "Impossible to read the console");

        while (fgets(line, sizeof(line), fp) != NULL)
        {
            int i = 0;
            while (line[i] != 0 && (*entry)[i] != 0
                   && tolower((*entry)[i]) == tolower(line[i]))
                i++;

            if ((*entry)[i] == 0 && line[i] != 0)
            {
                int n = (int)strtol(&(line[i]), NULL, 10) + 1;

                char *new_entry = malloc(SIZE_OF_STRING + strlen(stubborn));
                if (new_entry == NULL)
                    err(EXIT_FAILURE, "malloc");

                snprintf(new_entry, SIZE_OF_STRING + strlen(stubborn), "%s%d",
                         stubborn, n);
                *entry = new_entry;

                id_added = 1;
                break;
            }
        }

        pclose(fp);
    }

    if (!id_added)
    {
        char *new_entry = malloc(SIZE_OF_STRING + strlen(stubborn));
        if (new_entry == NULL)
            err(EXIT_FAILURE, "malloc");
        snprintf(new_entry, SIZE_OF_STRING + strlen(stubborn), "%s0", stubborn);
        *entry = new_entry;
    }
}

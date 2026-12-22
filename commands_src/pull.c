#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "counter.h"
#include "course.h"
#include "current_handling.h"
#include "info_file.h"
#include "repo_push.h"
#include "root_repo.h"
#include "tree_structure.h"
#include "ui.h"

// Parallel pull of the submodules : one thread per top-level submodule
#define PULL_DEFAULT_JOBS 8
#define PULL_MAX_JOBS 64

// Pull of the repository we are in ($name is its name)
#define PULL_BODY                                                              \
    "if ! git pull; then "                                                     \
    "unreachable=; refs=$(git ls-remote --symref origin HEAD 2>/dev/null) "    \
    "|| unreachable=1; "                                                       \
    "default_branch=$(printf \"%s\\n\" \"$refs\" | "                           \
    "sed -n \"s|^ref: refs/heads/\\(.*\\)[[:space:]]HEAD$|\\1|p\"); "          \
    "if [ -n \"$unreachable\" ]; then "                                        \
    "echo \"W:$name: remote unreachable, could not be pulled.\"; "             \
    "elif [ -z \"$default_branch\" ]; then "                                   \
    "echo \"I:$name: nothing to pull (empty remote), skipped.\"; "             \
    "elif [ -n \"$(git status --porcelain)\" ]; then "                         \
    "echo \"W:$name could not be pulled and has local changes, "               \
    "not resyncing it, please fix it manually.\"; "                            \
    "else "                                                                    \
    "git fetch -q origin; "                                                    \
    "(git checkout -q \"$default_branch\" 2>/dev/null || git checkout -q -b "  \
    "\"$default_branch\" \"origin/$default_branch\"); "                        \
    "if git merge-base --is-ancestor HEAD \"origin/$default_branch\"; then "   \
    "git merge -q --ff-only \"origin/$default_branch\" "                       \
    "&& echo \"S:Resynced $name to origin/$default_branch\" "                  \
    "|| echo \"E:could not resync $name, please fix it manually.\"; "          \
    "else "                                                                    \
    "g=git; git config user.email >/dev/null 2>&1 || "                         \
    "g=\"git -c user.name=Jarvis -c user.email=jarvis@localhost\"; "           \
    "if $g merge -q --no-edit \"origin/$default_branch\" >/dev/null 2>&1; "    \
    "then echo \"S:Merged origin/$default_branch into $name\"; "               \
    "else git merge --abort >/dev/null 2>&1; "                                 \
    "echo \"W:$name has commits not pushed which conflict with its remote, "   \
    "kept as they are, please merge it manually.\"; fi; "                      \
    "fi; "                                                                     \
    "fi; "                                                                     \
    "fi"

// Run from the root of the repository, $1 is the path of the submodule
static const char *PULL_SUBMODULE_SCRIPT =
    "cd \"$1\" || exit 1; name=\"$1\"; export top=\"$1\"; "
    "if [ ! -e .git ]; then "
    "echo \"I:$name: not initialized, skipped.\"; exit 0; fi; " PULL_BODY "; "
    "if [ -f .gitmodules ]; then "
    "git submodule foreach --quiet --recursive "
    "'name=\"$top/$sm_path\"; " PULL_BODY "'; fi";

typedef struct
{
    const char *repo_path;
    char *path; // path of the submodule, relative to repo_path
} PullJob;

static pthread_mutex_t pull_lock = PTHREAD_MUTEX_INITIALIZER;
static sem_t pull_slots;
static size_t pull_total = 0;
static size_t pull_done = 0;
static size_t pull_problems = 0;
static size_t pull_running = 0;
static int pull_tty = 0; // live progress line only on a terminal
static const char *pull_last = ""; // last submodule finished

static void __PullRepo(char *repo_path, int is_root);

static void __PullMain(void);

static void __PullCurrent(void);

static void __PullRepository(char *repo_arg);

int main(int argc, char *argv[])
{
    CounterAsk();

    if (argc < 2 || strcasecmp(argv[1], "all") == 0)
    {
        __PullMain();
        return EXIT_SUCCESS;
    }

    if (IsCurrentKeyword(argv[1]))
    {
        __PullCurrent();
        return EXIT_SUCCESS;
    }

    __PullRepository(argv[1]);

    return EXIT_SUCCESS;
}

static void __PullRepo(char *repo_path, int is_root);

// Same folder, symlinks and trailing '/' ignored
static int __SameFolder(const char *first, const char *second)
{
    struct stat a;
    struct stat b;
    return stat(first, &a) == 0 && stat(second, &b) == 0
        && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

static int __IsGitRepositoryPath(const char *path)
{
    char git_path[strlen(path) + sizeof("/.git")];
    snprintf(git_path, sizeof(git_path), "%s/.git", path);
    return access(git_path, F_OK) == 0;
}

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

// Pull the root repository and all its submodules
static void __PullMain(void)
{
    char *root_folder = __RequireRoot();

    UiPanel(stdout, UI_INFO, "Pull",
            "Pulling all repositories starting from:\n%s", root_folder);

    __PullRepo(root_folder, 1);

    free(root_folder);
}

// Pull the repository saved as "current"
static void __PullCurrent(void)
{
    char *path;
    if (ReadInfo("current", &path))
        errx(EXIT_FAILURE,
             "ERROR Trying to pull the current repository but no current "
             "repository found");

    char *root_folder = RootFind();
    int current_was_root = root_folder != NULL
        && __SameFolder(path, root_folder);

    if (root_folder != NULL && !current_was_root && !__IsGitRepositoryPath(path))
    {
        char nested[strlen(path) + sizeof("/" ROOT_REPO_NAME)];
        snprintf(nested, sizeof(nested), "%s/" ROOT_REPO_NAME, path);
        if (__SameFolder(nested, root_folder))
        {
            free(path);
            path = strdup(root_folder);
            if (path == NULL)
                err(EXIT_FAILURE, "strdup");
            current_was_root = 1;
        }
    }
    free(root_folder);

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

    if (access(path, F_OK) != 0)
    {
        free(path);
        path = NULL;
        char *parent_path = FindFileBFS(repo_name);
        if (parent_path != NULL)
        {
            size_t path_size = strlen(parent_path) + strlen(repo_name) + 2;
            path = malloc(path_size);
            if (path == NULL)
            {
                free(parent_path);
                err(EXIT_FAILURE, "malloc");
            }
            snprintf(path, path_size, "%s/%s", parent_path, repo_name);
            free(parent_path);
        }

        if (path == NULL)
        {
            size_t len = strlen(repo_name);
            if (len > 4 && strcmp(repo_name + len - 4, ".git") == 0)
            {
                repo_name[len - 4] = 0;
                char *parent_path = FindFileBFS(repo_name);
                if (parent_path != NULL)
                {
                    size_t path_size =
                        strlen(parent_path) + strlen(repo_name) + 2;
                    path = malloc(path_size);
                    if (path == NULL)
                    {
                        free(parent_path);
                        err(EXIT_FAILURE, "malloc");
                    }
                    snprintf(path, path_size, "%s/%s", parent_path, repo_name);
                    free(parent_path);
                }
            }
        }

        if (path == NULL)
            errx(EXIT_FAILURE,
                 "ERROR Impossible to find the current repository %s locally "
                 "(try to re-clone it)",
                 repo_name);
    }
    else if (!__IsGitRepositoryPath(path))
    {
        errx(EXIT_FAILURE, "ERROR The current path %s is not a Git repository.",
             path);
    }

    __PullRepo(path, current_was_root);

    WriteInfo("current", path);

    free(path);
}

// Pull one specific repository, given its git remote (must already be cloned)
static void __PullRepository(char *repo_arg)
{
    if (!IsEpitaUrl(repo_arg))
    {
        // Folder name, searched in the tree like for current
        char *parent_path = FindFileBFS(repo_arg);
        if (parent_path == NULL)
            errx(EXIT_FAILURE,
                 "ERROR This repository has not been cloned yet, use "
                 "'jarvis clone' first.");
        size_t path_size = strlen(parent_path) + strlen(repo_arg) + 2;
        char *folder = malloc(path_size);
        if (folder == NULL)
            err(EXIT_FAILURE, "malloc");
        snprintf(folder, path_size, "%s/%s", parent_path, repo_arg);
        free(parent_path);
        if (!__IsGitRepositoryPath(folder))
            errx(EXIT_FAILURE, "ERROR The path %s is not a Git repository.",
                 folder);
        __PullRepo(folder, 0);
        WriteInfo("current", folder);
        free(folder);
        return;
    }

    char *repo_name;
    if (ReadInfo(repo_arg, &repo_name))
        errx(EXIT_FAILURE,
             "ERROR This repository has not been cloned yet, use 'jarvis "
             "clone' first.");

    char *root = RootFind();
    if (root == NULL)
        errx(EXIT_FAILURE,
             "ERROR Impossible to find the root repository (did you clone "
             "anything yet?)");

    char *repo_path = LocateRepository(root, repo_arg, repo_name);
    if (repo_path == NULL)
        errx(EXIT_FAILURE,
             "ERROR Impossible to find the repository %s locally (try to "
             "re-clone it)",
             repo_name);

    __PullRepo(repo_path, 0);

    WriteInfo("current", repo_path);

    free(repo_path);
    free(repo_name);
    free(root);
}

static unsigned __PullJobs(void)
{
    const char *value = getenv("JARVIS_JOBS");
    if (value == NULL || value[0] == '\0')
        return PULL_DEFAULT_JOBS;

    char *end = NULL;
    long jobs = strtol(value, &end, 10);
    if (*end != '\0' || jobs < 1)
        return PULL_DEFAULT_JOBS;
    return jobs > PULL_MAX_JOBS ? PULL_MAX_JOBS : (unsigned)jobs;
}

// Whole content of a log file (malloc'd), NULL if empty
static char *__ReadLog(int fd)
{
    struct stat info;
    if (fstat(fd, &info) != 0 || info.st_size <= 0)
        return NULL;

    size_t size = (size_t)info.st_size;
    char *buffer = malloc(size + 1);
    if (buffer == NULL)
        return NULL;

    size_t got = 0;
    while (got < size)
    {
        ssize_t n = pread(fd, buffer + got, size - got, (off_t)got);
        if (n <= 0)
            break;
        got += (size_t)n;
    }
    while (got > 0 && (buffer[got - 1] == '\n' || buffer[got - 1] == '\r'))
        got--;
    buffer[got] = '\0';
    return buffer;
}

// Pull one submodule, output kept in log
static int __RunPull(const PullJob *job, char **log)
{
    char log_path[] = "/tmp/jarvis-pull-XXXXXX";
    int log_fd = mkstemp(log_path);

    pid_t pid = fork();
    if (pid == 0)
    {
        int null_fd = open("/dev/null", O_RDONLY);
        if (null_fd >= 0)
            dup2(null_fd, STDIN_FILENO);

        int out_fd = log_fd >= 0 ? log_fd : open("/dev/null", O_WRONLY);
        if (out_fd >= 0)
        {
            dup2(out_fd, STDOUT_FILENO);
            dup2(out_fd, STDERR_FILENO);
        }

        if (chdir(job->repo_path) != 0)
            _exit(126);
        execlp("sh", "sh", "-c", PULL_SUBMODULE_SCRIPT, "sh", job->path,
               (char *)NULL);
        _exit(127);
    }

    int result = EXIT_FAILURE;
    if (pid > 0)
    {
        int status;
        if (waitpid(pid, &status, 0) >= 0 && WIFEXITED(status)
            && WEXITSTATUS(status) == 0)
            result = EXIT_SUCCESS;
    }

    if (log_fd >= 0)
    {
        *log = __ReadLog(log_fd);
        close(log_fd);
        unlink(log_path);
    }
    return result;
}

// Live progress line, pull_lock must be held
static void __ProgressClear(void)
{
    if (pull_tty)
    {
        fputs("\r\033[K", stderr);
        fflush(stderr);
    }
}

static void __ProgressDraw(void)
{
    if (!pull_tty || pull_total == 0)
        return;

    enum
    {
        BAR = 20
    };
    size_t filled = pull_done * BAR / pull_total;
    char bar[BAR * 3 + 1];
    size_t used = 0;
    for (size_t i = 0; i < BAR; i++)
    {
        const char *cell = i < filled ? "█" : "░";
        memcpy(bar + used, cell, 3);
        used += 3;
    }
    bar[used] = '\0';

    fprintf(stderr, "\r\033[K[%zu/%zu] %s %3zu%%  %zu running", pull_done,
            pull_total, bar, pull_done * 100 / pull_total, pull_running);
    if (pull_problems > 0)
        fprintf(stderr, "  %zu issue(s)", pull_problems);
    if (pull_last[0] != '\0' && pull_done < pull_total)
        fprintf(stderr, "  last: %.40s", pull_last);
    fflush(stderr);
}

// Show "X:" tagged lines, 1 on warning or error
static int __ShowMessages(const PullJob *job, const char *log, int failed)
{
    size_t size = (log != NULL ? strlen(log) : 0) + strlen(job->path) + 32;
    char *messages = calloc(size, 1);
    if (messages == NULL)
        return failed;

    int has_error = failed;
    int has_warning = 0;
    int has_success = 0;
    int count = 0;
    size_t used = 0;

    for (const char *line = log; line != NULL && *line != '\0';)
    {
        size_t length = strcspn(line, "\n");
        if (length > 2 && line[1] == ':' && strchr("IWSE", line[0]) != NULL)
        {
            if (line[0] == 'E')
                has_error = 1;
            else if (line[0] == 'W')
                has_warning = 1;
            else if (line[0] == 'S')
            {
                has_success = 1;
                has_warning = 0; // The resync fixed the stale commit
            }

            if (count++ > 0)
                messages[used++] = '\n';
            memcpy(messages + used, line + 2, length - 2);
            used += length - 2;
        }
        line += length + (line[length] == '\n' ? 1 : 0);
    }
    messages[used] = '\0';

    if (failed && count == 0)
        snprintf(messages, size, "%s: pull failed.", job->path);

    UiKind kind = has_error ? UI_ERROR
        : has_warning       ? UI_WARNING
        : has_success       ? UI_SUCCESS
                            : UI_INFO;
    int problem = has_error || has_warning;

    if (messages[0] != '\0')
    {
        pthread_mutex_lock(&pull_lock);
        __ProgressClear(); // the panel is printed above the progress line
        UiPanel(kind == UI_ERROR || kind == UI_WARNING ? stderr : stdout, kind,
                NULL, "[%zu/%zu] %s", pull_done, pull_total, messages);
        pthread_mutex_unlock(&pull_lock);
    }

    free(messages);
    return problem;
}

static void *__PullWorker(void *argument)
{
    PullJob *job = argument;

    while (sem_wait(&pull_slots) != 0 && errno == EINTR)
        ;
    pthread_mutex_lock(&pull_lock);
    pull_running++;
    __ProgressDraw();
    pthread_mutex_unlock(&pull_lock);

    char *log = NULL;
    int result = __RunPull(job, &log);
    sem_post(&pull_slots);

    pthread_mutex_lock(&pull_lock);
    pull_running--;
    pull_done++;
    pull_last = job->path;
    if (pull_tty)
        __ProgressDraw();
    else
        printf("[%zu/%zu] %s\n", pull_done, pull_total, job->path);
    pthread_mutex_unlock(&pull_lock);

    int problem = __ShowMessages(job, log, result != EXIT_SUCCESS);
    pthread_mutex_lock(&pull_lock);
    if (problem)
        pull_problems++;
    __ProgressDraw();
    pthread_mutex_unlock(&pull_lock);

    free(log);
    return NULL;
}

static void __PullSubmodules(const char *repo_path)
{
    size_t command_size = strlen(repo_path) + 128;
    char *command = malloc(command_size);
    if (command == NULL)
        err(EXIT_FAILURE, "malloc");
    snprintf(command, command_size,
             "git -C \"%s\" submodule foreach --quiet 'echo \"$sm_path\"'",
             repo_path);

    FILE *pipe = popen(command, "r");
    free(command);
    if (pipe == NULL)
    {
        UiWarning("Impossible to list the submodules of %s.", repo_path);
        return;
    }

    char **paths = NULL;
    size_t count = 0;
    size_t capacity = 0;
    char line[4096];
    while (fgets(line, sizeof(line), pipe) != NULL)
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0')
            continue;

        if (count == capacity)
        {
            capacity = capacity == 0 ? 32 : capacity * 2;
            char **bigger = realloc(paths, capacity * sizeof(char *));
            if (bigger == NULL)
                err(EXIT_FAILURE, "realloc");
            paths = bigger;
        }
        paths[count] = strdup(line);
        if (paths[count] == NULL)
            err(EXIT_FAILURE, "strdup");
        count++;
    }
    pclose(pipe);

    if (count == 0)
    {
        free(paths);
        return;
    }

    unsigned jobs_limit = __PullJobs();
    if (sem_init(&pull_slots, 0, jobs_limit) != 0)
        err(EXIT_FAILURE, "sem_init");

    pull_total = count;
    pull_done = 0;
    pull_problems = 0;
    pull_running = 0;
    pull_last = "";
    pull_tty = isatty(STDERR_FILENO) && getenv("TERM") != NULL
        && strcmp(getenv("TERM"), "dumb") != 0;
    UiInfo("Pulling %zu submodules (%u at the same time)...", count,
           jobs_limit);
    pthread_mutex_lock(&pull_lock);
    __ProgressDraw();
    pthread_mutex_unlock(&pull_lock);

    PullJob *jobs = calloc(count, sizeof(PullJob));
    pthread_t *threads = calloc(count, sizeof(pthread_t));
    int *started = calloc(count, sizeof(int));
    if (jobs == NULL || threads == NULL || started == NULL)
        err(EXIT_FAILURE, "calloc");

    for (size_t i = 0; i < count; i++)
    {
        jobs[i].repo_path = repo_path;
        jobs[i].path = paths[i];
        if (pthread_create(&threads[i], NULL, __PullWorker, &jobs[i]) == 0)
            started[i] = 1;
        else
            __PullWorker(&jobs[i]); // No thread available : do it here
    }

    for (size_t i = 0; i < count; i++)
        if (started[i])
            pthread_join(threads[i], NULL);

    sem_destroy(&pull_slots);

    pthread_mutex_lock(&pull_lock);
    __ProgressClear();
    pthread_mutex_unlock(&pull_lock);

    if (pull_problems > 0)
        UiWarning("%zu of %zu submodules of %s could not be fully synced "
                  "automatically, check the messages above.",
                  pull_problems, count, repo_path);
    else
        UiSuccess("All the %zu submodules of %s are up to date.", count,
                  repo_path);

    for (size_t i = 0; i < count; i++)
        free(paths[i]);
    free(paths);
    free(jobs);
    free(threads);
    free(started);
}

// Quiet command, output returned only on failure
static int __RunQuiet(const char *command, char **output)
{
    *output = NULL;

    size_t full_size = strlen(command) + sizeof(" 2>&1");
    char *full = malloc(full_size);
    if (full == NULL)
        err(EXIT_FAILURE, "malloc");
    snprintf(full, full_size, "%s 2>&1", command);

    FILE *pipe = popen(full, "r");
    free(full);
    if (pipe == NULL)
        return -1;

    char *buffer = NULL;
    size_t size = 0;
    char chunk[1024];
    size_t got;
    while ((got = fread(chunk, 1, sizeof(chunk), pipe)) > 0)
    {
        char *bigger = realloc(buffer, size + got + 1);
        if (bigger == NULL)
            break;
        buffer = bigger;
        memcpy(buffer + size, chunk, got);
        size += got;
    }
    if (buffer != NULL)
        buffer[size] = '\0';

    int status = pclose(pipe);
    *output = buffer;
    return status == 0 ? 0 : -1;
}

// Silent root sync : clean, fetch, default branch, merge.
// Remote wins. No single quote (used in sh -c '...')
#define ROOT_SYNC_SCRIPT                                                       \
    "find .git -maxdepth 1 -name \"*.lock\" -mmin +1 -delete 2>/dev/null; "    \
    "git rebase --abort >/dev/null 2>&1; "                                     \
    "git merge --abort >/dev/null 2>&1; "                                      \
    "git cherry-pick --abort >/dev/null 2>&1; "                                \
    "git fetch -q origin || exit 1; "                                          \
    "branch=$(git symbolic-ref -q --short refs/remotes/origin/HEAD "           \
    "2>/dev/null | sed \"s|^origin/||\"); "                                    \
    "if [ -z \"$branch\" ]; then "                                             \
    "branch=$(git remote show origin 2>/dev/null | "                           \
    "sed -n \"s/.*HEAD branch: //p\"); fi; "                                   \
    "if [ -z \"$branch\" ] || [ \"$branch\" = \"(unknown)\" ]; then "          \
    "branch=; for b in main master; do "                                       \
    "if git rev-parse -q --verify \"refs/remotes/origin/$b\" >/dev/null; "     \
    "then branch=$b; break; fi; done; fi; "                                    \
    "[ -n \"$branch\" ] || exit 0; "                                           \
    "git rev-parse -q --verify \"refs/remotes/origin/$branch\" >/dev/null "    \
    "|| exit 0; "                                                              \
    "git reset -q --hard >/dev/null 2>&1; "                                    \
    "git checkout -q -f \"$branch\" >/dev/null 2>&1 || "                       \
    "git checkout -q -f -B \"$branch\" \"origin/$branch\" || exit 1; "         \
    "git branch --set-upstream-to=\"origin/$branch\" \"$branch\" "             \
    ">/dev/null 2>&1; "                                                        \
    "g=git; git config user.email >/dev/null 2>&1 || "                         \
    "g=\"git -c user.name=Jarvis -c user.email=jarvis@localhost\"; "           \
    "$g merge -q --no-edit -X theirs \"origin/$branch\" >/dev/null 2>&1 || "   \
    "{ git merge --abort >/dev/null 2>&1; "                                    \
    "git reset -q --hard \"origin/$branch\" || exit 1; }; "                    \
    "exit 0"

static int __SyncRoot(const char *repo_path, char **output)
{
    size_t size = strlen(repo_path) + strlen(ROOT_SYNC_SCRIPT) + 32;
    char *command = malloc(size);
    if (command == NULL)
        err(EXIT_FAILURE, "malloc");

    snprintf(command, size, "cd \"%s\" && sh -c '%s'", repo_path,
             ROOT_SYNC_SCRIPT);
    int result = __RunQuiet(command, output);
    free(command);
    return result;
}

static void __PullRepo(char *repo_path, int is_root)
{
    UiPanel(stdout, UI_INFO, "Pull", "Pulling:\n%s", repo_path);

    char *output;
    if (is_root && !RootHasBackup(repo_path))
        UiInfo("Backups are disabled : nothing to pull for the root "
               "repository, only its repositories are updated.");
    else if (is_root)
    {
        if (__SyncRoot(repo_path, &output) != 0)
        {
            UiError("Impossible to synchronize the root repository %s "
                    "(check your connection and its remote):\n%s",
                    repo_path, output != NULL ? output : "");
            free(output);
            exit(EXIT_FAILURE);
        }
        free(output);
    }
    else
    {
        size_t command_size = strlen(repo_path) + SIZE_OF_STRING;
        char command[command_size];
        snprintf(command, command_size, "git -C \"%s\" pull", repo_path);

        if (__RunQuiet(command, &output) != 0)
        {
            UiError("Impossible to pull the repository %s:\n%s", repo_path,
                    output != NULL ? output : "");
            free(output);
            exit(EXIT_FAILURE);
        }
        free(output);
    }

    if (HealSubmodules(repo_path) != 0)
        UiWarning("Impossible to check the submodules of %s.", repo_path);

    size_t init_command_size = strlen(repo_path) + SIZE_OF_STRING;
    char init_command[init_command_size];
    snprintf(init_command, init_command_size,
             "git -C \"%s\" submodule update --init --recursive --jobs %u",
             repo_path, __PullJobs());
    if (__RunQuiet(init_command, &output) != 0)
        UiWarning("Some submodules of %s could not be initialized:\n%s",
                  repo_path, output != NULL ? output : "");
    free(output);

    __PullSubmodules(repo_path);
}

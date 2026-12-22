#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "choice.h"
#include "config.h"
#include "counter.h"
#include "course.h"
#include "current_handling.h"
#include "get_documents.h"
#include "given_files_handling.h"
#include "graph_handling.h"
#include "info_file.h"
#include "paths.h"
#include "repo_push.h"
#include "root_repo.h"
#include "subject_handling.h"
#include "tree_structure.h"
#include "ui.h"

// Last component of a path
static const char *__BaseName(const char *path)
{
    const char *last = strrchr(path, '/');
    return last == NULL ? path : last + 1;
}

// Keep only characters harmless in a folder name and a shell command
static void __SanitizeName(char *name)
{
    size_t out = 0;
    for (size_t i = 0; name[i] != '\0'; i++)
    {
        unsigned char c = (unsigned char)name[i];
        if (c >= 0x80 || isalnum(c) || strchr("-_.+()", c) != NULL)
            name[out++] = (char)c;
    }
    name[out] = '\0';
}

// Freshly cloned empty repository : no commit and no file
static int __IsNewRepository(const char *path)
{
    if (access(path, F_OK) != 0)
        return 0;

    char command[strlen(path) + SIZE_OF_STRING];
    snprintf(command, sizeof(command),
             "git -C \"%s\" rev-parse -q --verify HEAD >/dev/null 2>&1", path);
    return IsEmpty(path) && system(command) != 0;
}

static void __PrintPages(const char *local_url_repo, int final_pages);

static int __RenameRepo(char *repo_path, char *repo_name);

static char **__GetRelavitvePath(char *repo_name, size_t *size);

static int __OneLayerFindOrCreate(char *path, char *name, int is_folder);

// Plain clone, root push declares submodule after 1st commit
static void __CloneEmptyRepository(const char *url, const char *path)
{
    char *command = NULL;
    if (asprintf(&command,
                 "dir=$(git -C \"%s\" rev-parse --absolute-git-dir) "
                 "&& case $dir in */modules/*) rm -rf -- \"$dir\" ;; esac "
                 "&& rm -rf -- \"%s\" && git clone -q \"%s\" \"%s\"",
                 path, path, url, path)
        < 0)
        err(EXIT_FAILURE, "asprintf");
    if (system(command))
        errx(EXIT_FAILURE, "ERROR Impossible to clone the repository");
    free(command);
}

// Done in a child : the root push changes the current folder
static void __PushRootAfterClone(const char *url)
{
    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0)
        err(EXIT_FAILURE, "fork");
    if (pid == 0)
    {
        char *name;
        if (ReadInfo(url, &name))
            errx(EXIT_FAILURE, "Impossible to read info file");

        char commit_name[strlen(name) + SIZE_OF_STRING];
        snprintf(commit_name, sizeof(commit_name), "Clone %s", name);
        free(name);

        exit(AddRepoRoot() || PushRepoRoot(commit_name));
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status)
        || WEXITSTATUS(status) != 0)
        UiWarning("The root repository could not be pushed, run 'jarvis push "
                  "root'.");
}

int main(int argc, char *argv[])
{
    atexit(CleanupOnExit);
    char *current_repo_url = NULL;

    CounterAsk();

    if (argc < 2 || strcasecmp(argv[1], "all") == 0)
    {
        char *root = RootEnsure();
        if (root == NULL)
            return EXIT_FAILURE;
        UiInfo("Root repository:\n%s", root);
        free(root);
        return EXIT_SUCCESS;
    }

    if (IsCurrentKeyword(argv[1]))
    {
        if (EnsureDependencies() != EXIT_SUCCESS)
            return EXIT_FAILURE;

        current_repo_url = GetCurrentRepo();
        if (current_repo_url == NULL)
        {
            UiError("No git url available for this repository, nothing was "
                    "cloned.");
            return EXIT_FAILURE;
        }
        argv[1] = current_repo_url;
    }

    if (!IsEpitaUrl(argv[1]))
    {
        UiWarning("This string is not an epita repository.\n"
                  "Classic clone.");

        size_t command_size = 2 * strlen(argv[1]) + SIZE_OF_STRING;
        char command_clone[command_size];
        snprintf(command_clone, command_size,
                 "git submodule add --force \"%s\" 2>/dev/null"
                 " || git clone \"%s\"",
                 argv[1], argv[1]);

        if (system(command_clone))
            errx(EXIT_FAILURE, "ERROR Impossible to clone the repository");

        free(current_repo_url);
        return EXIT_SUCCESS;
    }
    else
    {
        UiInfo("Repository to clone :\n%s%s", URL, GetLocalUrlRepo(argv[1]));

        if (EnsureDependencies() != EXIT_SUCCESS)
            return EXIT_FAILURE;

        char auth_path[512];
        snprintf(auth_path, sizeof(auth_path), "%s/auth.json",
                 GetSubjectFolderPath());

        if (access(auth_path, F_OK) != 0 && Auth() != EXIT_SUCCESS)
            return EXIT_FAILURE;
    }

    char *main_folder_path = RootEnsure();
    if (main_folder_path == NULL)
        return EXIT_FAILURE;

    UiInfo("Downloading the subject and the given files in the background...");
    fflush(stdout);
    pid_t pid_get_given_files = fork();
    if (pid_get_given_files == 0)
    {
        int given_files_return_value = GivenFilesDownload(argv[1]);

        if (given_files_return_value == -1)
            errx(EXIT_FAILURE,
                 "ERROR Impossible to get the given files, check your "
                 "connection or try to Auth again.");

        exit(given_files_return_value);
    }

    pid_t pid_get_subjects = fork();
    if (pid_get_subjects == 0)
    {
        exit(SubjectDownload(argv[1]));
    }

    size_t size_relative_path;
    char **relative_path = __GetRelavitvePath(argv[1], &size_relative_path);

    size_t size_main_folder_path = strlen(main_folder_path);

    for (size_t i = 0; i < size_relative_path; i++)
    {
        if (__OneLayerFindOrCreate(main_folder_path, relative_path[i], 1))
        {
            errx(EXIT_FAILURE,
                 "ERROR Impossible to find or create the folder : %s%s",
                 main_folder_path, relative_path[i]);
        }

        size_t size_full_path =
            size_main_folder_path + strlen(relative_path[i]) + 2;
        char *resized_main_folder_path =
            realloc(main_folder_path, size_full_path);
        if (resized_main_folder_path == NULL)
        {
            free(main_folder_path);
            errx(EXIT_FAILURE,
                 "ERROR Impossible to allocate memory, not enough space. (Try "
                 "to rerun)");
        }
        main_folder_path = resized_main_folder_path;

        size_t j = 0;
        while (relative_path[i][j] != '\0')
        {
            main_folder_path[size_main_folder_path + j] = relative_path[i][j];
            j++;
        }
        main_folder_path[size_main_folder_path + j] = '/';
        main_folder_path[size_main_folder_path + j + 1] = '\0';

        free(relative_path[i]);
        size_main_folder_path = size_full_path - 1;
    }
    free(relative_path);

    int repo_exists_or_filled = 0;
    char repo_name[SIZE_OF_STRING];

    size_t size_repo_path = size_main_folder_path + SIZE_OF_STRING + 2;
    char repo_path[size_repo_path];

    char *read_data;
    int already_cloned = ReadInfo(argv[1], &read_data) == 0;

    const char *local_url_repo = GetLocalUrlRepo(argv[1]);

    int need_to_be_renamed = 0;

    if (already_cloned)
    {
        size_t size_old_repo_path =
            size_main_folder_path + strlen(read_data) + 2;
        char old_repo_path[size_old_repo_path];
        snprintf(old_repo_path, size_old_repo_path, "%s%s", main_folder_path,
                 read_data);

        if (access(old_repo_path, F_OK) == 0)
        {
            repo_exists_or_filled = 1;

            __PrintPages(local_url_repo, 0);

            UiWarning("This repository already exists.");
        }

        size_t i = 0;
        while ((repo_name[i] = read_data[i]) != 0)
        {
            i++;
        }

        snprintf(repo_path, size_repo_path, "%s%s", main_folder_path,
                 repo_name);

        CourseId id;
        int renamed = isupper((unsigned char)read_data[0])
            || (ParseCourseId(argv[1], &id) == EXIT_SUCCESS
                && IsCourseFolder(read_data, &id));
        need_to_be_renamed = !renamed;

        free(read_data);
    }

    if (!repo_exists_or_filled)
    {
        need_to_be_renamed = 1;

        size_t i = 0;
        const char *c = local_url_repo;

        while (*c != '/')
            repo_name[i++] = *(c++);

        c++;
        repo_name[i++] = '-';

        while (*c != '/')
            repo_name[i++] = *(c++);

        repo_name[i++] = '-';
        size_t j = 0;

        while (argv[1][j] != '@')
            repo_name[i++] = argv[1][j++];

        repo_name[i] = 0;

        snprintf(repo_path, size_repo_path, "%s%s", main_folder_path,
                 repo_name);

        __PrintPages(local_url_repo, 0);

        UiInfo("Cloning %s...", argv[1]);
        fflush(stdout);
        size_t command_size =
            size_main_folder_path + strlen(argv[1]) + SIZE_OF_STRING;
        char command_clone[command_size];
        snprintf(command_clone, command_size,
                 "git -C \"%s\" submodule add --force \"%s\"", main_folder_path,
                 argv[1]);

        int existed = access(repo_path, F_OK) == 0;
        int git_lock = JarvisLockAcquire("git.lock");
        int clone_status = system(command_clone);
        if (clone_status && !existed && __IsNewRepository(repo_path))
            __CloneEmptyRepository(argv[1], repo_path);
        JarvisLockRelease(git_lock);

        if (clone_status)
        {
            if (access(repo_path, F_OK) != 0)
                errx(EXIT_FAILURE, "ERROR Impossible to clone the repository");

            if (!__IsNewRepository(repo_path))
            {
                WriteInfo(argv[1], repo_name);

                repo_exists_or_filled = 1;
                UiWarning("This repository already exists.");
            }
        }
        else
        {
            repo_exists_or_filled =
                repo_exists_or_filled || !IsEmpty(repo_path);

            if (repo_exists_or_filled)
            {
                UiWarning("This repository is not empty.");
            }
        }
    }

    if (repo_exists_or_filled)
    {
        int choice = 1;
        if (getenv("JARVIS_FILL") == NULL)
        {
            UiQuestion("What should be done ?");

            const char *choices[] = {
                "Add the tree structure missing files/folders.",
                "Do not change the content of the repo.",
                ("Erase the repo content and create the expected tree "
                "structure.")
            };

            choice = ChoiceMCQ(choices, 3);
            if (choice < 0)
            {
                UiInfo("No answer, the content of the repository is kept.");
                choice = 1;
            }
        }
        else
            UiInfo("This repository is not empty, its content is kept.");

        switch (choice)
        {
        case 0:
            UiInfo("Waiting for the subject and the given files...");
            fflush(stdout);
            AddGivenFilesUsefulParts(repo_path, pid_get_given_files);

            CreateSubjectElements(repo_path, pid_get_subjects);
            break;
        case 1:
            kill(pid_get_given_files, SIGKILL);

            // The subject is needed for the name or to know about a graph
            {
                UiInfo("Waiting for the subject to be downloaded...");
                fflush(stdout);
                int subject_status;
                if (waitpid(pid_get_subjects, &subject_status, 0) >= 0
                    && WIFEXITED(subject_status)
                    && WEXITSTATUS(subject_status) == EXIT_SUCCESS)
                    UiSuccess("Subject downloaded.");
            }
            waitpid(pid_get_given_files, NULL, 0);

            break;
        case 2:
            if (CleanFolder(repo_path))
                errx(EXIT_FAILURE,
                     "ERROR Impossible to erase the datas of the folder %s, "
                     "check the permissions.\n",
                     repo_path);

            UiInfo("Waiting for the subject and the given files...");
            fflush(stdout);
            UncompressGivenFiles(repo_path, pid_get_given_files);

            CreateSubjectElements(repo_path, pid_get_subjects);
            break;
        default:
            errx(EXIT_FAILURE, "ERROR Impossible to get the choice");
        }
    }
    else
    {
        UiInfo("Waiting for the subject and the given files...");
        fflush(stdout);
        UncompressGivenFiles(repo_path, pid_get_given_files);

        CreateSubjectElements(repo_path, pid_get_subjects);
    }

    if (need_to_be_renamed)
    {
        if (ParseCourseId(argv[1], NULL) == EXIT_SUCCESS)
        {
            UiInfo("Renaming the repository...");
            fflush(stdout);
            __RenameRepo(repo_path, argv[1]);
        }
        else
            WriteInfo(argv[1], repo_name);
    }

    char *name_repo;
    if (ReadInfo(argv[1], &name_repo))
        errx(EXIT_FAILURE, "ERROR Impossible to read Jarvis files");
    snprintf(repo_path, size_repo_path, "%s%s", main_folder_path, name_repo);

    WriteInfo("current", repo_path);

    free(name_repo);
    free(main_folder_path);

    UiInfo("Pushing the repositories to the forge...");
    fflush(stdout);

    int result_push = PushRepo(repo_path, "Tree structure", NULL);
    if (result_push == -1)
        errx(EXIT_FAILURE, "ERROR %s no such file directory", repo_path);

    if (getenv("JARVIS_FILL") == NULL)
        __PushRootAfterClone(argv[1]);

    __PrintPages(local_url_repo, 1);

    free(current_repo_url);
    return EXIT_SUCCESS;
}

// Early : only the repo page, the subject may turn out to be a graph.
// At the end : the subject page, or only the graph
static void __PrintPages(const char *local_url_repo, int final_pages)
{
    if (!final_pages)
    {
        UiPanel(stdout, UI_INFO, "Pages", "Repo page :\n%s%s", URL,
                local_url_repo);
        return;
    }

    const char *graph_url = GraphUrl();
    if (graph_url != NULL)
    {
        UiPanel(stdout, UI_INFO, "Pages", "Repo page :\n%s%s\n\nGraph :\n%s",
                URL, local_url_repo, graph_url);
        return;
    }

    UiPanel(stdout, UI_INFO, "Pages",
            "Repo page :\n%s%s\n\nSubject page :\n%s%s%s", URL, local_url_repo,
            URL, local_url_repo, SUBJECT);
}

static int __RenameRepo(char *repo_path, char *repo_name)
{
    size_t i = 0;

    char *c = NULL;

    CourseId id;
    if (ParseCourseId(repo_name, &id) != EXIT_SUCCESS)
    {
        UiWarning("Impossible to deduce the course of this repository; "
                  "keeping the name %s.",
                  __BaseName(repo_path));
        WriteInfo(repo_name, __BaseName(repo_path));
        return EXIT_FAILURE;
    }

    char *raw_name = NULL;

    DIR *dir;
    struct dirent *entry;
    dir = opendir(repo_path);

    if (dir == NULL)
    {
        errx(EXIT_FAILURE, "ERROR Impossible to open folder %s", repo_path);
    }

    struct stat st;
    while ((entry = readdir(dir)) != NULL)
    {
        if (entry->d_name[0] == '.')
            continue;

        char path_new_element[1024];
        snprintf(path_new_element, sizeof(path_new_element), "%s/%s", repo_path,
                 entry->d_name);

        if (stat(path_new_element, &st) == 0 && S_ISDIR(st.st_mode))
        {
            raw_name = malloc(SIZE_OF_STRING);
            if (raw_name == NULL)
            {
                closedir(dir);
                err(EXIT_FAILURE, "malloc");
            }
            strcpy(raw_name, entry->d_name);
            break;
        }
    }
    closedir(dir);

    if (raw_name == NULL)
    {
        UiWarning("The repository doesn't have a valid tree structure.");
        WriteInfo(repo_name, __BaseName(repo_path));
        return EXIT_FAILURE;
    }

    char name[SIZE_OF_STRING];
    i = 0;
    int need_upper = 1;

    c = raw_name;

    while (*c != 0)
    {
        if (need_upper && *c != '_' && *c != '-')
        {
            if (*c >= 'a' && *c <= 'z')
                name[i++] = *c + 'A' - 'a';
            else
                name[i++] = *c;

            need_upper = 0;
        }
        else
        {
            if (*c == '_' || *c == '-')
                need_upper = 1;
            else
                name[i++] = *c;
        }
        c++;
    }
    name[i] = 0;

    free(raw_name);

    char subject_path[SIZE_OF_STRING + 20];
    snprintf(subject_path, SIZE_OF_STRING, "%s/%s", GetSubjectFolderPath(),
             "subject.html");

    char *modules = GetSubjectModules(subject_path);
    char text_path[SIZE_OF_STRING + 20];
    snprintf(text_path, sizeof(text_path), "%s/subject.txt",
             GetSubjectFolderPath());
    if (!modules && access(text_path, F_OK) == 0)
    {
        // PDF subject : no main notions, the repository name is kept
        WriteInfo(repo_name, __BaseName(repo_path));
        return EXIT_SUCCESS;
    }
    if (!modules)
    {
        UiWarning("Subject unavailable or invalid; keeping repository name "
                  "%s.",
                  __BaseName(repo_path));
        WriteInfo(repo_name, __BaseName(repo_path));
        return EXIT_SUCCESS;
    }

    char full_name[strlen(id.code) + strlen(name) + strlen(modules) + 20];
    snprintf(full_name, sizeof(full_name), "%s-%s-%s", id.code, name, modules);
    free(modules);
    __SanitizeName(full_name);

    const char *base = __BaseName(repo_path);
    char destination[strlen(repo_path) + sizeof(full_name) + 1];
    snprintf(destination, sizeof(destination), "%.*s%s",
             (int)(base - repo_path), repo_path, full_name);

    if (access(destination, F_OK) == 0)
    {
        UiWarning("A folder %s already exists; keeping the name %s.",
                  full_name, base);
        WriteInfo(repo_name, base);
        return EXIT_SUCCESS;
    }

    char *root_folder = RootFind();
    if (root_folder == NULL)
        errx(EXIT_FAILURE, "ERROR Impossible to find the root repo");

    char *rename_command = NULL;
    if (asprintf(&rename_command,
                 "cd \"%s\" && "
                 "(git mv -- \"%s\" \"%s\" 2>/dev/null "
                 "|| mv -- \"%s\" \"%s\") && "
                 "(git submodule absorbgitdirs -- \"%s\" 2>/dev/null || true)",
                 root_folder, repo_path, destination, repo_path, destination,
                 destination)
        < 0)
        err(EXIT_FAILURE, "asprintf");

    int rename_lock = JarvisLockAcquire("git.lock");
    int rename_status = system(rename_command);
    JarvisLockRelease(rename_lock);
    free(rename_command);
    free(root_folder);
    if (rename_status)
        errx(EXIT_FAILURE, "ERROR Impossible to rename the git repo folder");

    WriteInfo(repo_name, full_name);

    return EXIT_SUCCESS;
}

// Course folders of EPITA repo, ex : { S1, B1 }
static char **__GetRelavitvePath(char *repo_name, size_t *size)
{
    char **relative_path = malloc(SIZE_OF_STRING);
    if (relative_path == NULL)
        err(EXIT_FAILURE, "malloc");
    (*size) = 0;

    CourseId id;
    if (ParseCourseId(repo_name, &id) != EXIT_SUCCESS)
    {
        (*size) = 1;
        relative_path[0] = GetOthersFolderName();
        if (relative_path[0] == NULL)
        {
            free(relative_path);
            err(EXIT_FAILURE, "strdup");
        }

        const char *project = getenv("JARVIS_PROJECT");
        if (project != NULL && project[0] != '\0' && project[0] != '.'
            && strchr(project, '/') == NULL)
        {
            relative_path[1] = strdup(project);
            if (relative_path[1] == NULL)
            {
                free(relative_path[0]);
                free(relative_path);
                err(EXIT_FAILURE, "strdup");
            }
            (*size) = 2;
        }
        return relative_path;
    }
    (*size) = GetLayerFolders(id.bimester, relative_path);

    return relative_path;
}

// Find or create file/folder : 0 found, 1 not
static int __OneLayerFindOrCreate(char *path, char *name, int is_folder)
{
    DIR *dir;
    struct dirent *file;
    struct stat info;

    dir = opendir(path);

    if (dir == NULL)
        return EXIT_FAILURE;

    while ((file = readdir(dir)) != NULL)
    {
        char entry_path[4096];
        snprintf(entry_path, sizeof(entry_path), "%s/%s", path, file->d_name);
        if (stat(entry_path, &info) == 0)
        {
            if (S_ISDIR(info.st_mode) && is_folder)
            {
                if (strcmp(name, file->d_name) == 0)
                {
                    closedir(dir);
                    return EXIT_SUCCESS;
                }
            }
            else if (!is_folder)
            {
                if (strcmp(name, file->d_name) == 0)
                {
                    closedir(dir);
                    return EXIT_SUCCESS;
                }
            }
        }
    }

    closedir(dir);

    if (is_folder)
    {
        size_t size_fill_path = strlen(path) + strlen(name) + 2;
        char fullpath[size_fill_path];
        if (snprintf(fullpath, size_fill_path, "%s%s", path, name) < 0)
            return EXIT_FAILURE;

        if (mkdir(fullpath, 0755) && !IsDirectory(fullpath))
        {
            errx(EXIT_FAILURE,
                 "ERROR Impossible to create the folder : %s (Check the rights "
                 "or try to rerun)",
                 fullpath);
        }
        return EXIT_SUCCESS;
    }

    return EXIT_FAILURE;
}

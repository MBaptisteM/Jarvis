#include "given_files_handling.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "get_documents.h"
#include "info_file.h"
#include "paths.h"
#include "ui.h"

#define TEMPORARY_FOLDER "tmp"

// 0 : no given files | 1 : downloaded | else error
int GivenFilesDownload(const char *repo_name)
{
    int given_files = GetGivenFiles(repo_name);

    if (given_files != 0 && given_files != 1)
    {
        given_files = GetGivenFiles(repo_name);
    }

    if (given_files == 0)
        return 1;
    else if (given_files == 1)
        return 0;

    errx(-1,
         "ERROR Impossible to get the given files (failed twice). [Retry or "
         "Auth again]");
}

// Copy content, mode kept
static void __CopyFile(const char *from, const char *to)
{
    FILE *in = fopen(from, "r");
    if (in == NULL)
        return;
    FILE *out = fopen(to, "w");
    if (out == NULL)
    {
        fclose(in);
        return;
    }

    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof(chunk), in)) > 0)
        if (fwrite(chunk, 1, got, out) != got)
            break;

    struct stat st;
    if (stat(from, &st) == 0)
        fchmod(fileno(out), st.st_mode & 0777);
    fclose(out);
    fclose(in);
}

static int __GivenFilesCopy(const char *path_folder,
                            const char *targer_folder)
{
    DIR *dir;
    struct dirent *entry;

    dir = opendir(path_folder);

    if (dir == NULL)
    {
        errx(EXIT_FAILURE, "ERROR Impossible to open folder %s", path_folder);
    }

    struct stat st;
    char path_temp[1024];
    char path_target[1024];

    while ((entry = readdir(dir)) != NULL)
    {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        snprintf(path_temp, sizeof(path_temp), "%s/%s", path_folder,
                 entry->d_name);

        snprintf(path_target, sizeof(path_target), "%s/%s", targer_folder,
                 entry->d_name);

        if (stat(path_temp, &st) == 0)
        {
            if (S_ISDIR(st.st_mode))
            {
                if (access(path_target, F_OK))
                {
                    mkdir(path_target, 0755);
                }
                __GivenFilesCopy(path_temp, path_target);
            }
            else
            {
                if (access(path_target, F_OK))
                    __CopyFile(path_temp, path_target);
            }
        }
    }

    closedir(dir);
    return EXIT_SUCCESS;
}

// Run a program without shell, 0 on success
static int __RunProgram(char *const argv[])
{
    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0)
    {
        execvp(argv[0], argv);
        _exit(127);
    }

    int status;
    if (waitpid(pid, &status, 0) < 0)
        return -1;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1;
}

static void __RemoveFolder(char *folder)
{
    char *remove_command[] = { "rm", "-rf", "--", folder, NULL };
    if (__RunProgram(remove_command) != 0)
        errx(EXIT_FAILURE, "ERROR Impossible to delete folders.");
}

int AddGivenFilesUsefulParts(const char *folder_path, pid_t pid)
{
    char temp_folder[SIZE_OF_STRING];
    snprintf(temp_folder, SIZE_OF_STRING, "%s/%s", GetSubjectFolderPath(),
             TEMPORARY_FOLDER);

    mkdir(temp_folder, 0755);

    if (UncompressGivenFiles(temp_folder, pid) == 0)
        __GivenFilesCopy(temp_folder, folder_path);

    __RemoveFolder(temp_folder);
    return EXIT_SUCCESS;
}

int UncompressGivenFiles(const char *folder_path, pid_t pid)
{
    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status)
        || WEXITSTATUS(status) > 1)
    {
        UiWarning("The given files could not be downloaded.");
        return EXIT_FAILURE;
    }
    if (WEXITSTATUS(status) == 0)
    {
        UiInfo("No given files for this TP.");
        return EXIT_FAILURE;
    }
    UiSuccess("Given files downloaded.");

    char archive[SIZE_OF_STRING];
    snprintf(archive, sizeof(archive), "%s/%s", GetSubjectFolderPath(),
             GIVEN_FILES);

    char *unzip[] = { "tar", "-xf", archive, "-C", (char *)folder_path, NULL };
    if (__RunProgram(unzip) != 0)
        errx(EXIT_FAILURE, "ERROR Impossible to uncompress given files.");

    if (remove(archive) != 0)
        UiWarning("Impossible to remove %s.", archive);

    return EXIT_SUCCESS;
}

int AddGivenArchive(const char *archive, const char *target_folder)
{
    char temp_folder[SIZE_OF_STRING];
    snprintf(temp_folder, sizeof(temp_folder), "%s.extracted", archive);
    mkdir(temp_folder, 0755);

    int result = EXIT_FAILURE;
    char *unzip[] = { "tar", "-xf", (char *)archive, "-C", temp_folder, NULL };
    if (__RunProgram(unzip) == 0)
    {
        __GivenFilesCopy(temp_folder, target_folder);
        result = EXIT_SUCCESS;
    }

    __RemoveFolder(temp_folder);
    return result;
}

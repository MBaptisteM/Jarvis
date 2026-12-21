#include "paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ui.h"

#define INFORMATION_FILE_NAME "info_file"

// Get the path to the system-wide Jarvis installation
static int __GetRootPath(char **path)
{
    *path = NULL;
    if (access("/usr/local/lib/jarvis", F_OK) == 0)
    {
        *path = malloc(512);
        if (!*path)
            return EXIT_FAILURE;

        snprintf(*path, 512, "%s", "/usr/local/lib/jarvis");
        return EXIT_SUCCESS;
    }

    return EXIT_FAILURE;
}

// Get the path to the user-local Jarvis installation
static int __GetLocalPath(char **path)
{
    *path = NULL;
    char *home = getenv("HOME");
    if (home)
    {
        *path = malloc(512);

        if (!*path)
            return EXIT_FAILURE;

        snprintf(*path, 512, "%s/.local/lib/jarvis", home);

        if (access(*path, F_OK) == 0)
            return EXIT_SUCCESS;
        free(*path);
        *path = NULL;
    }

    return EXIT_FAILURE;
}

// Prefer the XDG config directory when it already exists.
int GetDotJarvisPath(char **path)
{
    *path = NULL;
    char *home = getenv("HOME");
    if (home)
    {
        *path = malloc(512);

        if (!*path)
            return EXIT_FAILURE;

        char config_path[512];
        struct stat config_stat;

        // EPITA : ~/.jarvis is a symlink to ~/afs/.config/jarvis
        char link_path[512];
        snprintf(link_path, sizeof(link_path), "%s/.jarvis", home);
        if (lstat(link_path, &config_stat) == 0 && S_ISLNK(config_stat.st_mode))
        {
            snprintf(*path, 512, "%s", link_path);
            return EXIT_SUCCESS;
        }

        snprintf(config_path, sizeof(config_path), "%s/.config", home);
        if (stat(config_path, &config_stat) == 0
            && S_ISDIR(config_stat.st_mode))
            snprintf(*path, 512, "%s/.config/.jarvis", home);
        else
            snprintf(*path, 512, "%s/.jarvis", home);

        return EXIT_SUCCESS;
    }

    return EXIT_FAILURE;
}
// Get the commands_path depending on how the tool has been installed
const char *GetCommandPath(void)
{
    char *home_path = NULL;
    if (__GetRootPath(&home_path) != EXIT_SUCCESS
        && __GetLocalPath(&home_path) != EXIT_SUCCESS)
    {
        if (access("./commands", F_OK) == 0)
            return "./commands";
        else
            errx(EXIT_FAILURE,
                 "ERROR Impossible to find the path to jarvis commands, try to "
                 "install again.");
    }

    static char commands_path[512];
    snprintf(commands_path, sizeof(commands_path), "%s/cmd", home_path);

    free(home_path);

    return commands_path;
}

// Get the subject_path depending on how the tool has been installed
const char *GetSubjectFolderPath(void)
{
    // "jarvis fill" gives every parallel clone its own working folder, so that
    // they do not overwrite each other's subject.html / given files
    const char *override_path = getenv("JARVIS_SUBJECT_DIR");
    if (override_path != NULL && override_path[0] != '\0')
        return override_path;

    char *home_path = NULL;
    if (GetDotJarvisPath(&home_path))
    {
        if (access("./subject", F_OK) == 0)
            return "./subject";
        else
            errx(EXIT_FAILURE,
                 "ERROR Impossible to find the path to jarvis commands, try to "
                 "install again.");
    }

    static char subject_path[512];
    snprintf(subject_path, sizeof(subject_path), "%s/subject", home_path);

    free(home_path);

    return subject_path;
}

// Get path of the info file
char *GetInfoPath(void)
{
    char *home_path = NULL;
    if (GetDotJarvisPath(&home_path))
        errx(EXIT_FAILURE, "ERROR Impossible to find home path.");

    char *info_file_full_path = malloc(512);
    if (info_file_full_path == NULL)
    {
        free(home_path);
        err(EXIT_FAILURE, "malloc");
    }
    snprintf(info_file_full_path, 512, "%s/%s", home_path,
             INFORMATION_FILE_NAME);
    free(home_path);

    return info_file_full_path;
}

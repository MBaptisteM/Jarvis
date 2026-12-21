#include "install_handler.h"

#include <err.h>
#include <stdio.h>
#include <stdlib.h>

#include "paths.h"
#include "ui.h"

// Make Nix installed programs visible to the current process
static void __AddNixProfileToPath(void)
{
    const char *home = getenv("HOME");
    const char *path = getenv("PATH");
    if (home == NULL)
        return;

    char *value = NULL;
    if (asprintf(&value,
                 "%s/.nix-profile/bin:%s/.local/state/nix/profiles/profile/"
                 "bin:%s",
                 home, home, path != NULL ? path : "")
        < 0)
        err(EXIT_FAILURE, "asprintf");
    setenv("PATH", value, 1);
    free(value);
}

// OS specific work is done by platform.sh
int InstallPackage(const char *package, const char *binary)
{
    __AddNixProfileToPath();

    char *info_path = GetInfoPath();
    setenv("JARVIS_INFO_FILE", info_path, 1);
    free(info_path);

    char *command = NULL;
    if (asprintf(&command, "bash \"%s/platform.sh\" install %s %s",
                 GetSubjectFolderPath(), package, binary)
        < 0)
        err(EXIT_FAILURE, "asprintf");

    fflush(stdout);
    int result = system(command);
    free(command);

    if (result != 0)
        UiError("Impossible to install %s.", binary);
    return result == 0 ? 0 : -1;
}

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "interrupt.h"

// system() ignores SIGINT while it waits, so one Ctrl+C only stopped the
// child. Here the parent keeps its default action, and dies with the child
int JarvisSystem(const char *command)
{
    if (command == NULL)
        return 1;

    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0)
    {
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }

    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            return -1;

    if (WIFSIGNALED(status)
        && (WTERMSIG(status) == SIGINT || WTERMSIG(status) == SIGQUIT))
        _exit(128 + WTERMSIG(status));
    return status;
}

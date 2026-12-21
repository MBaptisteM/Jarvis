#pragma once

// Result of the push functions
enum
{
    JARVIS_PUSH_PUSHED, // commits were really pushed
    JARVIS_PUSH_FAILED, // a step failed (error already displayed)
    JARVIS_PUSH_NOTHING, // already up to date
    JARVIS_PUSH_PARTIAL, // pushed, part of the work left out
    JARVIS_PUSH_LOCAL // backups disabled : kept on this computer
};

// EXIT_SUCCESS or EXIT_FAILURE for a JARVIS_PUSH_* status
int PushStatusToExit(int status);

// Stage the root repository, created first when missing
int AddRepoRoot(void);
int PushRepoRootStatus(const char *commit_name, int staging_failed);
int PushRepoRoot(const char *commit_name);
int PushRepoRootForce(const char *commit_name);

// Add, commit, push a repository. "tag" (may be NULL) is a writable buffer
int PushRepoStatus(const char *repo_path, const char *commit_name, char *tag);
// -1 if the folder does not exist, else EXIT_SUCCESS / EXIT_FAILURE
int PushRepo(const char *repo_path, const char *commit_name, char *tag);

// Declare in .gitmodules the nested repositories missing from it
// "repo_path" NULL : current folder. 0 on success
int HealSubmodules(const char *repo_path);

// atexit handler : reap children, restore the terminal
void CleanupOnExit(void);

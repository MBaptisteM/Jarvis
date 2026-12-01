#ifndef GIVEN_FILES_HANDLING_H
#define GIVEN_FILES_HANDLING_H

#include <sys/types.h>

// 1 : given files downloaded | 0 : none, exits on error
int GivenFilesDownload(const char *repo_name);
// Wait for the download "pid", add the missing files only
int AddGivenFilesUsefulParts(const char *folder_path, pid_t pid);
// Wait for the download "pid", extract in the folder
int UncompressGivenFiles(const char *folder_path, pid_t pid);

#endif /* GIVEN_FILES_HANDLING_H */

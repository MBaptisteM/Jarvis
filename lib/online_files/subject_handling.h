#ifndef SUBJECT_HANDLING_H
#define SUBJECT_HANDLING_H

#include <sys/types.h>

// EXIT_SUCCESS when the subject was downloaded
int SubjectDownload(const char *repo_name);
// Wait for the download "pid", create the tree written in the subject
int CreateSubjectElements(const char *repo_path, pid_t pid);
// Create the tree written in a subject page inside root
int CreateTreeFromSubject(const char *subject_file, const char *root);
// Modules of the subject title (malloc'd), NULL if unknown
char *GetSubjectModules(const char *subject_path);

#endif /* SUBJECT_HANDLING_H */

#ifndef COURSE_H
#define COURSE_H

#include <stddef.h>

#define COURSE_CODE_SIZE 16

typedef struct
{
    int bimester;
    char code[COURSE_CODE_SIZE]; // folder prefix, ex : "205-p-05"
    char short_code[COURSE_CODE_SIZE]; // old prefix, ex : "P5"
} CourseId;

int IsEpitaUrl(const char *url);
// 0 on success, id like prog-205-p-05-2029 searched in the url
int ParseCourseId(const char *url, CourseId *id);
// 1 when a folder name starts with the course code
int IsCourseFolder(const char *folder, const CourseId *id);
// Folder of a repository relative to the root ("S3/B5", "Others", "")
void CourseFolder(const char *url, char *out, size_t size);
// Existing folder of a registered repository (malloc'd), NULL if not found
char *LocateRepository(const char *root, const char *url, const char *name);

#endif /* COURSE_H */

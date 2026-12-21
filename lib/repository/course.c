#include "course.h"

#include <ctype.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "config.h"
#include "tree_structure.h"

int IsEpitaUrl(const char *url)
{
    return strstr(url, "@git.forge.epita.fr") != NULL;
}

// One url part : <letters>-<3 digits>-<letter>-<2 digits>-<4 digits>
static int __ParsePart(const char *start, size_t length, CourseId *id)
{
    size_t i = 0;
    while (i < length && isalpha((unsigned char)start[i]))
        i++;
    if (i == 0 || length - i != 14)
        return EXIT_FAILURE;

    // d : digit, a : letter
    static const char *shape = "-ddd-a-dd-dddd";
    const char *p = start + i;
    for (size_t k = 0; shape[k] != '\0'; k++)
    {
        unsigned char c = (unsigned char)p[k];
        if ((shape[k] == '-' && c != '-') || (shape[k] == 'd' && !isdigit(c))
            || (shape[k] == 'a' && !isalpha(c)))
            return EXIT_FAILURE;
    }

    id->bimester = (p[2] - '0') * 10 + (p[3] - '0');
    if (id->bimester < 1)
        return EXIT_FAILURE;

    snprintf(id->code, sizeof(id->code), "%.3s-%c-%.2s", p + 1,
             tolower((unsigned char)p[5]), p + 7);
    snprintf(id->short_code, sizeof(id->short_code), "%c%d",
             toupper((unsigned char)p[5]), atoi((char[]){ p[7], p[8], 0 }));
    return EXIT_SUCCESS;
}

int ParseCourseId(const char *url, CourseId *id)
{
    CourseId unused;
    if (id == NULL)
        id = &unused;

    const char *start = url;
    while (*start != '\0')
    {
        size_t length = strcspn(start, "/:");
        if (__ParsePart(start, length, id) == EXIT_SUCCESS)
            return EXIT_SUCCESS;
        start += length;
        if (*start != '\0')
            start++;
    }
    return EXIT_FAILURE;
}

int IsCourseFolder(const char *folder, const CourseId *id)
{
    const char *prefixes[] = { id->code, id->short_code };
    for (int i = 0; i < 2; i++)
    {
        size_t length = strlen(prefixes[i]);
        if (strncasecmp(folder, prefixes[i], length) == 0
            && folder[length] == '-')
            return 1;
    }
    return 0;
}

void CourseFolder(const char *url, char *out, size_t size)
{
    out[0] = '\0';

    CourseId id;
    if (ParseCourseId(url, &id) != EXIT_SUCCESS)
    {
        char *others = GetOthersFolderName();
        snprintf(out, size, "%s", others);
        free(others);
        return;
    }

    char *folders[3];
    size_t count = GetLayerFolders(id.bimester, folders);
    size_t used = 0;
    for (size_t i = 0; i < count; i++)
    {
        int written = snprintf(out + used, size - used, "%s%s",
                               i > 0 ? "/" : "", folders[i]);
        if (written > 0 && (size_t)written < size - used)
            used += (size_t)written;
        free(folders[i]);
    }
}

// "a/b/c" without doubled or trailing '/', empty parts skipped (malloc'd)
static char *__JoinParts(const char *root, const char *folder,
                         const char *name)
{
    size_t length = strlen(root);
    while (length > 1 && root[length - 1] == '/')
        length--;

    char *path = NULL;
    if (asprintf(&path, "%.*s%s%s/%s", (int)length, root,
                 folder[0] != '\0' ? "/" : "", folder, name)
        < 0)
        err(EXIT_FAILURE, "asprintf");
    return path;
}

// Root, then the course folder, then a search in the whole home
char *LocateRepository(const char *root, const char *url, const char *name)
{
    char folder[1024];
    CourseFolder(url, folder, sizeof(folder));

    const char *folders[] = { "", folder };
    for (int i = 0; i < 2; i++)
    {
        char *path = __JoinParts(root, folders[i], name);
        if (IsDirectory(path))
            return path;
        free(path);
    }

    char *parent = FindFileBFS(name);
    if (parent == NULL)
        return NULL;
    char *path = __JoinParts(parent, "", name);
    free(parent);
    return path;
}

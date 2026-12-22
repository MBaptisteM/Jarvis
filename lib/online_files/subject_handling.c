#include "subject_handling.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "get_documents.h"
#include "graph_handling.h"
#include "info_file.h"
#include "paths.h"
#include "ui.h"

#define TREE_NAME_MAX 256
#define TREE_DEPTH_MAX 64

// The title of a subject is in a <h2>
static int __LooksLikeSubject(const char *subject_file)
{
    FILE *file = fopen(subject_file, "r");
    if (file == NULL)
        return 0;

    char line[1024];
    int found = 0;
    while (!found && fgets(line, sizeof(line), file) != NULL)
        found = strstr(line, "<h2>") != NULL;
    fclose(file);
    return found;
}

// Subject saved as text (pdf) : 1 if there is one
static int __TextSubjectExists(char *path, size_t size)
{
    snprintf(path, size, "%s/subject.txt", GetSubjectFolderPath());
    return access(path, F_OK) == 0;
}

// Get the subject
int SubjectDownload(const char *repo_name)
{
    char subject_file[SIZE_OF_STRING + 20];
    snprintf(subject_file, sizeof(subject_file), "%s/subject.html",
             GetSubjectFolderPath());
    remove(subject_file);
    char text_file[SIZE_OF_STRING + 20];
    __TextSubjectExists(text_file, sizeof(text_file));
    remove(text_file);
    GraphForget();

    int subject_result = GetSubject(repo_name);

    if (subject_result)
    {
        subject_result = GetSubject(repo_name);
    }

    // No subject page : the project may be a graph of exercises
    if (subject_result == EXIT_SUCCESS && __TextSubjectExists(text_file,
                                                              sizeof(text_file)))
        return EXIT_SUCCESS;

    if (subject_result || !__LooksLikeSubject(subject_file))
    {
        if (GraphSearch(repo_name) == EXIT_SUCCESS)
            return EXIT_SUCCESS;
    }

    if (subject_result)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}

// One entry of the tree drawn in the subject
typedef struct
{
    int column; // of the branch character
    char name[TREE_NAME_MAX];
} TreeEntry;

// Remove html tags, turn non breaking spaces into spaces
static void __CleanLine(char *line)
{
    size_t out = 0;
    int in_tag = 0;
    for (size_t i = 0; line[i] != '\0'; i++)
    {
        if (in_tag)
            in_tag = line[i] != '>';
        else if (line[i] == '<')
            in_tag = 1;
        else if (strncmp(line + i, "&nbsp;", 6) == 0)
        {
            line[out++] = ' ';
            i += 5;
        }
        else if (strncmp(line + i, "\xc2\xa0", 2) == 0)
        {
            line[out++] = ' ';
            i++;
        }
        else
            line[out++] = line[i];
    }
    line[out] = '\0';
}

// Length of the drawing character at "p", 0 if it is not one
static size_t __DrawingLength(const char *p)
{
    const char *marks[] = { "├", "└", "│", "─", " ", "\t" };
    for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); i++)
        if (strncmp(p, marks[i], strlen(marks[i])) == 0)
            return strlen(marks[i]);
    return 0;
}

// 1 : entry read | 0 : only drawing characters | -1 : not a tree line
static int __ParseTreeLine(char *line, TreeEntry *entry)
{
    __CleanLine(line);

    const char *p = line;
    int column = 0;
    int branch = -1;
    int pipe = 0;
    size_t length;
    while ((length = __DrawingLength(p)) > 0)
    {
        if (strncmp(p, "├", length) == 0 || strncmp(p, "└", length) == 0)
            branch = column;
        pipe |= strncmp(p, "│", length) == 0;
        p += length;
        column++;
    }

    size_t size = strcspn(p, " \t\r\n");
    if (branch < 0)
        return pipe && size == 0 ? 0 : -1;

    int is_folder = size > 0 && p[size - 1] == '/';
    size -= (size_t)is_folder;
    if (size == 0 || size >= TREE_NAME_MAX - 1)
        return 0;

    entry->column = branch;
    snprintf(entry->name, sizeof(entry->name), "%.*s%s", (int)size, p,
             is_folder ? "/" : "");
    return 1;
}

// Entries of the first tree of the file (malloc'd)
static TreeEntry *__ReadTree(FILE *file, size_t *count)
{
    TreeEntry *entries = NULL;
    size_t capacity = 0;
    *count = 0;

    char line[4096];
    while (fgets(line, sizeof(line), file) != NULL)
    {
        TreeEntry entry;
        int kind = __ParseTreeLine(line, &entry);
        if (kind < 0 && *count > 0)
            break;
        if (kind != 1)
            continue;

        if (*count == capacity)
        {
            capacity = capacity == 0 ? 32 : 2 * capacity;
            entries = realloc(entries, capacity * sizeof(*entries));
            if (entries == NULL)
                err(EXIT_FAILURE, "realloc");
        }
        entries[(*count)++] = entry;
    }
    return entries;
}

// A name never leaves the folder it is created in
static int __IsSafeName(const char *name)
{
    size_t length = strlen(name);
    if (length > 0 && name[length - 1] == '/')
        length--;
    return length > 0 && memchr(name, '/', length) == NULL
        && !(length <= 2 && strncmp(name, "..", length) == 0);
}

static void __CreateEntry(const char *path, int is_folder)
{
    if (access(path, F_OK) == 0)
        return;
    if (is_folder)
    {
        mkdir(path, 0755);
        return;
    }
    FILE *file = fopen(path, "w");
    if (file != NULL)
        fclose(file);
}

// Create every entry, a folder is an entry followed by deeper ones
static void __CreateTree(const char *root, const TreeEntry *entries,
                         size_t count)
{
    int columns[TREE_DEPTH_MAX];
    size_t ends[TREE_DEPTH_MAX]; // path length of each parent
    size_t depth = 0;
    int skipped = -1; // column of a refused entry, children ignored

    char path[4096];
    size_t root_length = (size_t)snprintf(path, sizeof(path), "%s", root);

    for (size_t i = 0; i < count; i++)
    {
        const TreeEntry *entry = &entries[i];
        if (skipped >= 0 && entry->column > skipped)
            continue;
        skipped = -1;

        while (depth > 0 && columns[depth - 1] >= entry->column)
            depth--;

        size_t end = depth > 0 ? ends[depth - 1] : root_length;
        int has_child = i + 1 < count && entries[i + 1].column > entry->column;
        if (!__IsSafeName(entry->name) || depth == TREE_DEPTH_MAX
            || end + strlen(entry->name) + 2 > sizeof(path))
        {
            skipped = entry->column;
            continue;
        }

        int written = snprintf(path + end, sizeof(path) - end, "/%s",
                               entry->name);
        size_t length = end + (size_t)written;
        int is_folder = path[length - 1] == '/';
        if (is_folder)
            path[--length] = '\0';

        __CreateEntry(path, is_folder || has_child);

        if (has_child)
        {
            columns[depth] = entry->column;
            ends[depth++] = length;
        }
    }
}

int CreateSubjectElements(const char *repo_path, pid_t pid)
{
    int status;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status)
        || WEXITSTATUS(status) != EXIT_SUCCESS)
    {
        UiWarning("The subject could not be downloaded, the tree structure "
                  "was not created.");
        return EXIT_FAILURE;
    }

    // Graph of exercises : all of them go in this repository
    if (GraphFound())
    {
        GraphPrint();
        return GraphFillRepo(repo_path);
    }
    UiSuccess("Subject downloaded.");

    char subject_path[SIZE_OF_STRING + 20];
    if (!__TextSubjectExists(subject_path, sizeof(subject_path)))
        snprintf(subject_path, sizeof(subject_path), "%s/subject.html",
                 GetSubjectFolderPath());

    return CreateTreeFromSubject(subject_path, repo_path);
}

// Indentation of a text line, -1 if blank
static int __Indent(const char *line)
{
    int indent = 0;
    while (line[indent] == ' ' || line[indent] == '\t')
        indent++;
    return line[indent] == '\0' || line[indent] == '\n'
            || line[indent] == '\r'
        ? -1
        : indent;
}

// Tree of a pdf subject : root line "name/", children indented under it
// Annotations "(to submit)" and "**" entries are ignored
static TreeEntry *__ReadTextTree(FILE *file, size_t *count)
{
    TreeEntry *entries = NULL;
    size_t capacity = 0;
    *count = 0;

    char line[4096];
    int root_indent = -1;
    int after_heading = 0;
    int heading_seen = 0;
    long start = ftell(file);

    // A "File Tree" heading, when there is one, starts the search
    while (fgets(line, sizeof(line), file) != NULL)
        heading_seen |= strstr(line, "File Tree") != NULL;
    fseek(file, start, SEEK_SET);
    after_heading = !heading_seen;

    int skipped_indent = -1; // children of an ignored entry
    while (fgets(line, sizeof(line), file) != NULL)
    {
        if (!after_heading)
        {
            after_heading = strstr(line, "File Tree") != NULL;
            continue;
        }

        char *text = line;
        while (*text == '\f')
            text++;
        int indent = __Indent(text);
        if (indent < 0)
            continue;

        size_t size = strcspn(text + indent, " \t\r\n");
        const char *name = text + indent;

        if (root_indent < 0)
        {
            if (size > 1 && name[size - 1] == '/')
                root_indent = indent;
            continue;
        }
        if (indent <= root_indent)
            break;
        if (skipped_indent >= 0 && indent > skipped_indent)
            continue;
        skipped_indent = -1;

        int only_stars = size > 0 && strspn(name, "*") == size;
        if (name[0] == '(' || only_stars || size == 0 || size >= TREE_NAME_MAX)
        {
            if (only_stars)
                skipped_indent = indent;
            continue;
        }

        if (*count == capacity)
        {
            capacity = capacity == 0 ? 32 : 2 * capacity;
            entries = realloc(entries, capacity * sizeof(*entries));
            if (entries == NULL)
                err(EXIT_FAILURE, "realloc");
        }
        entries[*count].column = indent;
        snprintf(entries[*count].name, sizeof(entries[*count].name), "%.*s",
                 (int)size, name);
        (*count)++;
    }
    return entries;
}

int CreateTreeFromSubject(const char *subject_file, const char *root)
{
    FILE *file = fopen(subject_file, "r");
    if (file == NULL)
        return EXIT_FAILURE;

    size_t length = strlen(subject_file);
    int is_text = length > 4 && strcmp(subject_file + length - 4, ".txt") == 0;

    size_t count;
    TreeEntry *entries = is_text ? __ReadTextTree(file, &count)
                                 : __ReadTree(file, &count);
    fclose(file);

    __CreateTree(root, entries, count);
    free(entries);

    return EXIT_SUCCESS;
}

char *GetSubjectModules(const char *subject_path)
{
    FILE *file = fopen(subject_path, "r");

    if (!file)
        return NULL;

    char buffer[1024 + 1];
    int found = 0;
    char *content_h2 = NULL;

    while (fgets(buffer, 1024, file))
    {
        char *start;

        if (!found)
        {
            start = strstr(buffer, "<h2>");

            if (start)
            {
                found = 1;
                start += 4;

                char *end = strstr(start, "</h2>");

                if (end)
                {
                    *end = 0;
                    content_h2 = start;
                    break;
                }

                else
                {
                    fclose(file);
                    return NULL;
                }
            }
        }
    }

    if (!found)
    {
        fclose(file);
        return NULL;
    }

    char *c = content_h2;

    char *modules = malloc(512);
    if (modules == NULL)
    {
        fclose(file);
        err(EXIT_FAILURE, "malloc");
    }
    size_t i = 0;

    int inside_tag = 0;
    for (size_t j = 0; c[j] != '\0'; j++)
    {
        unsigned char character = (unsigned char)c[j];
        if (character == '<')
        {
            inside_tag = 1;
            continue;
        }
        if (inside_tag)
        {
            if (character == '>')
                inside_tag = 0;
            continue;
        }
        if (isspace(character))
            continue;
        if (i >= 511)
        {
            free(modules);
            fclose(file);
            return NULL;
        }
        modules[i++] = (char)(character == ',' || character == '/'
                                  ? '-'
                                  : tolower(character));
    }
    if (inside_tag || i == 0)
    {
        free(modules);
        fclose(file);
        return NULL;
    }
    modules[i] = '\0';

    fclose(file);
    return modules;
}
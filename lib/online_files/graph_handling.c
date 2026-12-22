#include "graph_handling.h"

#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "get_documents.h"
#include "given_files_handling.h"
#include "info_file.h"
#include "paths.h"
#include "subject_handling.h"
#include "ui.h"

#define GRAPH_FILE "graph.tsv"
#define NODES_FOLDER "nodes"
#define FIELDS_MAX 10
#define LINE_MAX_SIZE 2048

// One exercise of the graph
typedef struct
{
    int level;
    int required;
    int validated;
    int accessible;
    char slug[256];
    char name[256];
    char parents[256];
} Node;

typedef struct
{
    char url[1024];
    int required_done;
    int required_total;
    int optional_done;
    int optional_total;
    Node *nodes;
    size_t count;
} Graph;

static void __GraphPath(char *buffer, size_t size)
{
    snprintf(buffer, size, "%s/%s", GetSubjectFolderPath(), GRAPH_FILE);
}

int GraphFound(void)
{
    char path[SIZE_OF_STRING + 20];
    __GraphPath(path, sizeof(path));
    return access(path, F_OK) == 0;
}

void GraphForget(void)
{
    char path[SIZE_OF_STRING + 20];
    __GraphPath(path, sizeof(path));
    remove(path);
}

// Split a line on tabs, fields are cut in place
static int __Split(char *line, char *fields[], int max)
{
    int count = 0;
    char *start = line;
    while (count < max)
    {
        fields[count++] = start;
        char *tab = strchr(start, '\t');
        if (tab == NULL)
            break;
        *tab = '\0';
        start = tab + 1;
    }
    return count;
}

static void __Copy(char *to, size_t size, const char *from)
{
    snprintf(to, size, "%s", from);
}

static int __ReadGraph(Graph *graph)
{
    memset(graph, 0, sizeof(*graph));

    char path[SIZE_OF_STRING + 20];
    __GraphPath(path, sizeof(path));
    FILE *file = fopen(path, "r");
    if (file == NULL)
        return EXIT_FAILURE;

    size_t capacity = 16;
    graph->nodes = calloc(capacity, sizeof(Node));
    if (graph->nodes == NULL)
        err(EXIT_FAILURE, "calloc");

    char line[LINE_MAX_SIZE];
    while (fgets(line, sizeof(line), file) != NULL)
    {
        line[strcspn(line, "\r\n")] = '\0';
        char *fields[FIELDS_MAX];
        int count = __Split(line, fields, FIELDS_MAX);

        if (strcmp(fields[0], "graph") == 0 && count >= 6)
        {
            __Copy(graph->url, sizeof(graph->url), fields[1]);
            graph->required_done = atoi(fields[2]);
            graph->required_total = atoi(fields[3]);
            graph->optional_done = atoi(fields[4]);
            graph->optional_total = atoi(fields[5]);
        }
        else if (strcmp(fields[0], "node") == 0 && count >= 9)
        {
            if (graph->count == capacity)
            {
                capacity *= 2;
                Node *grown = realloc(graph->nodes, capacity * sizeof(Node));
                if (grown == NULL)
                    err(EXIT_FAILURE, "realloc");
                graph->nodes = grown;
            }
            Node *node = &graph->nodes[graph->count++];
            memset(node, 0, sizeof(*node));
            node->level = atoi(fields[2]);
            node->required = atoi(fields[3]);
            node->validated = atoi(fields[4]);
            node->accessible = atoi(fields[5]);
            __Copy(node->slug, sizeof(node->slug), fields[6]);
            __Copy(node->name, sizeof(node->name), fields[8]);
            if (count >= 10)
                __Copy(node->parents, sizeof(node->parents), fields[9]);
        }
    }
    fclose(file);

    if (graph->url[0] == '\0' || graph->count == 0)
    {
        free(graph->nodes);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

const char *GraphUrl(void)
{
    static char url[1024];
    Graph graph;
    if (__ReadGraph(&graph) != EXIT_SUCCESS)
        return NULL;
    __Copy(url, sizeof(url), graph.url);
    free(graph.nodes);
    return url;
}

// Page of the project (".../<type>/<project>/root/"), where the graph is
int GraphSearch(const char *repo_name)
{
    GraphForget();

    char root_url[1024];
    const char *local = GetLocalUrlRepo(repo_name);
    const char *root = strstr(local, "/root/");
    if (root == NULL)
        return EXIT_FAILURE;
    snprintf(root_url, sizeof(root_url), "%s%.*s", URL,
             (int)(root + strlen("/root/") - local), local);

    char command[2048];
    snprintf(command, sizeof(command),
             "\"%s/setup_get_subject\" graph \"%s\" \"%s\" %s \"%s\" "
             "</dev/null >/dev/null 2>&1",
             GetSubjectFolderPath(), root_url, GetSubjectFolderPath(),
             GRAPH_FILE, GetSubjectFolderPath());

    int status = system(command);
    if (status != 0 || !GraphFound())
    {
        GraphForget();
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

static void __PrintParents(const Graph *graph, const Node *node, char *out,
                           size_t size)
{
    out[0] = '\0';
    char copy[256];
    __Copy(copy, sizeof(copy), node->parents);

    char *save = NULL;
    for (char *token = strtok_r(copy, ",", &save); token != NULL;
         token = strtok_r(NULL, ",", &save))
    {
        size_t index = (size_t)atoi(token);
        if (index >= graph->count)
            continue;
        size_t used = strlen(out);
        snprintf(out + used, size - used, "%s%s", used > 0 ? ", " : "",
                 graph->nodes[index].name);
    }
}

void GraphPrint(void)
{
    Graph graph;
    if (__ReadGraph(&graph) != EXIT_SUCCESS)
        return;

    size_t size = 512 + graph.count * 700;
    char *text = malloc(size);
    if (text == NULL)
        err(EXIT_FAILURE, "malloc");

    size_t used = (size_t)snprintf(
        text, size,
        "%s\nRequired : %d/%d done, optional : %d/%d done\n", graph.url,
        graph.required_done, graph.required_total, graph.optional_done,
        graph.optional_total);

    int level = 0;
    for (size_t i = 0; i < graph.count; i++)
    {
        const Node *node = &graph.nodes[i];
        if (node->level != level)
        {
            level = node->level;
            used += (size_t)snprintf(text + used, size - used, "\nLevel %d\n",
                                     level);
        }

        const char *state = !node->accessible ? "locked"
            : node->validated                 ? "done"
                                              : "todo";
        used += (size_t)snprintf(text + used, size - used, "  [%s] %s%s",
                                 state, node->name,
                                 node->required ? "" : " (optional)");

        char parents[1024];
        __PrintParents(&graph, node, parents, sizeof(parents));
        if (parents[0] != '\0')
            used += (size_t)snprintf(text + used, size - used,
                                     " <- %s", parents);
        used += (size_t)snprintf(text + used, size - used, "\n");
    }

    UiPanelBold(stdout, UI_INFO, "Graph", "%s", text);
    free(text);
    free(graph.nodes);
}

// Run the script mode that downloads the nodes
static int __DownloadNodes(const Graph *graph)
{
    char nodes_path[SIZE_OF_STRING + 20];
    snprintf(nodes_path, sizeof(nodes_path), "%s/%s", GetSubjectFolderPath(),
             NODES_FOLDER);

    char command[2048];
    snprintf(command, sizeof(command),
             "rm -rf \"%s\"; \"%s/setup_get_subject\" graph-nodes \"%s\" "
             "\"%s\" %s \"%s\" </dev/null >/dev/null 2>&1",
             nodes_path, GetSubjectFolderPath(), graph->url,
             GetSubjectFolderPath(), GRAPH_FILE, GetSubjectFolderPath());
    return system(command) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

int GraphFillRepo(const char *repo_path)
{
    Graph graph;
    if (__ReadGraph(&graph) != EXIT_SUCCESS)
        return EXIT_FAILURE;

    UiInfo("This project is a graph of exercises : they all go in this "
           "repository, one folder each.");
    fflush(stdout);

    if (__DownloadNodes(&graph) != EXIT_SUCCESS)
    {
        UiWarning("The exercises of the graph could not be downloaded, "
                  "nothing was created.");
        free(graph.nodes);
        return EXIT_FAILURE;
    }

    int created = 0;
    int skipped = 0;
    int failed = 0;
    for (size_t i = 0; i < graph.count; i++)
    {
        const Node *node = &graph.nodes[i];
        if (!node->accessible)
        {
            skipped++;
            continue;
        }

        char folder[SIZE_OF_STRING + 300];
        snprintf(folder, sizeof(folder), "%s/%s%s", repo_path,
                 repo_path[strlen(repo_path) - 1] == '/' ? "" : "/",
                 node->slug);
        mkdir(folder, 0755);

        char source[SIZE_OF_STRING + 400];
        snprintf(source, sizeof(source), "%s/%s/%s", GetSubjectFolderPath(),
                 NODES_FOLDER, node->slug);

        char file[SIZE_OF_STRING + 500];
        snprintf(file, sizeof(file), "%s/assets.tar.gz", source);
        if (access(file, F_OK) == 0)
            AddGivenArchive(file, folder);

        snprintf(file, sizeof(file), "%s/subject.txt", source);
        if (access(file, F_OK) != 0)
            snprintf(file, sizeof(file), "%s/subject.html", source);
        if (access(file, F_OK) != 0
            || CreateTreeFromSubject(file, folder) != EXIT_SUCCESS)
        {
            UiWarning("No subject for the exercise %s.", node->name);
            failed++;
            continue;
        }
        created++;
    }

    char nodes_path[SIZE_OF_STRING + 20];
    snprintf(nodes_path, sizeof(nodes_path), "%s/%s", GetSubjectFolderPath(),
             NODES_FOLDER);
    char cleanup[SIZE_OF_STRING + 40];
    snprintf(cleanup, sizeof(cleanup), "rm -rf \"%s\"", nodes_path);
    if (system(cleanup) != 0)
        UiWarning("Impossible to remove %s.", nodes_path);

    UiSuccess("%d exercise%s of the graph created%s.", created,
              created == 1 ? "" : "s",
              skipped > 0 ? " (the locked ones are skipped)" : "");

    free(graph.nodes);
    return failed > 0 && created == 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}

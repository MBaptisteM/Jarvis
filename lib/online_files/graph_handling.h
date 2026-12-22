#ifndef GRAPH_HANDLING_H
#define GRAPH_HANDLING_H

// Look for a graph of exercises behind the repository, EXIT_SUCCESS if found
int GraphSearch(const char *repo_name);
// 1 if the last search found a graph
int GraphFound(void);
// Forget the graph of a previous search
void GraphForget(void);
// Forge page of the graph, NULL if none (static buffer)
const char *GraphUrl(void);
// Show the graph, level by level
void GraphPrint(void);
// Download every accessible exercise, create them in the repository
int GraphFillRepo(const char *repo_path);

#endif /* GRAPH_HANDLING_H */

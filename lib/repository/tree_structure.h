#ifndef TREE_STRUCTURE_H
#define TREE_STRUCTURE_H

// 1 when the folder only holds ".git"
int IsEmpty(const char *path);
// Remove everything but ".git"
int CleanFolder(const char *folder_path);
int IsDirectory(const char *path);
// Parent folder (malloc'd) of the first entry with this name under $HOME
char *FindFileBFS(const char *file_to_find);
// Parent (malloc'd) of the git repository "name", near cwd then $HOME
char *FindRootRepoNear(const char *name, int max_depth);

#endif /* TREE_STRUCTURE_H */

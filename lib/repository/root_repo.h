#ifndef ROOT_REPO_H
#define ROOT_REPO_H

// Root repository : holds every TP repository as a submodule

#define ROOT_REPO_NAME "EPITA-TPs"

// Existing local root (malloc'd, ends with '/'), NULL when there is none
char *RootFind(void);
// RootFind, else create it and ask about backups. NULL if not created
char *RootEnsure(void);
// 1 when the root is linked to a remote ("origin")
int RootHasBackup(const char *root);

#endif /* ROOT_REPO_H */

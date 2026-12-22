#ifndef PATHS_H
#define PATHS_H

// Folder of the installed commands
const char *GetCommandPath(void);
// Folder of the browser scripts and of the downloaded pages
const char *GetSubjectFolderPath(void);
// Jarvis data folder (malloc'd). 0 on success
int GetDotJarvisPath(char **path);
// Info file ("key" : "value" lines), malloc'd
char *GetInfoPath(void);

#endif /* PATHS_H */

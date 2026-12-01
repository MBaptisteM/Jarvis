#ifndef INFO_FILE_H
#define INFO_FILE_H

// Common size of the short string buffers
#define SIZE_OF_STRING 512

// 0 when found, *value is malloc'd
int ReadInfo(const char *key, char **value);
int WriteInfo(const char *key, const char *value);

// Lock between Jarvis processes, -1 when it can't be taken
int JarvisLockAcquire(const char *name);
void JarvisLockRelease(int fd);

#endif /* INFO_FILE_H */

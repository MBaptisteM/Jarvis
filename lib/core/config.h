#ifndef CONFIG_H
#define CONFIG_H

#include <stddef.h>

// Settings of the root repository (<root>/.jarvis_config)

#define TIDY_DEFAULT_MAX_LINES 30
#define TIDY_DEFAULT_MAX_ARGS 4
#define TIDY_LIMIT_MAX 100000

// Values of "auto_tidy" : what is done about tidy problems before a push
enum
{
    TIDY_MODE_OFF, // nothing
    TIDY_MODE_WARN, // check, then push anyway or cancel
    TIDY_MODE_FIX // fix what can be fixed, then ask for the rest
};

// Create the file with the default values when missing
void EnsureConfigFile(void);
int ConfigCreate(const char *root);
// "key" = setting name of the file. 0 on success
int SetConfigValue(const char *key, const char *value);

const char *GetDefaultLayerPrefix(const char *layer);
int IsLayerEnabled(const char *layer);
// Returned strings below are malloc'd
char *GetLayerPrefix(const char *layer);
char *GetOthersFolderName(void);
// Folders of the enabled layers for a bimester, ex : { "Y2", "S4", "B8" }
size_t GetLayerFolders(int bimester, char **folders);

int IsAutoFormatEnabled(void);
// malloc'd comma separated list, ex : ".c,.h"
char *GetFormatExtensions(void);
const char *GetDefaultFormatExtensions(void);
// " .C ++ " -> ".c++" (malloc'd), NULL when not an extension
char *NormalizeExtension(const char *input);

int GetTidyMode(void);
int GetTidyMaxLines(void);
int GetTidyMaxArgs(void);
int ParseTidyLimit(const char *value, int *limit);

#endif /* CONFIG_H */

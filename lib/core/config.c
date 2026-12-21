#include "config.h"

#include <ctype.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "root_repo.h"
#include "ui.h"

// Digits only, from 1 to TIDY_LIMIT_MAX. 0 on success
int ParseTidyLimit(const char *value, int *limit)
{
    size_t length = strlen(value);
    if (length == 0 || length > 6
        || strspn(value, "0123456789") != length)
        return EXIT_FAILURE;

    int number = atoi(value);
    if (number < 1 || number > TIDY_LIMIT_MAX)
        return EXIT_FAILURE;
    *limit = number;
    return EXIT_SUCCESS;
}

// Default folder prefix of a layer ("year", "semester" or "bimester")
const char *GetDefaultLayerPrefix(const char *layer)
{
    if (strcmp(layer, "year") == 0)
        return "Y";
    if (strcmp(layer, "semester") == 0)
        return "S";
    return "B";
}

// Tree configuration : stored in <root repository>/.jarvis_config
#define JARVIS_CONFIG_FILE_NAME ".jarvis_config"
#define DEFAULT_OTHERS_NAME "Others"
#define CONFIG_PREFIX_MAX 32
#define CONFIG_OTHERS_MAX 64
#define CONFIG_FORMAT_MAX 2048
#define CONFIG_EXTENSION_MAX 32

// Extensions handled by "jarvis format" by default
#define DEFAULT_FORMAT_EXTENSIONS                                              \
    ".cpp,.cc,.cxx,.c++,.cp,.hpp,.hh,.hxx,.h++,.inline.hpp,.inl,.tpp,.txx,"    \
    ".c,.h,.cu,.cuh,.ixx,.cppm,.mxx,.ccm,.js,.mjs,.cjs,.ts,.tsx,.cs,.java,"    \
    ".json,.ipynb,.m,.mm,.proto,.protodevel,.textproto,.textpb,.txtpb,"        \
    ".pb.txt,.asciipb,.td,.v,.vh,.sv,.svh"

typedef struct
{
    int enabled[3];
    char prefix[3][CONFIG_PREFIX_MAX + 1];
    char others[CONFIG_OTHERS_MAX + 1];
    int auto_format;
    int auto_tidy; // TIDY_MODE_*
    int tidy_max_lines;
    int tidy_max_args;
    char format_extensions[CONFIG_FORMAT_MAX + 1];
} JarvisConfig;

static const char *CONFIG_LAYERS[3] = { "year", "semester", "bimester" };

// Values of "auto_tidy", indexed by TIDY_MODE_*
static const char *CONFIG_TIDY_MODES[3] = { "off", "warn", "fix" };

// TIDY_MODE_* of a value, -1 if it is not valid ("on" is the old name of
// "warn")
static int __ConfigTidyMode(const char *value)
{
    if (strcmp(value, "on") == 0)
        return TIDY_MODE_WARN;
    for (int i = 0; i < 3; i++)
        if (strcmp(value, CONFIG_TIDY_MODES[i]) == 0)
            return i;
    return -1;
}

static JarvisConfig jarvis_config;
static int jarvis_config_loaded = 0;

static int __ConfigLayerIndex(const char *layer)
{
    for (int i = 0; i < 3; i++)
        if (strcmp(layer, CONFIG_LAYERS[i]) == 0)
            return i;
    return -1;
}

static int __ConfigValidPrefix(const char *prefix)
{
    size_t length = strlen(prefix);
    if (length == 0 || length > CONFIG_PREFIX_MAX || prefix[0] == '.')
        return 0;
    for (size_t i = 0; i < length; i++)
    {
        unsigned char c = (unsigned char)prefix[i];
        if (!isalnum(c) && c != '-' && c != '_' && c != '.')
            return 0;
    }
    return 1;
}

// Turn what the user typed into an extension : spaces are ignored, the case
// too, and the leading dot is optional (" .C ++ ", "c++" -> ".c++"). NULL when
// it can't be a valid extension. The result is malloc'd.
char *NormalizeExtension(const char *input)
{
    if (input == NULL)
        return NULL;

    size_t length = strlen(input);
    char *clean = malloc(length + 2);
    if (clean == NULL)
        err(EXIT_FAILURE, "malloc");

    // Without spaces, lower case, and without the leading dot(s)
    size_t k = 0;
    clean[k++] = '.';
    int leading = 1;
    for (size_t i = 0; i < length; i++)
    {
        unsigned char c = (unsigned char)input[i];
        if (isspace(c))
            continue;
        if (leading && c == '.')
            continue;
        leading = 0;
        clean[k++] = (char)tolower(c);
    }
    clean[k] = '\0';

    // At least one character after the dot, not too long
    int valid = k > 1 && k - 1 <= CONFIG_EXTENSION_MAX;
    for (size_t i = 1; valid && i < k; i++)
    {
        unsigned char c = (unsigned char)clean[i];
        if (!isalnum(c) && c != '.' && c != '+' && c != '-' && c != '_')
            valid = 0;
        // No empty part (".c..h") and no trailing dot
        if (c == '.' && (clean[i + 1] == '.' || clean[i + 1] == '\0'))
            valid = 0;
    }

    if (!valid)
    {
        free(clean);
        return NULL;
    }
    return clean;
}

// A list of extensions : ".c,.h" (each one already normalized, no duplicate
// checking)
static int __ConfigValidExtensions(const char *list)
{
    if (strlen(list) > CONFIG_FORMAT_MAX)
        return 0;

    char *copy = strdup(list);
    if (copy == NULL)
        err(EXIT_FAILURE, "strdup");

    int valid = 1;
    char *save = NULL;
    for (char *token = strtok_r(copy, ",", &save); valid && token != NULL;
         token = strtok_r(NULL, ",", &save))
    {
        char *normalized = NormalizeExtension(token);
        valid = normalized != NULL && strcmp(normalized, token) == 0;
        free(normalized);
    }

    free(copy);
    return valid;
}

// The name of the "Others" folder is a single folder name
static int __ConfigValidOthers(const char *name)
{
    size_t length = strlen(name);
    if (length == 0 || length > CONFIG_OTHERS_MAX || name[0] == '.')
        return 0;
    for (size_t i = 0; i < length; i++)
    {
        unsigned char c = (unsigned char)name[i];
        if (c == '/' || c == '\\' || c == '"' || c == '\'' || c == '='
            || iscntrl(c))
            return 0;
    }
    return 1;
}

static void __ConfigDefaults(JarvisConfig *config)
{
    for (int i = 0; i < 3; i++)
    {
        config->enabled[i] = i != 0;
        snprintf(config->prefix[i], sizeof(config->prefix[i]), "%s",
                 GetDefaultLayerPrefix(CONFIG_LAYERS[i]));
    }
    snprintf(config->others, sizeof(config->others), "%s", DEFAULT_OTHERS_NAME);
    config->auto_format = 0;
    config->auto_tidy = TIDY_MODE_OFF;
    config->tidy_max_lines = TIDY_DEFAULT_MAX_LINES;
    config->tidy_max_args = TIDY_DEFAULT_MAX_ARGS;
    snprintf(config->format_extensions, sizeof(config->format_extensions), "%s",
             DEFAULT_FORMAT_EXTENSIONS);
}

// Config file inside a root repository (malloc'd)
static char *__ConfigPathIn(const char *root)
{
    size_t length = strlen(root);
    while (length > 1 && root[length - 1] == '/')
        length--;

    char *path = NULL;
    if (asprintf(&path, "%.*s/%s", (int)length, root, JARVIS_CONFIG_FILE_NAME)
        < 0)
        err(EXIT_FAILURE, "asprintf");
    return path;
}

// Path of the config file (malloc'd), NULL when the root repository is unknown
static char *__ConfigPath(void)
{
    char *root = RootFind();
    if (root == NULL)
        return NULL;

    char *path = __ConfigPathIn(root);
    free(root);
    return path;
}

// Write the config (atomically). 0 on success.
static int __ConfigWrite(const char *path, const JarvisConfig *config)
{
    size_t tmp_size = strlen(path) + sizeof(".tmp");
    char *tmp = malloc(tmp_size);
    if (tmp == NULL)
        err(EXIT_FAILURE, "malloc");
    snprintf(tmp, tmp_size, "%s.tmp", path);

    FILE *file = fopen(tmp, "w");
    if (file == NULL)
    {
        free(tmp);
        return EXIT_FAILURE;
    }

    int failed = 0;
    failed |= fprintf(file,
                      "# Jarvis tree configuration (shared with every Jarvis "
                      "using this root repository).\n"
                      "# Edit it with 'jarvis custom'.\n")
        < 0;
    for (int i = 0; i < 3; i++)
        failed |= fprintf(file, "layer_%s = %s\n", CONFIG_LAYERS[i],
                          config->enabled[i] ? "on" : "off")
            < 0;
    for (int i = 0; i < 3; i++)
        failed |= fprintf(file, "prefix_%s = %s\n", CONFIG_LAYERS[i],
                          config->prefix[i])
            < 0;
    failed |= fprintf(file, "others_name = %s\n", config->others) < 0;
    failed |=
        fprintf(file, "auto_format = %s\n", config->auto_format ? "on" : "off")
        < 0;
    failed |=
        fprintf(file, "auto_tidy = %s\n", CONFIG_TIDY_MODES[config->auto_tidy])
        < 0;
    failed |= fprintf(file, "tidy_max_lines = %d\n", config->tidy_max_lines) < 0;
    failed |= fprintf(file, "tidy_max_args = %d\n", config->tidy_max_args) < 0;
    failed |=
        fprintf(file, "format_extensions = %s\n", config->format_extensions)
        < 0;
    failed |= fclose(file) != 0;

    if (!failed && rename(tmp, path) != 0)
        failed = 1;
    if (failed)
        remove(tmp);
    free(tmp);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

static char *__ConfigTrim(char *str)
{
    while (isspace((unsigned char)*str))
        str++;
    size_t length = strlen(str);
    while (length > 0 && isspace((unsigned char)str[length - 1]))
        str[--length] = '\0';
    return str;
}

// Apply one "key = value" to a config. 0 if it was accepted.
static int __ConfigApply(JarvisConfig *config, const char *key,
                         const char *value)
{
    if (strncmp(key, "layer_", 6) == 0)
    {
        int index = __ConfigLayerIndex(key + 6);
        if (index < 0
            || (strcmp(value, "on") != 0 && strcmp(value, "off") != 0))
            return EXIT_FAILURE;
        config->enabled[index] = strcmp(value, "on") == 0;
        return EXIT_SUCCESS;
    }
    if (strncmp(key, "prefix_", 7) == 0)
    {
        int index = __ConfigLayerIndex(key + 7);
        if (index < 0 || !__ConfigValidPrefix(value))
            return EXIT_FAILURE;
        snprintf(config->prefix[index], sizeof(config->prefix[index]), "%s",
                 value);
        return EXIT_SUCCESS;
    }
    if (strcmp(key, "others_name") == 0)
    {
        if (!__ConfigValidOthers(value))
            return EXIT_FAILURE;
        snprintf(config->others, sizeof(config->others), "%s", value);
        return EXIT_SUCCESS;
    }
    if (strcmp(key, "auto_format") == 0)
    {
        if (strcmp(value, "on") != 0 && strcmp(value, "off") != 0)
            return EXIT_FAILURE;
        config->auto_format = strcmp(value, "on") == 0;
        return EXIT_SUCCESS;
    }
    if (strcmp(key, "auto_tidy") == 0)
    {
        int mode = __ConfigTidyMode(value);
        if (mode < 0)
            return EXIT_FAILURE;
        config->auto_tidy = mode;
        return EXIT_SUCCESS;
    }
    if (strcmp(key, "tidy_max_lines") == 0)
        return ParseTidyLimit(value, &config->tidy_max_lines);
    if (strcmp(key, "tidy_max_args") == 0)
        return ParseTidyLimit(value, &config->tidy_max_args);
    if (strcmp(key, "format_extensions") == 0)
    {
        if (!__ConfigValidExtensions(value))
            return EXIT_FAILURE;
        snprintf(config->format_extensions, sizeof(config->format_extensions),
                 "%s", value);
        return EXIT_SUCCESS;
    }
    return EXIT_FAILURE;
}

// Load the config once per process. Created with the default values when the
// file does not exist. Without a root repository, the defaults are used (and
// nothing is cached, so the file is read as soon as the root exists).
static void __ConfigLoad(void)
{
    if (jarvis_config_loaded)
        return;

    JarvisConfig config;
    __ConfigDefaults(&config);

    char *path = __ConfigPath();
    if (path == NULL)
    {
        jarvis_config = config;
        return;
    }

    FILE *file = fopen(path, "r");
    if (file == NULL)
    {
        if (access(path, F_OK) != 0)
            __ConfigWrite(path, &config);
    }
    else
    {
        char *line = NULL;
        size_t capacity = 0;
        while (getline(&line, &capacity, file) >= 0)
        {
            char *content = __ConfigTrim(line);
            if (content[0] == '#' || content[0] == '\0')
                continue;

            char *equal = strchr(content, '=');
            if (equal == NULL)
                continue;
            *equal = '\0';
            __ConfigApply(&config, __ConfigTrim(content),
                          __ConfigTrim(equal + 1));
        }
        free(line);
        fclose(file);
    }

    free(path);
    jarvis_config = config;
    jarvis_config_loaded = 1;
}

// Make sure the config file exists in the root repository (created with the
// default values otherwise)
void EnsureConfigFile(void)
{
    __ConfigLoad();
}

// Change one setting ("layer_<layer>" = on/off, "prefix_<layer>" = text,
// "others_name" = folder name, "auto_format" = on/off, "auto_tidy" =
// off/warn/fix, "format_extensions" = ".c,.h" list) and save it. 0 on success.
int SetConfigValue(const char *key, const char *value)
{
    __ConfigLoad();

    char *path = __ConfigPath();
    if (path == NULL)
        return EXIT_FAILURE;

    JarvisConfig updated = jarvis_config;
    int result = __ConfigApply(&updated, key, value);
    if (result == EXIT_SUCCESS)
        result = __ConfigWrite(path, &updated);
    free(path);

    if (result == EXIT_SUCCESS)
    {
        jarvis_config = updated;
        jarvis_config_loaded = 1;
    }
    return result;
}

// Is this layer used to classify the repositories ?
int IsLayerEnabled(const char *layer)
{
    __ConfigLoad();

    int index = __ConfigLayerIndex(layer);
    return index < 0 ? 0 : jarvis_config.enabled[index];
}

// Folder prefix of a layer (malloc'd, the caller must free it)
char *GetLayerPrefix(const char *layer)
{
    __ConfigLoad();

    int index = __ConfigLayerIndex(layer);
    char *value = strdup(index < 0 ? GetDefaultLayerPrefix(layer)
                                   : jarvis_config.prefix[index]);
    if (value == NULL)
        err(EXIT_FAILURE, "strdup");
    return value;
}

// Name of the folder used when the course can't be deduced ("Others" by
// default), malloc'd, the caller must free it
char *GetOthersFolderName(void)
{
    __ConfigLoad();

    char *value = strdup(jarvis_config.others);
    if (value == NULL)
        err(EXIT_FAILURE, "strdup");
    return value;
}

// Is "jarvis format" run before each "jarvis push" ? (off by default)
int IsAutoFormatEnabled(void)
{
    __ConfigLoad();
    return jarvis_config.auto_format;
}

// What "jarvis tidy" does before a push : TIDY_MODE_* (off by default)
int GetTidyMode(void)
{
    __ConfigLoad();
    return jarvis_config.auto_tidy;
}

int GetTidyMaxLines(void)
{
    __ConfigLoad();
    return jarvis_config.tidy_max_lines;
}

int GetTidyMaxArgs(void)
{
    __ConfigLoad();
    return jarvis_config.tidy_max_args;
}

// Create the config file of a new root repository, existing one kept
int ConfigCreate(const char *root)
{
    char *path = __ConfigPathIn(root);
    int result = EXIT_SUCCESS;
    if (access(path, F_OK) != 0)
    {
        JarvisConfig config;
        __ConfigDefaults(&config);
        result = __ConfigWrite(path, &config);
    }
    free(path);
    return result;
}

const char *GetDefaultFormatExtensions(void)
{
    return DEFAULT_FORMAT_EXTENSIONS;
}

// Extensions handled by "jarvis format", comma separated (malloc'd, the caller
// must free it)
char *GetFormatExtensions(void)
{
    __ConfigLoad();

    char *value = strdup(jarvis_config.format_extensions);
    if (value == NULL)
        err(EXIT_FAILURE, "strdup");
    return value;
}

// Folder names (malloc'd, outermost first) of the enabled layers for a
// bimester number : ex : { "Y2", "S4", "B8" }. Returns how many there are
// (0 to 3, 0 means the repositories go directly in the root repository).
size_t GetLayerFolders(int bimester, char **folders)
{
    int semester = bimester / 2 + bimester % 2;
    int year = semester / 2 + semester % 2;

    const char *layers[3] = { "year", "semester", "bimester" };
    int numbers[3] = { year, semester, bimester };

    size_t count = 0;
    for (int i = 0; i < 3; i++)
    {
        if (!IsLayerEnabled(layers[i]))
            continue;

        char *prefix = GetLayerPrefix(layers[i]);
        size_t size = strlen(prefix) + 16;
        folders[count] = malloc(size);
        if (folders[count] == NULL)
            err(EXIT_FAILURE, "malloc");
        snprintf(folders[count], size, "%s%d", prefix, numbers[i]);
        free(prefix);
        count++;
    }

    return count;
}

/*
 * windows_files.c - files, folders and the environment on Windows, under
 * files.c: UTF-8 inside the engine, the system's wide calls outside
 * (windows_compat.h). Not in the original.
 */

#include <windows.h>
#include <shlobj.h>
#include <string.h>

#include "platform.h"
#include "platforms/backend.h"

enum {
    PATH_UNITS = 1024,          /* the engine's own paths */
    ENV_MAX = 32                /* variables that the engine reads */
};

/* The GOG release's installer keeps the folder there (the value "path").
 * It is a 32 bit program: on 64 bit Windows the key is under WOW6432Node,
 * which KEY_WOW64_32KEY opens. */
#define GOG_KEY L"SOFTWARE\\GOG.com\\Games\\1207658811"
#define GOG_VALUE L"path"

/* ---- text ------------------------------------------------------------- */

int windows_wide(const char *text, wchar_t *out, int max)
{
    if (MultiByteToWideChar(CP_UTF8, 0, text, -1, out, max) > 0) {
        return 1;
    }
    out[0] = 0;
    return 0;
}

int windows_utf8(const wchar_t *text, char *out, int max)
{
    if (WideCharToMultiByte(CP_UTF8, 0, text, -1, out, max, NULL, NULL) > 0) {
        return 1;
    }
    out[0] = 0;
    return 0;
}

/* The engine's paths have only '/'. */
static void to_slashes(char *path)
{
    for (; *path != 0; path++) {
        if (*path == '\\') {
            *path = '/';
        }
    }
}

/* ---- the C library's calls -------------------------------------------- */

FILE *windows_fopen(const char *path, const char *mode)
{
    wchar_t name[PATH_UNITS], how[8];
    char binary[8];

    snprintf(binary, sizeof(binary), "%s%s", mode, strchr(mode, 'b') != NULL ? "" : "b");
    if (!windows_wide(path, name, PATH_UNITS) || !windows_wide(binary, how, 8)) {
        return NULL;
    }
    return _wfopen(name, how);
}

int windows_remove(const char *path)
{
    wchar_t name[PATH_UNITS];

    return windows_wide(path, name, PATH_UNITS) ? _wremove(name) : -1;
}

int windows_mkdir(const char *path)
{
    wchar_t name[PATH_UNITS];

    return windows_wide(path, name, PATH_UNITS) ? _wmkdir(name) : -1;
}

/* As getenv: the text stays valid until the variable changes. The game's
 * own variables hold folders and files, which get '/'. */
char *windows_getenv(const char *name)
{
    static struct {
        char name[48];
        char *value;
    } kept[ENV_MAX];
    wchar_t key[48], value[PATH_UNITS];
    char text[PATH_UNITS * 3];
    DWORD n;
    int i;

    if (!windows_wide(name, key, 48)) {
        return NULL;
    }
    SetLastError(ERROR_SUCCESS);
    n = GetEnvironmentVariableW(key, value, PATH_UNITS);
    if (n >= PATH_UNITS || (n == 0 && GetLastError() != ERROR_SUCCESS)
        || !windows_utf8(value, text, (int)sizeof(text))) {
        return NULL;
    }
    if (strncmp(name, "SANITARIUM_", 11) == 0) {
        to_slashes(text);
    }
    for (i = 0; i < ENV_MAX - 1 && kept[i].value != NULL && strcmp(kept[i].name, name) != 0; i++) {
    }
    if (kept[i].value == NULL || strcmp(kept[i].name, name) != 0 || strcmp(kept[i].value, text) != 0) {
        free(kept[i].value);
        kept[i].value = malloc(strlen(text) + 1);
        if (kept[i].value == NULL) {
            return NULL;
        }
        strcpy(kept[i].value, text);
        snprintf(kept[i].name, sizeof(kept[i].name), "%s", name);
    }
    return kept[i].value;
}

int windows_setenv(const char *name, const char *value, int overwrite)
{
    wchar_t key[48], text[PATH_UNITS];

    if (!overwrite && windows_getenv(name) != NULL) {
        return 0;
    }
    if (!windows_wide(name, key, 48) || !windows_wide(value, text, PATH_UNITS)) {
        return -1;
    }
    return SetEnvironmentVariableW(key, text) ? 0 : -1;
}

/* The C library has no line buffers, and refuses a size of 0. */
int windows_setvbuf(FILE *f, char *buffer, int mode, size_t size)
{
    if (mode == _IOLBF) {
        return (setvbuf)(f, NULL, _IONBF, 0);
    }
    return (setvbuf)(f, buffer, mode, size);
}

/* ---- files ------------------------------------------------------------ */

int backend_find_in_dir(const char *dir, const char *name, char *out, size_t size)
{
    wchar_t path[PATH_UNITS];
    char on_disk[MAX_PATH * 3];
    WIN32_FIND_DATAW found;
    HANDLE h;

    /* A wildcard in a name would match another file. */
    snprintf(out, size, "%s/%s", dir, name);
    if (strpbrk(name, "*?") != NULL || !windows_wide(out, path, PATH_UNITS)) {
        return 0;
    }
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
    }
    h = FindFirstFileW(path, &found);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    FindClose(h);
    if (windows_utf8(found.cFileName, on_disk, (int)sizeof(on_disk)) && _stricmp(on_disk, name) == 0) {
        snprintf(out, size, "%s/%s", dir, on_disk);
    }
    return 1;
}

int backend_make_dir(const char *path)
{
    wchar_t name[PATH_UNITS];

    return windows_wide(path, name, PATH_UNITS)
           && (CreateDirectoryW(name, NULL) || GetLastError() == ERROR_ALREADY_EXISTS);
}

u64 platform_file_size(FILE *f)
{
    __int64 size;

    if (_fseeki64(f, 0, SEEK_END) != 0 || (size = _ftelli64(f)) < 0 || _fseeki64(f, 0, SEEK_SET) != 0) {
        return 0;
    }
    return (u64)size;
}

int platform_file_seek(FILE *f, u64 at)
{
    return _fseeki64(f, (__int64)at, SEEK_SET) == 0;
}

/* ---- folders ---------------------------------------------------------- */

/* The GOG release's folder, from its installer's key. */
static int gog_folder(char *out, size_t size)
{
    wchar_t path[PATH_UNITS];
    DWORD bytes = sizeof(path) - sizeof(path[0]), type = 0;
    HKEY key;
    LONG result;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, GOG_KEY, 0, KEY_QUERY_VALUE | KEY_WOW64_32KEY, &key)
        != ERROR_SUCCESS) {
        return 0;
    }
    memset(path, 0, sizeof(path));
    result = RegQueryValueExW(key, GOG_VALUE, NULL, &type, (BYTE *)path, &bytes);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS || type != REG_SZ || path[0] == 0
        || !windows_utf8(path, out, (int)size)) {
        return 0;
    }
    to_slashes(out);
    return 1;
}

/* The program's folder and data/ in it, then where GOG's installers put
 * the game: the key's folder, the older and newer installers' defaults,
 * GOG Galaxy's. */
int backend_data_dir_candidates(char paths[][1024], int max)
{
    static const char *const program_files[] = { "GOG.com/Sanitarium", "GOG Galaxy/Games/Sanitarium" };
    wchar_t exe[PATH_UNITS];
    char folder[1024], *slash;
    const char *programs;
    DWORD n = GetModuleFileNameW(NULL, exe, PATH_UNITS);
    size_t i;
    int count = 0;

    if (n > 0 && n < PATH_UNITS && windows_utf8(exe, folder, 1000)) {
        to_slashes(folder);
        slash = strrchr(folder, '/');
        if (slash != NULL) {
            *slash = 0;
        }
        if (count < max) {
            snprintf(paths[count++], 1024, "%s", folder);
        }
        if (count < max) {
            snprintf(paths[count++], 1024, "%.1000s/data", folder);
        }
    }
    if (count < max && gog_folder(paths[count], 1024)) {
        count++;
    }
    if (count < max) {
        snprintf(paths[count++], 1024, "C:/GOG Games/Sanitarium");
    }
    programs = getenv("ProgramFiles(x86)");
    if (programs == NULL) {
        programs = getenv("ProgramFiles");
    }
    for (i = 0; programs != NULL && i < SAN_ARRAY_SIZE(program_files); i++) {
        if (count < max) {
            snprintf(paths[count], 1024, "%.900s/%s", programs, program_files[i]);
            to_slashes(paths[count++]);
        }
    }
    return count;
}

/* %APPDATA%. */
void backend_user_data_dir(char *out, size_t size)
{
    wchar_t path[MAX_PATH];
    const char *env;

    if (SHGetFolderPathW(NULL, CSIDL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, path) == S_OK
        && windows_utf8(path, out, (int)size)) {
        to_slashes(out);
        return;
    }
    env = getenv("APPDATA");
    snprintf(out, size, "%s", env != NULL ? env : ".");
}

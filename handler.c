#include "lib/inih/ini.h"
#include "lib/uri_encode/uri_encode.h"
#include <libgen.h>
#include <linux/limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

typedef enum {
    CMD_INVALID = -1,
    CMD_GIT = 0,
    CMD_SVN = 1,
    CMD_LOCAL = 2
} CommandType;

typedef struct {
    const char *clone_dir;
} Config;

char *error = NULL;
CommandType cmd_t;

static CommandType parse_input(const char *input, const char **output) {
    if (!input || !output) {
        error = "input or output were NULL";
        return CMD_INVALID;
    }

    if (strncmp(input, "nvim://", 7) != 0) {
        error = "prefix not meant to be handled by this handler";
        return CMD_INVALID;
    }

    const char *url = input + 7;
    CommandType cmd = CMD_INVALID;

    if (strncmp(url, "git?url=", 8) == 0) {
        url += 8;
        cmd = CMD_GIT;
    } else if (strncmp(url, "svn?url=", 8) == 0) {
        url += 8;
        cmd = CMD_SVN;
    } else if (strncmp(url, "local?url=", 10) == 0) {
        url += 10;
        cmd = CMD_LOCAL;
    } else {
        error = "invalid command or missing ?url= parameter";
        return CMD_INVALID;
    }

    *output = url;
    return cmd;
}

static int handler(void *cfg, const char *section, const char *name,
                   const char *value) {
    Config *config = (Config *)cfg;
#define MATCH(s, n) strcmp(section, s) == 0 && strcmp(name, n) == 0
    char *cmd = NULL;

    switch (cmd_t) {
    case CMD_GIT:
        cmd = "git";
        break;
    case CMD_SVN:
        cmd = "svn";
        break;
    default:
        cmd = NULL;
        break;
    }

    if (cmd == NULL) {
        return 0;
    }

    if (MATCH(cmd, "clone_dir")) {
        config->clone_dir = strdup(value);
    } else {
        return 0; /* unknown section/name, error */
    }
    return 1;
}

static inline int handle_git(const char *remote, const char *path) {
    printf("Remote: %s\nPath: %s\n", remote, path);
    error = "TODO: implement `handle_git()`";
    return 1;
}

static inline int handle_svn(const char *remote, const char *path) {
    printf("Remote: %s\nPath: %s\n", remote, path);
    error = "TODO: implement `handle_svn()`";
    return 1;
}

static inline int mkdir_p(const char *path, mode_t mode) {
    error = "TODO: implement `mkdir_p()`";
    return 1;
}

static int file_exists(const char *filename) {
    struct stat buffer;
    if (stat(filename, &buffer) == 0) {
        return S_ISREG(buffer.st_mode);
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        return 1;
    }

    const char *out = NULL;
    cmd_t = parse_input(argv[1], &out);

    if (cmd_t == CMD_INVALID) {
        fprintf(stderr, "%s%s", error, "...");
        getchar();
        return 1;
    }

    if (cmd_t == CMD_LOCAL) {
        fprintf(stderr, "TODO: Implement CMD_LOCAL branch...");
        getchar();
        return 1;
    }

    size_t len = strlen(out);
    char decoded_uri[len + 1];
    decoded_uri[0] = '\0';
    uri_decode(out, len, decoded_uri);

    char *uri = strdup(decoded_uri);
    char *reponame = basename(uri);
    free(uri);

    Config config;
    char config_path[PATH_MAX];
    snprintf(config_path, PATH_MAX, "%s/%s/%s", getenv("XDG_CONFIG_HOME"),
             "nvim-desktop-handler", "config.ini");
    if (!file_exists(config_path)) {
        // best effort
        snprintf(config_path, PATH_MAX, "%s/%s", getenv("PWD"), "config.ini");
    }
    if (!file_exists(config_path)) {
        fprintf(stderr, "config file could not be found...");
        getchar();
        return 1;
    }

    if (ini_parse(config_path, handler, &config) < 0) {
        fprintf(stderr, "failed to parse config.ini...");
        getchar();
        return 1;
    }

    int mkdir_err = mkdir_p(config.clone_dir, 0777);
    if (mkdir_err > 0) {
        fprintf(stderr, "%s%s", error, "...");
        getchar();
        return 1;
    }
    if (mkdir_err < 0) {
        // perror already called by `mkdir_p()` function
        getchar();
        return EXIT_FAILURE;
    }

    switch (cmd_t) {
    case CMD_GIT: {
        char *dir = strdup(reponame);
        char *ext = strrchr(dir, '.');
        if (ext && strcmp(ext, ".git") == 0) {
            *ext = '\0';
        }

        int len = strlen(config.clone_dir) + strlen(dir) +
                  1 + // 1 => '/' character
                  1;  // 1 => '\0' character
        char path[len];
        snprintf(path, len, "%s/%s", config.clone_dir, dir);
        free(dir);

        if (handle_git(decoded_uri, path) != 0) {
            fprintf(stderr, "%s%s", error, "...");
            getchar();
            return 1;
        }
    } break;

    case CMD_SVN: {
        int len = strlen(config.clone_dir) + strlen(reponame) +
                  1 + // 1 => '/' character
                  1;  // 1 => '\0' character
        char path[len];
        snprintf(path, len, "%s/%s", config.clone_dir, reponame);

        if (handle_svn(decoded_uri, path) != 0) {
            fprintf(stderr, "%s%s", error, "...");
            getchar();
            return 1;
        }
    } break;

    default:
        fprintf(stderr,
                "unreachable condition reached, critical bug encountered\n");
        getchar();
        return 1;
    }

    return 0;
}

// Copyright (C) 2026 Jelius Basumatary <personal@jelius.dev>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lib/inih/ini.h"
#include "lib/mkdir/mkdir.h"
#include "lib/uri_encode/uri_encode.h"
#include <errno.h>
#include <libgen.h>
#include <linux/limits.h>
#include <spawn.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

typedef enum {
    CMD_INVALID = -1,
    CMD_GIT = 0,
    CMD_SVN = 1,
    CMD_LOCAL = 2
} CommandType;

typedef struct {
    char *clone_dir;
} Config;

extern char **environ;
char *error = NULL;
CommandType cmd_t;

static inline int handle_local(const char *path);

static CommandType parse_input(const char *input, const char **output) {
    if (!input || !output) {
        error = "input or output were NULL";
        return CMD_INVALID;
    }

    if (strncmp(input, "nvim://", 7) != 0) {
        // compat for file managers: right click -> open with
        int status = handle_local(input);
        if (status != 0) { // compatibility mode: attempt to open as file or
                           // directory failed
            fprintf(stderr,
                    "compat error: %s, this was caused by compatibility mode "
                    "intervention\n",
                    error);
            error = "error: compat mode failed BUT prefix was not meant to be "
                    "handled by this handler anyway";
            return CMD_INVALID;
        }
        // status == 0, exit gracefully here itself.
        exit(0);
    }

    const char *url = input + 7;
    CommandType cmd = CMD_INVALID;

    if (strncmp(url, "git?url=", 8) == 0) {
        url += 8;
        cmd = CMD_GIT;
    } else if (strncmp(url, "svn?url=", 8) == 0) {
        url += 8;
        cmd = CMD_SVN;
    } else if (strncmp(url, "local?path=", 10) == 0) {
        url += 11;
        cmd = CMD_LOCAL;
    } else {
        error = "invalid command or parameter";
        return CMD_INVALID;
    }

    *output = url;
    return cmd;
}

static int ini_parser_cb(void *cfg, const char *section, const char *name,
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

static inline int open_neovim(const char **path, const size_t len,
                              int skip_chdir) {
    pid_t pid;
    // NOTE: My neovim dotfiles is derived from kickstart.nvim, and in
    // kickstart.nvim you can do `<leader>sf` to open Telescope.nvim, telescope
    // only searches using your working directory, if for example
    // you do `nvim ~/Development/jelius-sama/main.py` while your working
    // directory was in `~/Downloads/`, when you then do `<leader>sf` in that
    // workspace, instead of looking for stuff in the directory where `main.py`
    // file resides, it instead searches for `~/Downloads/`, this is probably
    // not a bug and is the intended feature.
    // Either way, if we don't `chdir()` `<leader>sf` is mostly useless when
    // opened in file mode, maybe we could get the parent of the file and chdir
    // into that?
    if (!skip_chdir) {
        if (len > 1) {
            error = "cannot open neovim on multiple directories";
            return 1;
        }
        if (chdir(path[0]) != 0) {
            error = strerror(errno);
            return 1;
        }
    }

    char *argv[len + 2];

    if (skip_chdir) {
        argv[0] = "nvim";
        printf("opening Neovim in");
        for (size_t i = 0; i < len; i++) {
            argv[i + 1] = (char *)path[i];
            if (i == 0) {
                printf(" %s", path[i]);
            } else {
                printf(", %s", path[i]);
            }
        }
        argv[len + 1] = NULL;
        printf("...\n");
    } else {
        argv[0] = "nvim";
        argv[1] = ".";
        argv[2] = NULL;
        printf("opening Neovim in %s...\n", path[0]);
    }

    int status = posix_spawnp(&pid, "nvim", NULL, NULL, argv, environ);
    if (status != 0) {
        error = strerror(errno);
        return 1;
    }

    int child_status;
    if (waitpid(pid, &child_status, 0) == -1) {
        error = strerror(errno);
        return 1;
    }

    if (WIFEXITED(child_status) && WEXITSTATUS(child_status) != 0) {
        if (asprintf(&error, "neovim exited with code: %d",
                     WEXITSTATUS(child_status)) < 0) {
            error = "out of memory error, buy more memory when the great "
                    "memory crisis of 2026 is over";
        }
        return -1;
    } else if (WIFSIGNALED(child_status)) {
        if (asprintf(&error, "neovim killed by signal: %d",
                     WTERMSIG(child_status)) < 0) {
            error = "out of memory error, buy more memory when the great "
                    "memory crisis of 2026 is over";
        }
        return -1;
    }
    return 0;
}

static inline int handle_git(const char *remote, const char *repo_path,
                             const char *clone_dir) {
    pid_t pid;
    const char *argv[] = {"git", "-C", clone_dir, "clone", remote, NULL};
    printf("cloning repository into %s...\n", repo_path);

    int child_status;
    int status;

    struct stat stats;
    if (stat(repo_path, &stats) == 0 && !S_ISDIR(stats.st_mode)) {
        if (asprintf(&error, "a file at path %s exists cannot proceed",
                     repo_path) < 0) {
            error = "out of memory error, buy more memory when the great "
                    "memory crisis of 2026 is over";
        }
        return -1;
    }

    if (stat(repo_path, &stats) != 0) {
        status =
            posix_spawnp(&pid, "git", NULL, NULL, (char *const *)argv, environ);
        if (status != 0) {
            error = strerror(errno);
            return 1;
        }

        if (waitpid(pid, &child_status, 0) == -1) {
            error = strerror(errno);
            return 1;
        }

        if (WIFEXITED(child_status) && WEXITSTATUS(child_status) != 0) {
            if (asprintf(&error, "git clone exited with code: %d",
                         WEXITSTATUS(child_status)) < 0) {
                error = "out of memory error, buy more memory when the great "
                        "memory crisis of 2026 is over";
            }
            return -1;
        } else if (WIFSIGNALED(child_status)) {
            if (asprintf(&error, "git clone killed by signal: %d",
                         WTERMSIG(child_status)) < 0) {
                error = "out of memory error, buy more memory when the great "
                        "memory crisis of 2026 is over";
            }
            return -1;
        }
    } else {
        printf("%s already exists, skipped cloning again\n", repo_path);
    }

    const char *paths[] = {repo_path};
    return open_neovim(paths, 1, 0);
}

static inline int handle_svn(const char *remote, const char *repo_path) {
    pid_t pid;
    const char *argv[] = {"svn", "checkout", remote, repo_path, NULL};
    printf("checking out repository into %s...\n", repo_path);

    int child_status;
    int status;

    struct stat stats;
    if (stat(repo_path, &stats) == 0 && !S_ISDIR(stats.st_mode)) {
        if (asprintf(&error, "a file at path %s exists cannot proceed",
                     repo_path) < 0) {
            error = "out of memory error, buy more memory when the great "
                    "memory crisis of 2026 is over";
        }
        return -1;
    }

    if (stat(repo_path, &stats) != 0) {
        status =
            posix_spawnp(&pid, "svn", NULL, NULL, (char *const *)argv, environ);
        if (status != 0) {
            error = strerror(errno);
            return 1;
        }

        if (waitpid(pid, &child_status, 0) == -1) {
            error = strerror(errno);
            return 1;
        }

        if (WIFEXITED(child_status) && WEXITSTATUS(child_status) != 0) {
            if (asprintf(&error, "svn checkout exited with code: %d",
                         WEXITSTATUS(child_status)) < 0) {
                error = "out of memory error, buy more memory when the great "
                        "memory crisis of 2026 is over";
            }
            return -1;
        } else if (WIFSIGNALED(child_status)) {
            if (asprintf(&error, "svn checkout killed by signal: %d",
                         WTERMSIG(child_status)) < 0) {
                error = "out of memory error, buy more memory when the great "
                        "memory crisis of 2026 is over";
            }
            return -1;
        }
    } else {
        printf("%s already exists, skipped checking out again\n", repo_path);
    }

    const char *paths[] = {repo_path};
    return open_neovim(paths, 1, 0);
}

static inline int handle_local(const char *path) {
    struct stat stats;
    int status;
    const char *paths[] = {path};

    if (stat(path, &stats) == 0) {
        if (!S_ISDIR(stats.st_mode)) {
            status = open_neovim(paths, 1, 1);
        } else {
            status = open_neovim(paths, 1, 0);
        }
    } else {
        error =
            "local path is either invalid or you don't have enough permissions";
        return -1;
    }

    return status;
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
        pid_t pid;
        char *args[] = {"nvim", NULL};
        int status = posix_spawnp(&pid, "nvim", NULL, NULL, args, environ);
        if (status != 0) {
            fprintf(stderr, "%s...", strerror(errno));
            getchar();
            return 1;
        }

        int child_status;
        if (waitpid(pid, &child_status, 0) == -1) {
            fprintf(stderr, "%s...", strerror(errno));
            getchar();
            return 1;
        }

        if (WIFEXITED(child_status) && WEXITSTATUS(child_status) != 0) {
            if (asprintf(&error, "neovim exited with code: %d",
                         WEXITSTATUS(child_status)) < 0) {
                error = "out of memory error, buy more memory when the great "
                        "memory crisis of 2026 is over";
            }
            fprintf(stderr, "%s...", error);
            getchar();
            return 1;
        } else if (WIFSIGNALED(child_status)) {
            if (asprintf(&error, "neovim killed by signal: %d",
                         WTERMSIG(child_status)) < 0) {
                error = "out of memory error, buy more memory when the great "
                        "memory crisis of 2026 is over";
            }
            fprintf(stderr, "%s...", error);
            getchar();
            return 1;
        }
        return 0;
    }

    // if more than 2 args were provided we assume they are simply an array of
    // local file paths
    if (argc > 2) {
        int status = open_neovim((const char **)(argv + 1), argc - 1, 1);
        if (status != 0) {
            fprintf(stderr, "%s...", error);
            getchar();
            return 1;
        }
        return status;
    }

    // if we only have 2 arg then we apply our handler logic
    const char *out = NULL;
    cmd_t = parse_input(argv[1], &out);

    if (cmd_t == CMD_INVALID) {
        fprintf(stderr, "%s...", error);
        getchar();
        return 1;
    }

    size_t len = strlen(out);
    char decoded_uri[len + 1];
    decoded_uri[0] = '\0';
    uri_decode(out, len, decoded_uri);

    if (cmd_t == CMD_LOCAL) {
        int status = handle_local(decoded_uri);
        if (status != 0) {
            fprintf(stderr, "%s...", error);
            getchar();
            return 1;
        }
        return 0;
    }

    char *uri = strdup(decoded_uri);
    char *reponame = basename(uri);
    free(uri);

    Config config = {0};
    char config_path[PATH_MAX];
    snprintf(config_path, PATH_MAX, "%s/%s/%s", getenv("XDG_CONFIG_HOME"),
             "nvim-desktop-handler", "config.ini");
    if (!file_exists(config_path)) {
        snprintf(config_path, PATH_MAX, "/%s/%s/%s", "etc",
                 "nvim-desktop-handler", "config.ini");
    }
    if (!file_exists(config_path)) {
        // best effort
        snprintf(config_path, PATH_MAX, "%s/%s", getenv("PWD"), "config.ini");
    }
    if (!file_exists(config_path)) {
        fprintf(stderr, "config file could not be found...");
        getchar();
        return 1;
    }

    if (ini_parse(config_path, ini_parser_cb, &config) < 0) {
        fprintf(stderr, "failed to parse config.ini...");
        getchar();
        return 1;
    }

    if (config.clone_dir != NULL) {
        int mkdir_err = mkdir_p(&config.clone_dir, 0777, &error);
        if (mkdir_err < 0) {
            fprintf(stderr, "%s...", error);
            getchar();
            return 1;
        }
        if (mkdir_err > 0) {
            fprintf(stderr, "%s...", strerror(mkdir_err));
            getchar();
            return 1;
        }
    } else {
        switch (cmd_t) {
        case CMD_GIT:
            fprintf(stderr, "`clone_dir` is not set in the [git] section of "
                            "<config path>...");
        case CMD_SVN:
            fprintf(stderr, "`clone_dir` is not set in the [svn] section of "
                            "<config path>...");
        default:
            fprintf(stderr,
                    "misconfigured `config.ini`, please read the README.md "
                    "for how to configure it...");
        }

        getchar();
        return 1;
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

        int status = handle_git(decoded_uri, path, config.clone_dir);
        if (status != 0) {
            fprintf(stderr, "%s...", error);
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

        int status = handle_svn(decoded_uri, path);
        if (status != 0) {
            fprintf(stderr, "%s...", error);
            getchar();
            return 1;
        }
    } break;

    default:
        fprintf(stderr,
                "unreachable condition reached, critical bug encountered...");
        getchar();
        return 1;
    }

    return 0;
}

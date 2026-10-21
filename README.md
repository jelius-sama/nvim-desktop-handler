# nvim-desktop-handler

> An XDG desktop handler that opens Neovim from `nvim://` links, from a file manager's "Open with", or from a plain path.

![Demo](./assets/demo-overview.gif)

## Table of contents

- [What it does](#what-it-does)
- [How it works](#how-it-works)
- [Requirements](#requirements)
- [Build](#build)
- [Install](#install)
- [Configuration](#configuration)
- [Usage](#usage)
- [Error handling](#error-handling)
- [Security notes](#security-notes)
- [Known limitations](#known-limitations)
- [License](#license)

## What it does

Neovim is a terminal program, so the desktop (browser, file manager) cannot launch it directly. This handler is the glue:

| Trigger | Result |
|---|---|
| Click an `nvim://git?url=...` link on a web page | Clones the repo into your configured directory (skipped if it already exists), then opens Neovim in it |
| Click an `nvim://svn?url=...` link on a web page | Checks out the repo into your configured directory (skipped if it already exists), then opens Neovim in it |
| `nvim://local?path=...` | Opens a local file or directory in Neovim |
| File manager → right click → *Open with* | Opens the file or directory in Neovim (compatibility mode) |

## How it works

1. The `.desktop` file registers the program as the handler for the `x-scheme-handler/nvim` MIME type, so `xdg-open nvim://...` and browser links are routed to it.
2. The `Exec` line wraps the binary in `xdg-terminal-exec`, because Neovim needs a terminal, it leaves it upto the system's default instead of a hardcoded terminal emulator.
3. The program receives the URL as `argv[1]` and handles it like this:
   - **No `nvim://` prefix**: treated as a plain path (compat mode for file managers). It opens the path and exits.
   - **`nvim://local?path=<path>`**: opens the path. A directory is opened with `chdir()` + `nvim .`, a file is opened as `nvim <file>`.
   - **`nvim://git?url=<remote>`**: reads the config, runs `git -C <clone_dir> clone <remote>`, then opens Neovim in `<clone_dir>/<repo-name>`.
   - **`nvim://svn?url=<remote>`**: reads the config, runs `svn checkout <remote> <clone_dir>/<repo-name>`, then opens Neovim in that directory.
4. The value after `url=` / `path=` is percent-decoded, so URL-encoded values work.
5. The repo name is the last path segment of the remote. For git, a trailing `.git` is stripped (`https://host/user/project.git` → `project`). For svn, the segment is used as is (`https://host/svn/project` → `project`, but `https://host/svn/project/trunk` → `trunk`).

### Why `chdir()` into the directory?

When opening a directory, the handler changes into it before starting Neovim. Plugins such as Telescope search relative to the *working directory*, not the opened path. Without the `chdir()`, `<leader>sf` would search wherever the handler was launched from (e.g. `~/Downloads`) instead of the project. For single files the working directory is left unchanged.

## Requirements

- Linux
- [`neovim`](https://neovim.io/) available as `nvim` in `PATH`
- `git` in `PATH` (only for `nvim://git`)
- `svn` ([Subversion](https://subversion.apache.org/)) in `PATH` (only for `nvim://svn`)
- [`xdg-terminal-exec`](https://github.com/Vladimir-csp/xdg-terminal-exec), used by the desktop entry
- A C compiler (`gcc` / `clang`)
- [Go](https://go.dev/) toolchain: `lib/mkdir` is written in Go and built as a C archive (needs cgo, hence the C compiler too)
- `make`
- Vendored libraries (already under `lib/`):
  - [`inih`](https://github.com/benhoyt/inih) for INI parsing
  - `mkdir` (Go, built into `libmkdir.a`): `mkdir_p`, expands `~` and creates the clone directory and any missing parents
  - `uri_encode` for percent-decoding

## Build

```sh
make
```

This produces `bin/nvim-desktop-handler`. What the `Makefile` does, in order:

1. Compiles `lib/inih/ini.c` and `lib/uri_encode/uri_encode.c` to object files in `bin/artifacts/`.
2. Builds `lib/mkdir/mkdir.go` with `go build -buildmode=c-archive`, which yields a static `libmkdir.a`.
3. Compiles `handler.c` and links everything together (`-lmkdir` from `bin/artifacts`).

### Cross-compiling (amd64 <———> aarch64 with `zig cc`)

Example command to cross-compiles for `aarch64` from amd64 host:

```sh
export GOOS="linux"
export GOARCH="arm64"
export CGO_ENABLED=1

cat << 'EOF' > ./zig-cc
#!/bin/sh
exec zig cc -target aarch64-linux-gnu -fno-sanitize=all "$@"
EOF
chmod +x ./zig-cc
export CC="$(pwd)/zig-cc"

make CC="${CC}"
```

Why each part is there:

- `GOOS` / `GOARCH` / `CGO_ENABLED=1`: makes the Go archive target arm64, and cgo must be on for `-buildmode=c-archive`.
- `zig-cc` wrapper script: `CC` must be a single executable path (both for `make` and for cgo, which reads the `CC` environment variable), but `zig cc` needs extra arguments (`-target ...`). The wrapper bakes them in. `-fno-sanitize=all` turns off Zig's default UBSan instrumentation, which would otherwise add runtime symbols the final link does not provide causing a linker error if left enabled.

## Install

Paths below match the `Exec` line of the desktop entry (`/usr/bin/nvim-desktop-handler`). If you install elsewhere, update `Exec` accordingly.

**1. Install the binary.** The desktop entry uses an absolute path, so it must live at the path in `Exec`:

```sh
sudo install -Dm755 nvim-desktop-handler /usr/bin/nvim-desktop-handler
```

**2. Install the desktop entry.** `~/.local/share/applications` is the per-user location; use `/usr/share/applications` for system-wide:

```sh
install -Dm644 nvim-desktop-handler.desktop \
    ~/.local/share/applications/nvim-desktop-handler.desktop
```

`nvim-desktop-handler.desktop`:

```ini
[Desktop Entry]
Name=Neovim Desktop Handler
Comment=XDG Desktop Handler for Neovim
Exec=/usr/bin/xdg-terminal-exec /usr/bin/nvim-desktop-handler %u
Terminal=false
Type=Application
NoDisplay=true
Icon=nvim
Categories=Development;TextEditor;
MimeType=x-scheme-handler/nvim;
```

**3. Refresh the desktop database** so the MIME association is picked up:

```sh
update-desktop-database ~/.local/share/applications
```

**4. Set it as the default handler** for the `nvim://` scheme (this writes to `mimeapps.list`):

```sh
xdg-mime default nvim-desktop-handler.desktop x-scheme-handler/nvim
```

**5. Verify** the association:

```sh
xdg-mime query default x-scheme-handler/nvim
# expected: nvim-desktop-handler.desktop
```

### Showing up in "Open with" (file managers)

`NoDisplay=true` only hides the entry from the application launcher. File managers such as GNOME Files still list it under *Open With Other Application*, which is what compat mode (plain path as `argv[1]`) is for.

![Open with Dialog](./assets/open-with-dialog.png)

Behaviour differs between file managers. If yours only lists MIME-matched apps and does not show the handler, add file/directory types to the entry:

```ini
MimeType=x-scheme-handler/nvim;text/plain;inode/directory;
```

![Open with from file manager](./assets/demo-open-with.gif)

## Configuration

Create a `config.ini` with a section per command type:

```ini
[git]
clone_dir = ~/Development

[svn]
clone_dir = ~/Development
```

| Section | Key | Meaning |
|---|---|---|
| `[git]` | `clone_dir` | Directory repositories are cloned into (created if missing) |
| `[svn]` | `clone_dir` | Directory repositories are checked out into (created if missing) |

Only the section matching the command being run is read.

`clone_dir` is **required** for the command you use. If the key (or the whole section) is missing, the handler stops with an error instead of guessing a location. The working directory is not used as a fallback because, when launched from a browser, it depends on your terminal setup and would silently put clones in an unpredictable place.

### Config lookup order

The first file that exists wins:

1. `$XDG_CONFIG_HOME/nvim-desktop-handler/config.ini`
2. `/etc/nvim-desktop-handler/config.ini`
3. `$PWD/config.ini` (best effort, mainly for development)

Make sure `XDG_CONFIG_HOME` is set in the session that launches the handler. If it is not, the first path cannot resolve and lookup falls through to `/etc`.

```sh
mkdir -p "$XDG_CONFIG_HOME/nvim-desktop-handler"
cp config.ini "$XDG_CONFIG_HOME/nvim-desktop-handler/config.ini"
```

`~` in `clone_dir` is expanded, and the directory (with any missing parents) is created if it does not exist.

## Usage

### URL format

```
nvim://git?url=<percent-encoded OR raw remote URL>
nvim://svn?url=<percent-encoded OR raw remote URL>
nvim://local?path=<percent-encoded OR raw path>
```

### From a terminal (testing)

`xdg-open` goes through the same path a browser click does, so it is the best way to test the full setup:

```sh
# Clone and open a git repository
xdg-open "nvim://git?url=https%3A%2F%2Fgithub.com%2F<user>%2F<repo>.git"

# Check out and open an svn repository
xdg-open "nvim://svn?url=https%3A%2F%2F<host>%2Fsvn%2F<project>"

# Open a directory
xdg-open "nvim://local?path=%2Fhome%2F<user>%2FDevelopment%2F<project>"

# Open a file
xdg-open "nvim://local?path=%2Fhome%2F<user>%2Fnotes.md"
```

You can also call the binary directly, which skips the terminal wrapper (run it from inside a terminal):

```sh
nvim-desktop-handler "nvim://local?path=/tmp"
nvim-desktop-handler ~/Development/<project>     # compat mode: plain path
```

### From a web page

```html
<a href="nvim://git?url=https://github.com/<user>/<repo>.git">Open in Neovim</a>
<a href="nvim://svn?url=https://<host>/svn/<project>">Open in Neovim (svn)</a>
```

![Link click in browser](./assets/demo-git-clone.gif)

## Error handling

Because the handler runs in a terminal window spawned by the desktop, a failure would close the window before you could read it. So on every error the handler prints a message and **waits for a keypress (Enter)** before exiting with status `1`. Typical messages:

- `config file could not be found...`: no `config.ini` in any of the lookup locations
- `failed to parse config.ini...`: the INI file is malformed
- `` `clone_dir` is not set in the [git] section of <config path>... ``: the config file was found but the key is missing
- `a file at path <path> exists cannot proceed`: the clone/checkout target exists but is a file, not a directory
- `git clone exited with code: N`: `git` failed (bad URL, auth, network)
- `svn checkout exited with code: N`: `svn` failed (bad URL, auth, certificate, network)
- `neovim exited with code: N` / `killed by signal: N`: Neovim ended abnormally
- `local path is either invalid or you don't have enough permissions`: the path does not exist or is unreadable

If the repository directory already exists, cloning/checking out is skipped and Neovim is opened in the existing directory (it is **not** pulled or updated).

`git` and `svn` run inside the same terminal as the handler, so any credential or certificate prompts they show can be answered there.

## Security notes

`nvim://` links can be triggered by any web page you visit, and `nvim://git` / `nvim://svn` run `git clone` / `svn checkout` with the supplied remote.

- Browsers normally show an "open external application?" prompt before launching a custom protocol handler. Only accept it for sites you trust.
- The remote is passed to `git` / `svn` as a single `argv` element via `posix_spawnp`; no shell is involved, so there is no shell injection.
- The remote is **not validated** (see [Known limitations](#known-limitations)).
- Cloning or checking out does not execute repository code by itself, but opening an untrusted repo in Neovim can (via `.nvim.lua`/`exrc`, modelines, or plugins that read project files). Keep `exrc` disabled or use `vim.secure` where possible.

## Known limitations

- The git and svn remotes are not validated (they can be any string `git clone` / `svn checkout` accepts, including local paths and `file://` URLs). Restricting them to `https://`/`ssh` URLs is a possible hardening.
- For svn, the target directory is named after the last segment of the URL, so a URL ending in `trunk` is checked out into a directory called `trunk`.

## License

GPL-3.0, see [LICENSE](./LICENSE).

## Acknowledgements

- [inih](https://github.com/benhoyt/inih), INI parser
- [uri_encode](https://github.com/dnmfarrell/URI-Encode-C), To decode URI encoded strings
- [xdg-terminal-exec](https://github.com/Vladimir-csp/xdg-terminal-exec)

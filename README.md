# Jarvis

<p align="center">
  <img src="JarvisLogo.png" alt="Jarvis Logo" width="200">
</p>

<p align="center">
  <strong>Your personal EPITA repository assistant.</strong>
</p>

<p align="center">
  Open source tool that automate repository cloning, organization, synchronization and archival.
</p>

<p align="center">
  <strong>Version 1.1</strong>
</p>

<p align="center">
  <a href="https://mbaptistem.github.io/Jarvis"><strong>Read the full documentation</strong></a>
  &nbsp;·&nbsp;
  <a href="https://mbaptistem.github.io/Jarvis#installation">Installation</a>
  &nbsp;·&nbsp;
  <a href="https://mbaptistem.github.io/Jarvis#commands">Commands</a>
</p>

> The [documentation website](https://mbaptistem.github.io/Jarvis) is built from
> this README: same content, with search, videos and commands grouped by theme.
> On this page, long parts are folded: click on a title to open it.

---

# Table of Contents

<details>
<summary>Table of contents</summary>

* [Overview](#overview)
* [Installation](#installation)
* [Features](#features)
  * [Authentication](#authentication)
  * [Enhanced Clone](#enhanced-clone)
  * [Automatic Tree Structure Organization](#automatic-tree-structure-organization)
  * [GitHub Integration](#github-integration)
  * [Sync & Locate](#sync--locate)
  * [Customizable Organization](#customizable-organization)
  * [Code Formatting](#code-formatting)
  * [Code Style Check](#code-style-check)
* [Commands](#commands)
  * [Authentication](#authentication-command)
  * [Clone](#clone-command)
  * [Fill](#fill-command)
  * [Pull](#pull-command)
  * [Push](#push-command)
  * [Format](#format-command)
  * [Tidy](#tidy-command)
  * [List](#list-command)
  * [Find](#find-command)
  * [Go](#go-command)
  * [Custom](#custom-command)
  * [Erase](#erase-command)
  * [Help](#help-command)
  * [Counter](#counter)
  * [Update](#update-command)
  * [Uninstall](#uninstall-command)
  * [Shortcuts](#shortcuts)
* [License](#license)

</details>

---

# Overview

Current version: **1.1**

Jarvis is an open source command-line assistant written in C that automates the management of EPITA TPs repositories.

Instead of manually cloning repositories, organizing projects, recreating assignment structures and maintaining backups, Jarvis performs these tasks automatically.

It is an open source tool that helps EPITA students to :

* Find a specific TP.
* Remember what concepts were covered.
* Keep repositories organized.
* Maintain backups.
* Reconstruct assignment structures.

Videos and a quick tour are on the [documentation website](https://mbaptistem.github.io/Jarvis).

---

# Installation

Install Jarvis directly from your terminal using the automated setup script.

### Usage

```bash
curl -fsSL https://raw.githubusercontent.com/MBaptisteM/Jarvis/main/setup.sh | bash
```

<details>
<summary>What happens</summary>

1. A temporary workspace is created on your system.
2. The latest version of Jarvis is downloaded.
3. The setup script configures and installs the tool.
4. Temporary files are safely cleaned up.
5. On the first installation, the [authentication](#authentication-command)
   starts by itself: a browser window to sign in on the forge, then the root
   repository is created (in `~/afs` on the EPITA session, in your home
   otherwise) and you choose whether to enable backups.

Without a terminal or a graphical session, run `jarvis auth` later. An update
never asks to sign in again.

</details>

### Supported systems

Linux only.

<details>
<summary>Supported systems</summary>

The OS is detected from `/etc/os-release` and the missing
dependencies are installed with its package manager; if it fails, Nix and the
other package managers found are tried, and the one which works is remembered.

| System                    | Package manager         | Chromium                                     |
|---------------------------|-------------------------|----------------------------------------------|
| EPITA session (`~/afs`)   | Nix first               | as for the detected system                   |
| NixOS                     | Nix                     | system package                               |
| Debian, Ubuntu and others | `apt`                   | downloaded by Playwright                     |
| Fedora, RHEL              | `dnf`                   | system package, else downloaded by Playwright |
| Arch                      | `pacman`                | system package, else downloaded by Playwright |
| openSUSE                  | `zypper`                | system package, else downloaded by Playwright |

`make`, `gcc` and `git` must be installed to build Jarvis (`./install` tries to
install them).

</details>

---


# Features

Click on a feature to see what it does. Each one is detailed on the
[website](https://mbaptistem.github.io/Jarvis#features).

## Authentication

<details>
<summary>Details</summary>

Jarvis can authenticate directly with your EPITA Forge account.

Features:

* Sign in through a browser window opened by Jarvis.
* Session persistence.
* Cookie storage for future executions.
* Automatic reuse of saved sessions.
* Automatically locates or creates your root repository.
* Runs by itself on the first installation.

</details>

## Enhanced Clone

<details>
<summary>Details</summary>

Unlike a traditional `git clone`, Jarvis performs a complete repository analysis.

When cloning an EPITA repository, Jarvis can:

* Clone the repository.
* Detect the associated subject.
* Detect the semester.
* Detect the bimester.
* Download provided files.
* Analyze assignment specifications.
* Reconstruct the expected project structure.
* Organize the repository automatically.
* Synchronize changes when enabled.

</details>

## Automatic Tree Structure Organization

<details>
<summary>Details</summary>

Jarvis maintains a structured workspace.

Repositories are automatically classified according to:

* Year (optional, see [Customizable Organization](#customizable-organization))
* Semester
* Bimester
* Main concepts covered

Example:

```text
EPITA-TPs/
├── S3/
│   ├── B5/
│   │   ├── 205-p-05-Name-concept1-concept2/
│   │   └── 205-p-06-Name-concept1-concept2/
│   │
│   └── B6/
│       └── 206-p-01-Name-concept1-concept2/
│
└── Others/
    └── repository-whose-course-cannot-be-deduced/
```

With the Year layer enabled, the same repositories go one level deeper
(`EPITA-TPs/Y2/S3/B5/...`).

</details>

## GitHub Integration

<details>
<summary>Details</summary>

Jarvis can back up your root repository (`EPITA-TPs`) on GitHub. The question
is asked **once, when the root repository is created**.

* **Yes**: you connect to GitHub right away (`gh`, installed if needed, or your
  SSH key). Your `EPITA-TPs` repository is cloned, or created as a private
  repository if it does not exist. Every push then updates the backup. If the
  connection fails, you can try again or cancel: nothing is created.
* **No**: the root repository stays on this computer. It is committed but never
  pushed. Jarvis never connects it later by itself.

A repository counts as backed up when it has an `origin` remote.

</details>

## Sync & Locate

<details>
<summary>Details</summary>

Keep every repository up to date and find any of them instantly.

* Pull one repository, or everything at once.
* Submodules are initialized and pulled recursively.
* A submodule whose pinned commit is no longer reachable is automatically resynced with its remote.
* Locate a repository by its title, its git remote, or by keyword.
* Jump straight into a repository with `jarvis go`.

</details>

## Customizable Organization

<details>
<summary>Details</summary>

Choose how your workspace is laid out with `jarvis custom`.

* Enable or disable the Year, Semester and Bimester layers.
* Choose the prefix written before each number (`S`, `Semester`, ...).
* Rename the `Others` folder.
* Enable the automatic code formatting before each push and choose which file
  extensions are formatted (see [Code Formatting](#code-formatting)).
* Choose what is done with `jarvis tidy` before each push: nothing, warn or fix
  (see [Code Style Check](#code-style-check)).
* Existing repositories are moved to their new location when you leave the menu.
* The root repository can be pushed right away.

</details>

## Code Formatting

<details>
<summary>Details</summary>

Format your code with `clang-format` in one command, or automatically before every push.

* `jarvis format [<path>]` formats every supported file of the current folder (or of the given folder) and its sub-folders.
* The automatic format before `jarvis push` is disabled by default, enable it in `jarvis custom`.
* The formatted extensions can be edited (add / remove / restore the default list).
* A formatting problem is reported but never blocks a push.

</details>

## Code Style Check

<details>
<summary>Details</summary>

Check the C coding style rules that `clang-format` can't enforce, in one command, or automatically before every push.

* `jarvis tidy [<path>]` scans every C / C++ file of the current folder (or of the given folder) and its sub-folders.
* Every problem is listed as `<file>:<line>: <problem>`.
* Problems that can be fixed (include guard names, `#endif` comments, final newline) are fixed on request, or without asking with `--fix`.
* The maximum number of lines and of arguments per function can be changed (`--max-lines`, `--max-args`, or `jarvis custom`).
* The automatic behavior before `jarvis push` (nothing, warn or fix) is set in `jarvis custom`. It is disabled by default.

</details>

---

# Commands

Type `jarvis help` to list the commands, or `jarvis help <command>` for the
usage and examples of one of them.

The [website](https://mbaptistem.github.io/Jarvis#commands) groups the commands
by theme and has a search bar. Here, the usage of each command is always
visible, and the details are folded.

## Authentication Command

Authenticate with your EPITA account.

### Usage

```bash
jarvis auth
```

<details>
<summary>What happens</summary>

1. A browser window opens: sign in on the EPITA Forge, then close it. A
   graphical session is required.
2. Jarvis stores the session (cookies), reused by the next executions.
3. The root repository is located. If there is none, it is created in the
   current folder (in `~/afs` or your home when the current folder is inside a
   git repository), and Jarvis asks whether to enable backups (see
   [GitHub Integration](#github-integration)). This needs a terminal.

</details>

## Clone Command

Clone and organize a repository.

### Usage

```bash
jarvis clone [all | current/c/cu/cur/curr | <remote-repository>]
```

<details>
<summary>Details</summary>

* No argument, or `all`: finds your root repository, or creates it if it doesn't exist yet.
* `current` (or `c`, `cu`, `cur`, `curr`): lists your Forge projects so you
  can pick the one to clone.
* `<remote-repository>`: clones the specified repository.

### Example

```bash
jarvis clone
jarvis clone current
jarvis clone firstname.lastname@git.forge.epita.fr:p/example/repository.git
```

### What happens

(If it is an epita repository)
1. Repository is cloned.
2. Repository is placed in the correct workspace location.
3. Tree structure is generated.
4. Given files and Subject are downloaded.
5. Project structure is generated.
6. Repository is renamed.
7. The root repository is committed, and pushed if backups are enabled.

Without a terminal, the content of a repository which is not empty is kept.

</details>

## Fill Command

Clone many repositories of the forge at once.

### Usage

```bash
jarvis fill [old | all | current/now | <project>]
```

<details>
<summary>Details</summary>

* No argument, `old`, `anc`, `ancient` or `past`: every finished repository.
* `all`: every repository, finished or not.
* `current` or `now`: only the repositories that are not finished.
* `<project>` (ex: `epita-prepa-computer-science`): every repository listed on
  the page of that project.

Each repository is cloned like `jarvis clone` does, without any question:
repositories already cloned are skipped, the content of a repository that is not
empty is never changed, and the root repository is pushed once at the end.

A repository whose course can't be deduced goes in `Others/<project>/`
(ex: `Others/epita-prepa-computer-science/`). A repository whose course is known
is placed by its semester/bimester, whatever its project.

### Example

```bash
jarvis fill
jarvis fill all
jarvis fill now
jarvis fill epita-prepa-computer-science
```

</details>

## Pull Command

Pull and update repositories, submodules included.

### Usage

```bash
jarvis pull [all | current/c/cu/cur/curr | <repository>]
```

<details>
<summary>Details</summary>

* No argument, or `all`: pulls the root repository and every repository of the tree.
* `current` (or `c`, `cu`, `cur`, `curr`): pulls the repository currently
  marked as active.
* `<repository>`: pulls this repository directly if it has already been cloned.

When backups are disabled, the root repository itself has nothing to pull: only
its repositories are updated.

Submodules are initialized, checked out and pulled recursively. A submodule
whose pinned commit is no longer reachable is automatically resynced with its
remote's default branch.

### Example

```bash
jarvis pull
jarvis pull current
jarvis pull my_project
```

</details>

## Push Command

Commit and push a repository together with the root repository.

### Usage

```bash
jarvis push [root | current/c/cu/cur/curr] [<tag>] [-n <name>] [-t <tag>] [-p <path>]
```

<details>
<summary>Options</summary>

* No argument: pushes the repository of the current folder.
* `current` (or `c`, `cu`, `cur`, `curr`): pushes the repository currently
  marked as active.
* `root`: pushes only the root repository.
* `<tag>`: any other argument is a tag, same as `-t <tag>` (ex: `jarvis push v1`).
  To give a path, use `-p`.

Options:

| Option                 | Description                                                              |
|------------------------|--------------------------------------------------------------------------|
| `-n`, `--name <name>` | Name of the commit (an automatic, numbered name is generated otherwise, or the name of the tag if there is one). |
| `-t`, `--tag <name>`    | Creates and pushes a tag named `<name>-<number>` (ex: `v1` gives `v1-0`, then `v1-1`...). |
| `-p`, `--path <path>`   | Pushes the repository at this path; `root` and `current` work too.       |

`--name=<name>`, `--tag=<name>` and `--path=<path>` work too (ex: `--name="Fix"`).
An unknown option stops the command with an error. The older
`name=<name>` and `tag=<name>` arguments are still accepted (quote a name with
spaces: `"name=Fix bug"`).

</details>

<details>
<summary>How it works</summary>

The whole repository is added (`git add -A` from its top folder), even when
`jarvis push` is run from one of its subfolders.

The files of every commit are listed (`A` added, `M` modified, `D` deleted).

The repository is pushed first, then the root repository, which records the new
state of the repository. Running `jarvis push` from the root repository pushes
only the root repository, as does a push from a folder of the root repository
which is not a repository of its own. When backups are disabled, the root
repository is only committed.

If the automatic format is enabled (see [Custom](#custom-command)), the
repository is formatted before it is committed. The root repository alone
(`jarvis push root`, or a push from the root repository) is never formatted,
since it would reformat every repository of the tree.

The tidy mode set in `jarvis custom` decides what is done with `jarvis tidy`
before the push:

* **nothing** (default): no check.
* **warn**: on a problem, you choose to push anyway or to cancel the push.
* **fix**: the problems that can be fixed are fixed in the files, the others are
  reported like with warn.

</details>

<details>
<summary>Reporting</summary>

### Reliable reporting

* A problem (a failed `git add`, a rejected push, an unreachable remote...) is
  reported but does not stop the other steps: the root repository is pushed even
  if the repository push failed.
* "Pushed" is displayed only when commits were really sent to the remote.
  Otherwise Jarvis tells you that there is nothing to push, or why the push
  failed (and suggests `jarvis pull` when the remote has new commits).
* A nested repository without any commit is left out while staging (git would
  otherwise refuse the whole `git add`), so it is not recorded in the root
  repository until it has a commit.
* When there is nothing to push, Jarvis lists what git does not see if you
  added something by hand: empty folders (git does not track them, add a file
  such as `.gitkeep`) and files ignored by `.gitignore`.
* The exit code is not zero when something failed, and a summary of what was
  pushed and what was not is printed.
* The tag is created after the commit, so it points to the pushed commit.

</details>

### Example

```bash
jarvis push
jarvis push v1
jarvis push current
jarvis push root
jarvis push -n "Fix bug" -t v1 -p ~/EPITA-TPs/S1/B2/my_repository
jarvis push --name="Fix bug" --path current
```

## Format Command

Format the code of the current folder with `clang-format`.

### Usage

```bash
jarvis format [<path> | -p <path>]
```

<details>
<summary>Details</summary>

* No argument: formats the current folder.
* `<path>` (or `-p`, `--path <path>`): formats this folder instead. It must be an
  existing folder.

Runs `clang-format -i` on every file of the folder and all its
sub-folders having one of the configured extensions. `clang-format` must be
installed (otherwise an error says so). The `.clang-format` file closest to each
file is used, and the extensions are compared without taking the case into
account.

`.git` and `node_modules` folders are skipped (and the temporary
`.git.jarvis-tmp` ones). A file that can't be formatted is
reported and does not stop the others.

The extensions, and the automatic run before each `jarvis push`, are set in
`jarvis custom` > **Format**.

</details>

<details>
<summary>Extensions</summary>

`.cpp`, `.cc`, `.cxx`, `.c++`, `.cp`, `.hpp`, `.hh`, `.hxx`,
`.h++`, `.inline.hpp`, `.inl`, `.tpp`, `.txx`, `.c`, `.h`, `.cu`, `.cuh`, `.ixx`,
`.cppm`, `.mxx`, `.ccm`, `.js`, `.mjs`, `.cjs`, `.ts`, `.tsx`, `.cs`, `.java`,
`.json`, `.ipynb`, `.m`, `.mm`, `.proto`, `.protodevel`, `.textproto`, `.textpb`,
`.txtpb`, `.pb.txt`, `.asciipb`, `.td`, `.v`, `.vh`, `.sv`, `.svh`.

</details>

### Example

```bash
jarvis format
jarvis format ../EPITA-TPs
j fm
```

## Tidy Command

Check the style rules of the code of the current folder.

### Usage

```bash
jarvis tidy [-f | --fix] [--max-lines <n>] [--max-args <n>] [<path> | -p <path>]
```

<details>
<summary>Details</summary>

* No argument: checks the current folder.
* `<path>` (or `-p`, `--path <path>`): checks this folder instead.
* `-f`, `--fix`: fixes what can be fixed without asking, and reports the rest.
* `--max-lines <n>`: maximum number of lines per function (default: 30).
* `--max-args <n>`: maximum number of arguments per function (default: 4).

The two limits go from 1 to 100000 and also accept the `--option=<n>` form. A
value given on the command line applies to this run only; otherwise the one set
in `jarvis custom` > **Tidy** is used (`tidy_max_lines` and `tidy_max_args` in
`.jarvis_config`), also by the check done before a push.

Scans every C / C++ file (`.c`, `.h`, `.cc`, `.cpp`, `.cxx`, `.hh`, `.hpp`,
`.hxx`) of the folder and all its sub-folders, and lists every problem as
`<file>:<line>: <problem>` in an Info panel.

Nothing is modified without your answer: when problems that can be fixed are
found (include guard names, `#endif` comments, final newline), Jarvis asks
whether to fix them, and warns you about the others, which stay to fix by hand.
With `--fix` they are fixed without asking (nothing is asked outside a terminal).
A function with too many lines or arguments is never modified. The exit code is
not zero when a problem is left.

`.git` and `node_modules` folders are skipped. In the lines of a function, blank
lines, comments and lines made of braces only are not counted.

</details>

<details>
<summary>Rules</summary>

### Checks

Only the rules `clang-format` can't enforce are checked here (use `jarvis format`
for the layout: braces, indentation, spaces, commas...). Rules marked **C only**
apply to `.c` and `.h` files, the others to every C / C++ file.

| Check                  | Rule                                                                                       |
|------------------------|--------------------------------------------------------------------------------------------|
| Arguments              | At most 4 arguments per function (adjustable).                                             |
| Length                 | At most 30 lines per function (adjustable).                                                |
| Newline                | Every file ends with a newline.                                                            |
| `#endif`               | Followed by a comment with exactly the name of its `#if` (ex: `#endif /* DEBUG */`).        |
| Header guard           | A header starts with `#ifndef <FILE NAME>_H` in upper case (`test.h`: `TEST_H`), followed by `#define` with the same name. |
| Casts (C only)         | No explicit cast.                                                                          |
| Global variables (C only) | Names start with `g_`; at most 1 exported global variable per `.c` file.                |
| Exported functions (C only) | At most 10 exported (non `static`) functions per `.c` file.                           |
| Prototypes (C only)    | `(void)` when there is no argument; the prototype of an exported function is in a header, not in a `.c` file. |
| Names (C only)         | File names match `[a-z][a-z0-9_]*`; macro names are in upper case and macro arguments in title case (`Left`). |
| Includes (C only)      | Only headers are included; order: header of the file, system headers, local headers, in blocks separated by an empty line and sorted alphabetically. |
| Keywords (C only)      | No `goto`, no `asm`, no gcc builtin (`__builtin_*`), no digraph / trigraph.                |
| `typedef` (C only)     | Only for function pointers (structures and unions are not aliased).                        |
| `enum` (C only)        | The last enumerator ends with a comma.                                                     |

Only the include guard names, the `#endif` comments and the final newline can be
fixed automatically. The other problems are reported, they need a choice of the
author.

What is done automatically before each `jarvis push` (nothing, warn or fix;
nothing by default) is set in `jarvis custom` > **Tidy**.

</details>

### Example

```bash
jarvis tidy
jarvis tidy --fix
jarvis tidy --max-lines 40 --max-args=5
jarvis tidy ../EPITA-TPs
j t
```

## List Command

Show the folder tree, stopping at the repositories.

```bash
jarvis list [root | <path> | -p <path>]
```

<details>
<summary>Details</summary>

* No argument (or `root`): lists the root repository.
* `<path>` (or `-p`, `--path <path>`): lists this folder instead.

It looks like the `tree` command, but repositories are marked `[repo]` and their
content is not shown. Hidden files are skipped and links are not followed.

```text
/home/user/EPITA-TPs
├── README.md
└── S1
    ├── B1
    │   └── my_repository [repo]
    └── B2

3 folders, 1 repository, 1 file
```

</details>

## Find Command

Locate the local path of a repository without touching it.

### Usage

```bash
jarvis find [root | current/c/cu/cur/curr | <repository> | <keyword>]
```

<details>
<summary>Details</summary>

* No argument, or `root`: prints the path of the root repository.
* `current` (or `c`, `cu`, `cur`, `curr`): prints the path of the currently
  active repository.
* A known git remote: prints its local path, re-locating it automatically if it moved.
* Any other word: searches every repository title under the root repository and prints the matching paths.

### Example

```bash
jarvis find root
jarvis find current
jarvis find firstname.lastname@git.forge.epita.fr:p/example/repository.git
jarvis find "trees"
```

</details>

## Go Command

Move into a repository. It works like `find`, but takes you there.

### Usage

```bash
jarvis go [root | current/c/cu/cur/curr | <repository> | <keyword>]
```

<details>
<summary>Details</summary>

Use `current`, `c`, `cu`, `cur` or `curr` to go to the currently active
repository.

If several folders match, a menu lets you choose one. `jarvis go` changes the
current shell's directory, so `cd -` returns to the previous directory. This
shell integration is enabled for Bash, Zsh, and Fish by the installer and takes
effect in new shells.

### Example

```bash
jarvis go root
jarvis go current
jarvis go "trees"
```

</details>

## Custom Command

Customize the tree structure and the format (layers, prefixes, Others, Format, Tidy).

### Usage

```bash
jarvis custom
```

<details>
<summary>Menus</summary>

Menus are chosen with the arrows and enter (prefixes, names and extensions are
typed):

* **Layers**: enable or disable the Year, Semester and Bimester folders (default: Semester and Bimester).
* **Prefixes**: choose the text written before each number (default: `Y`, `S`, `B`).
* **Others**: rename the folder used when the course can't be deduced (default: `Others`).
* **Format**: enable or disable the automatic `jarvis format` before each push
  (default: disabled), and edit the formatted extensions:
  * **add**: type one or several extensions separated by commas. Case and spaces
    are ignored and the leading dot is optional (`C++, .Json,  pb.txt` becomes
    `.c++`, `.json`, `.pb.txt`). Invalid entries are reported and ignored.
  * **remove**: type the extensions to remove, with the same rules.
  * **show the list** and **restore the default ones**.
* **Tidy**: choose what `jarvis tidy` does before each push:
  * **nothing** (default).
  * **warn**: if problems are found, you choose to push anyway or to cancel.
  * **fix**: names, comments and newlines are fixed in the files, the other
    problems are reported.
  * **Lines** / **Arguments**: the maximum per function (default: 30 and 4).
* **Reset**: go back to the default organization.
* **Save**: applies the changes to your existing repositories (they are moved) and pushes the root repository.
* **Quit**: applies the changes to your existing repositories, without pushing.

</details>

<details>
<summary>Settings</summary>

The settings are stored in the `.jarvis_config` file of the root repository, so
once pushed they are shared by every Jarvis using it (it is created with the
default values if missing). Format and Tidy settings are saved immediately; use
**Save** to push them.

Repositories in the `Others` folder are never moved (unless the folder is renamed).

### Example

With the Year layer enabled, `EPITA-TPs/S1/B2/<repository>` becomes
`EPITA-TPs/Y1/S1/B2/<repository>`.

</details>

## Erase Command

Back up the root repository, delete its contents except `.git`, and push the
cleaned repository.

### Usage

```bash
jarvis erase
```

<details>
<summary>Safety</summary>

The command asks for confirmation before deleting anything. With backups
disabled, the backup and the result are only local commits, and the files of the
repositories inside are lost. The backup push
replaces remote-only commits. Ignored files are not included in the backup.
If needed, the command prints the Git command to restore the backed-up files.

</details>

## Help Command

List the commands, or show the usage of one of them.

### Usage

```bash
jarvis help [command]
```

<details>
<summary>Details</summary>

`<command>` is the name or the shortcut of a command. `jarvis <command> --help`
works too.

### Example

```bash
jarvis help
jarvis help clone
j h c
```

</details>

## Counter

How the Jarvis user counter works (`jarvis help counter`).

<details>
<summary>How it works</summary>

Jarvis counts its users with the stars of its GitHub repository
(`MBaptisteM/Jarvis`). The first time you use Jarvis in a terminal while
connected to GitHub (`gh`), it asks whether you accept to be counted. If you say
yes, a star is added to the repository with your GitHub account.

* The question is asked only once, your answer is saved and Jarvis works the
  same whatever you answer.
* The counter is not anonymous: the list of the people who starred a repository
  is public on GitHub.
* This way was chosen because it is the simplest to show publicly how many
  people use Jarvis without an external server.
* To leave the count, remove the star on the GitHub page of the repository.

</details>

## Update Command

Update Jarvis to the latest version.

### Usage

```bash
jarvis update
```

<details>
<summary>What happens</summary>

The installer is downloaded and run again, exactly like the first installation
(see [Installation](#installation)): Jarvis is rebuilt and reinstalled over the
previous version. Your data (session, settings, root repository) is kept.
If the download fails, nothing is changed.

Shortcut: `jarvis u` (or `j u`).

</details>

## Uninstall Command

Remove Jarvis from the system.

### Usage

```bash
jarvis uninstall
```

<details>
<summary>Details</summary>

Removes Jarvis, its data (session, installed dependencies), the `j` shortcut and
the lines added to your shell startup files (the `PATH` line is kept). Your
repositories are kept.

### Confirmation

```text
Are you sure you want to uninstall Jarvis? [y/N]
```

</details>

## Shortcuts

`j` also works instead of `jarvis` (ex: `j c`, `j g`, `j pl`).

<details>
<summary>Shortcuts</summary>

| Command     | Shortcut |
|-------------|----------|
| `auth`      | `a`      |
| `clone`     | `c`      |
| `fill`      | `fl`     |
| `pull`      | `pl`     |
| `push`      | `ps`     |
| `format`    | `fm`     |
| `tidy`      | `t`      |
| `list`      | `ls`     |
| `find`      | `f`      |
| `go`        | `g`      |
| `update`    | `u`      |
| `help`      | `h`      |

`erase`, `custom` and `uninstall` have no shortcut (`erase` and `uninstall` are
destructive on purpose).

</details>

---

# License

Jarvis is source-available under the [PolyForm Noncommercial License 1.0.0](LICENSE).
You may use, modify and share it for noncommercial purposes.

Copyright (c) 2026 Baptiste Mahé.

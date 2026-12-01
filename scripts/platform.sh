#!/usr/bin/env bash
# Jarvis OS support : sourced by shell scripts, run by the C code
# Usage : platform.sh <family | install <name> <binary> | hint <name>>

NIX_PROFILE_PATH="$HOME/.nix-profile/bin:$HOME/.local/state/nix/profiles/profile/bin"
export PATH="$NIX_PROFILE_PATH:$PATH"

INSTALL_METHOD_KEY="install_method"
PLATFORM_METHODS="apt dnf pacman zypper nix"

# Status message on stderr
platform_say()
{
    printf '\033[1;36m[Jarvis]\033[0m %s\n' "$*" >&2
}

# EPITA session : only ~/afs persists
is_epita_env()
{
    [ -d "$HOME/afs" ]
}

# Print nix | debian | fedora | arch | suse | unknown
# JARVIS_OS_RELEASE overrides /etc/os-release
platform_family()
{
    local file="${JARVIS_OS_RELEASE:-/etc/os-release}" ids="" word
    if [ -z "${JARVIS_OS_RELEASE:-}" ] && [ -e /etc/NIXOS ]; then
        echo nix
        return 0
    fi
    if [ -r "$file" ]; then
        ids="$(sed -n 's/^\(ID\|ID_LIKE\)=//p' "$file" | tr -d "\"'" | tr '\n' ' ')"
    fi
    for word in $ids; do
        case "$word" in
            nixos) echo nix; return 0 ;;
            debian | ubuntu) echo debian; return 0 ;;
            fedora | rhel | centos) echo fedora; return 0 ;;
            arch | archlinux) echo arch; return 0 ;;
            suse | opensuse*) echo suse; return 0 ;;
        esac
    done
    echo unknown
}

# Package manager of an OS family
platform_native_method()
{
    case "$1" in
        nix) echo nix ;;
        debian) echo apt ;;
        fedora) echo dnf ;;
        arch) echo pacman ;;
        suse) echo zypper ;;
    esac
}

platform_has_method()
{
    case "$1" in
        apt) command -v apt-get >/dev/null 2>&1 ;;
        nix | dnf | pacman | zypper) command -v "$1" >/dev/null 2>&1 ;;
        *) return 1 ;;
    esac
}

platform_saved_method()
{
    [ -n "${JARVIS_INFO_FILE:-}" ] && [ -f "$JARVIS_INFO_FILE" ] || return 0
    sed -n "s/^[[:space:]]*\"$INSTALL_METHOD_KEY\"[[:space:]]*:[[:space:]]*\"\([^\"]*\)\".*/\1/p" \
        "$JARVIS_INFO_FILE" | head -n 1
}

platform_save_method()
{
    [ -n "${JARVIS_INFO_FILE:-}" ] || return 0
    touch "$JARVIS_INFO_FILE" 2>/dev/null || return 0
    if grep -q "^[[:space:]]*\"$INSTALL_METHOD_KEY\"" "$JARVIS_INFO_FILE"; then
        sed -i "s|^[[:space:]]*\"$INSTALL_METHOD_KEY\".*|\"$INSTALL_METHOD_KEY\" : \"$1\",|" \
            "$JARVIS_INFO_FILE"
    else
        printf '"%s" : "%s",\n' "$INSTALL_METHOD_KEY" "$1" >> "$JARVIS_INFO_FILE"
    fi
}

# Usable methods, best first : saved, EPITA nix, native, nix, others
platform_method_order()
{
    local family method seen=" " first=""
    family="$(platform_family)"
    is_epita_env && first=nix
    for method in $(platform_saved_method) $first \
        $(platform_native_method "$family") nix $PLATFORM_METHODS; do
        case "$seen" in *" $method "*) continue ;; esac
        seen="$seen$method "
        platform_has_method "$method" && echo "$method"
    done
    return 0
}

# Package names : platform_packages <method> <name>
platform_packages()
{
    case "$1:$2" in
        nix:make) echo gnumake ;;
        nix:nodejs | nix:npm) echo nodejs_22 ;;
        nix:clang-format) echo clang-tools ;;
        nix:tar) echo gnutar ;;
        apt:gcc) echo "gcc libc6-dev" ;;
        apt:xz) echo xz-utils ;;
        apt:nodejs | dnf:nodejs | pacman:nodejs | zypper:nodejs) echo "nodejs npm" ;;
        dnf:clang-format) echo clang-tools-extra ;;
        pacman:gh) echo github-cli ;;
        pacman:clang-format) echo clang ;;
        zypper:clang-format) echo clang-tools ;;
        *) echo "$2" ;;
    esac
}

# Run a command as root (sudo when needed)
platform_as_root()
{
    if [ "$(id -u)" -eq 0 ]; then
        "$@"
    elif command -v sudo >/dev/null 2>&1; then
        sudo "$@"
    else
        echo "Root rights needed and 'sudo' not found." >&2
        return 1
    fi
}

# Install one package name with one method
platform_run_method()
{
    local method="$1" packages
    packages="$(platform_packages "$method" "$2")"
    # shellcheck disable=SC2086
    case "$method" in
        nix) nix profile add "nixpkgs#$packages" </dev/null \
            || nix profile install "nixpkgs#$packages" </dev/null ;;
        apt) platform_as_root apt-get install -y $packages \
            || { platform_as_root apt-get update \
                && platform_as_root apt-get install -y $packages; } ;;
        dnf) platform_as_root dnf install -y $packages ;;
        pacman) platform_as_root pacman -S --needed --noconfirm $packages ;;
        zypper) platform_as_root zypper --non-interactive install $packages ;;
    esac
}

# Suggested manual install command
platform_hint()
{
    local method packages
    method="$(platform_native_method "$(platform_family)")"
    method="${method:-nix}"
    packages="$(platform_packages "$method" "$1")"
    case "$method" in
        nix) echo "nix profile add nixpkgs#$packages" ;;
        apt) echo "sudo apt-get install $packages" ;;
        pacman) echo "sudo pacman -S $packages" ;;
        *) echo "sudo $method install $packages" ;;
    esac
}

# platform_install <name> <check command...> : try every method until the
# check succeeds, remember the method which worked
platform_install_until()
{
    local name="$1" saved expected="" method
    shift
    "$@" >/dev/null 2>&1 && return 0
    saved="$(platform_saved_method)"
    for method in $(platform_method_order); do
        [ -n "$expected" ] || expected="$method"
        platform_say "Installing '$name' with $method..."
        if platform_run_method "$method" "$name" >&2; then
            export PATH="$NIX_PROFILE_PATH:$PATH"
            hash -r
            if "$@" >/dev/null 2>&1; then
                if [ "$method" != "$saved" ]; then
                    platform_save_method "$method"
                fi
                if [ "$method" != "$expected" ]; then
                    platform_say "'$expected' did not work but '$method' did : install method set to '$method'."
                fi
                return 0
            fi
        fi
        echo "Installing '$name' with $method failed." >&2
    done
    echo "Impossible to install '$name'. Install it manually (ex : $(platform_hint "$name"))." >&2
    return 1
}

# platform_install <name> <binary>
platform_install()
{
    platform_install_until "$1" command -v "$2"
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
    set -u
    case "${1:-}" in
        family) platform_family ;;
        install) platform_install "${2:?name}" "${3:?binary}" ;;
        hint) platform_hint "${2:?name}" ;;
        *) echo "Usage : platform.sh <family | install <name> <binary> | hint <name>>" >&2; exit 1 ;;
    esac
fi

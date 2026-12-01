#!/usr/bin/env bash
set -euo pipefail

# --- Setup Terminal Colors ---
CYAN='\033[0;36m'
GREEN='\033[0;32m'
RED='\033[0;31m'
NC='\033[0m'
BOLD='\033[1m'

echo -e "${CYAN}${BOLD}>>> Starting the installation process...${NC}\n"

NIX_PATHS="$HOME/.nix-profile/bin:$HOME/.local/state/nix/profiles/profile/bin"
export PATH="$NIX_PATHS:$PATH"

# Git only : the cloned repository handles the other dependencies
install_git()
{
    local sudo=""
    if [ "$(id -u)" -ne 0 ] && command -v sudo >/dev/null 2>&1; then
        sudo="sudo"
    fi
    if command -v apt-get >/dev/null 2>&1; then
        $sudo apt-get install -y git \
            || { $sudo apt-get update && $sudo apt-get install -y git; }
    elif command -v dnf >/dev/null 2>&1; then
        $sudo dnf install -y git
    elif command -v pacman >/dev/null 2>&1; then
        $sudo pacman -S --needed --noconfirm git
    elif command -v zypper >/dev/null 2>&1; then
        $sudo zypper --non-interactive install git
    else
        return 1
    fi
}

# Nix first on NixOS / EPITA, native package manager first elsewhere
if ! command -v git >/dev/null 2>&1; then
    # stdin is the script itself with "curl | bash" : never read it
    if [ -e /etc/NIXOS ] || [ -d "$HOME/afs" ]; then
        nix profile add nixpkgs#git </dev/null \
            || nix profile install nixpkgs#git </dev/null \
            || install_git </dev/null || true
    else
        install_git </dev/null \
            || nix profile add nixpkgs#git </dev/null \
            || nix profile install nixpkgs#git </dev/null || true
    fi
    hash -r
    if ! command -v git >/dev/null 2>&1; then
        echo -e "${RED}${BOLD}Error:${NC} Git is required. Install it with your package manager, then retry."
        exit 1
    fi
fi

# --- 1. Create a temporary directory ---
echo -e "${CYAN}[1/3]${NC} Creating temporary workspace..."
TMP_DIR=$(mktemp -d)

# --- 2. Set cleanup trap ---
trap 'rm -rf "$TMP_DIR"; echo -e "\n${CYAN}>>> Cleanup complete. Temporary files removed.${NC}"' EXIT

# --- 3. Clone the repository ---
echo -e "${CYAN}[2/3]${NC} Downloading the latest version..."
if ! git clone --depth 1 https://github.com/MBaptisteM/Jarvis.git "$TMP_DIR" > /dev/null 2>&1; then
    echo -e "${RED}${BOLD}Error:${NC} Failed to download the repository. Please check the URL or your connection."
    exit 1
fi

# --- 4. Run the installation script ---
echo -e "${CYAN}[3/3]${NC} Running the setup...\n"
cd "$TMP_DIR"
chmod +x ./install
./install </dev/null

echo -e "\n${GREEN}${BOLD}>>> Installation finished successfully!${NC}"

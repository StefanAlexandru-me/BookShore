#!/usr/bin/env bash
# Optional helper script to check for Obsidian on Linux/macOS and download
# the latest official release from GitHub if it is not installed yet.

set -euo pipefail

API_URL="https://api.github.com/repos/obsidianmd/obsidian-releases/releases/latest"
OS_NAME="$(uname -s)"
ARCH_NAME="$(uname -m)"

echo "Checking if Obsidian is already installed..."

if [[ "$OS_NAME" == "Darwin" ]]; then
    if [[ -d "/Applications/Obsidian.app" ]] || command -v obsidian >/dev/null 2>&1; then
        echo "Obsidian is already installed on this Mac."
        exit 0
    fi
elif [[ "$OS_NAME" == "Linux" ]]; then
    if command -v obsidian >/dev/null 2>&1; then
        echo "Obsidian is already installed: $(command -v obsidian)"
        exit 0
    fi
    if command -v flatpak >/dev/null 2>&1 && flatpak list --app 2>/dev/null | grep -q "md.obsidian.Obsidian"; then
        echo "Obsidian is already installed via Flatpak."
        exit 0
    fi
    if [[ -x "$HOME/Applications/Obsidian.AppImage" ]]; then
        echo "Obsidian AppImage is already installed at $HOME/Applications/Obsidian.AppImage"
        exit 0
    fi
else
    echo "Unsupported OS for this shell script: $OS_NAME"
    echo "On Windows, please run scripts/setup_obsidian.ps1 instead."
    exit 1
fi

if ! command -v curl >/dev/null 2>&1; then
    echo "Error: curl is required to download Obsidian."
    exit 1
fi

echo "Fetching latest Obsidian release metadata from GitHub..."
RELEASE_JSON="$(curl -fsSL -H "User-Agent: BookShore-Setup" "$API_URL")"

# Extract all browser_download_url entries without requiring jq
URLS="$(printf '%s\n' "$RELEASE_JSON" | grep -oE '"browser_download_url"[[:space:]]*:[[:space:]]*"[^"]+"' | sed -E 's/.*"([^"]+)"$/\1/')"

DOWNLOAD_URL=""

if [[ "$OS_NAME" == "Darwin" ]]; then
    DOWNLOAD_URL="$(printf '%s\n' "$URLS" | grep -i '\.dmg$' | head -n 1 || true)"
    if [[ -z "$DOWNLOAD_URL" ]]; then
        echo "Error: Could not find a macOS .dmg asset in the latest Obsidian release."
        exit 1
    fi

    TMP_DMG="/tmp/Obsidian-latest.dmg"
    echo "Downloading: $DOWNLOAD_URL"
    curl -fL --progress-bar "$DOWNLOAD_URL" -o "$TMP_DMG"

    echo "Mounting disk image..."
    MOUNT_POINT="$(hdiutil attach -nobrowse "$TMP_DMG" | awk '/\/Volumes\// {for (i=3; i<=NF; i++) printf "%s%s", $i, (i<NF?" ":""); print ""}' | tail -n 1)"
    if [[ -n "$MOUNT_POINT" && -d "$MOUNT_POINT/Obsidian.app" ]]; then
        echo "Installing Obsidian.app to /Applications/..."
        cp -R "$MOUNT_POINT/Obsidian.app" /Applications/
        hdiutil detach "$MOUNT_POINT" >/dev/null || true
        rm -f "$TMP_DMG"
        echo "Done! Obsidian has been installed to /Applications/Obsidian.app."
    else
        echo "Downloaded to $TMP_DMG. Please open it and drag Obsidian.app into /Applications."
    fi

elif [[ "$OS_NAME" == "Linux" ]]; then
    if [[ "$ARCH_NAME" == "aarch64" || "$ARCH_NAME" == "arm64" ]]; then
        DOWNLOAD_URL="$(printf '%s\n' "$URLS" | grep -i 'arm64\.AppImage$' | head -n 1 || true)"
    else
        DOWNLOAD_URL="$(printf '%s\n' "$URLS" | grep -i '\.AppImage$' | grep -vi 'arm64' | head -n 1 || true)"
    fi

    if [[ -z "$DOWNLOAD_URL" ]]; then
        echo "Error: Could not find a matching Linux AppImage asset in the latest Obsidian release."
        exit 1
    fi

    INSTALL_DIR="$HOME/Applications"
    BIN_DIR="$HOME/.local/bin"
    APPIMAGE_PATH="$INSTALL_DIR/Obsidian.AppImage"

    mkdir -p "$INSTALL_DIR" "$BIN_DIR"
    echo "Downloading: $DOWNLOAD_URL"
    curl -fL --progress-bar "$DOWNLOAD_URL" -o "$APPIMAGE_PATH"
    chmod +x "$APPIMAGE_PATH"
    ln -sf "$APPIMAGE_PATH" "$BIN_DIR/obsidian"

    echo ""
    echo "Done! Obsidian was installed to: $APPIMAGE_PATH"
    echo "Symlink created at: $BIN_DIR/obsidian"
    if [[ ":$PATH:" != *":$BIN_DIR:"* ]]; then
        echo "Tip: Add $BIN_DIR to your PATH so 'obsidian' can be launched from anywhere."
    fi
fi

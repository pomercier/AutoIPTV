#!/usr/bin/env bash
set -euo pipefail

REPO="pomercier/AutoIPTV"
API="https://api.github.com/repos/$REPO/releases/latest"

need() { command -v "$1" >/dev/null 2>&1; }
fetch() { curl -fsSL "$1" -o "$2"; }

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

echo "Detecting latest AutoIPTV release..."
json="$(curl -fsSL "$API")"

pick_asset() {
  local pattern="$1"
  echo "$json" | grep -oE '"browser_download_url"[^"]+"[^"]+' | sed -E 's/.*"([^"]+)$/\1/' | grep -E "$pattern" | head -n1
}

if need apt-get; then
  url="$(pick_asset '\\.deb$')"
  [ -n "$url" ] || { echo "No .deb asset found in latest release."; exit 1; }
  echo "Downloading $url"
  fetch "$url" "$tmp/autoiptv.deb"
  echo "Installing (sudo required)..."
  sudo apt install -y "$tmp/autoiptv.deb"
  echo "Installed. Run: autoiptv"
elif need dnf; then
  url="$(pick_asset '\\.rpm$')"
  [ -n "$url" ] || { echo "No .rpm asset found in latest release."; exit 1; }
  echo "Downloading $url"
  fetch "$url" "$tmp/autoiptv.rpm"
  sudo dnf install -y "$tmp/autoiptv.rpm"
  echo "Installed. Run: autoiptv"
elif need pacman; then
  url="$(pick_asset '\\.tar\\.gz$')"
  if [ -n "$url" ]; then
    echo "Tarball available: $url"
  fi
  echo "For Arch/CachyOS, preferred install:" 
  echo "  git clone https://github.com/$REPO.git && cd AutoIPTV/packaging/arch && makepkg -si"
  echo "Or download AppImage from latest release."
  exit 0
else
  url="$(pick_asset '\\.AppImage$')"
  [ -n "$url" ] || { echo "No AppImage asset found in latest release."; exit 1; }
  echo "Downloading $url"
  fetch "$url" "$tmp/AutoIPTV.AppImage"
  chmod +x "$tmp/AutoIPTV.AppImage"
  mkdir -p "$HOME/.local/bin"
  mv "$tmp/AutoIPTV.AppImage" "$HOME/.local/bin/AutoIPTV.AppImage"
  echo "Installed to ~/.local/bin/AutoIPTV.AppImage"
fi

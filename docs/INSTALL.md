# Install & Update Guide

## Automatic builds (GitHub Actions)

Workflow: `.github/workflows/release.yml`

- On every push to `master` and every PR: builds/tests Linux, Android, Windows, macOS.
- On every push to `master`: publishes/updates the **nightly** pre-release with artifacts.
- On tag `v*`: publishes a **versioned release** with all artifacts.

Artifacts: AppImage, `.deb`, `.rpm`, `.tar.gz`, Windows portable ZIP, macOS `.dmg`/`.zip`, Android APK.

## Linux

### Quick install (auto-detect distro)
```bash
curl -fsSL https://raw.githubusercontent.com/pomercier/AutoIPTV/master/scripts/install-linux.sh | bash
```

### Debian / Ubuntu / Mint (APT)
```bash
# download latest .deb from Releases, then:
sudo apt install ./autoiptv-*-Linux-x86_64.deb
# update: install the newer .deb the same way
```

### Fedora / RHEL / openSUSE (DNF/RPM)
```bash
sudo dnf install ./autoiptv-*-Linux-x86_64.rpm
```

### Arch / CachyOS (pacman)
```bash
git clone https://github.com/pomercier/AutoIPTV.git
cd AutoIPTV/packaging/arch
makepkg -si
```
Update: pull latest tag/source, bump `pkgver` if needed, run `makepkg -si` again.

### AppImage (any Linux)
```bash
chmod +x AutoIPTV-*-x86_64.AppImage
./AutoIPTV-*-x86_64.AppImage
```

## Windows

Download `AutoIPTV-*-Windows-x64-portable.zip` from Releases, extract, run `autoiptv.exe`.

## macOS

Download `AutoIPTV-*-macOS.dmg` (or zip) from Releases, open and copy `AutoIPTV.app` to Applications.

## Android / Google TV

Download `AutoIPTV-*-android.apk` from Releases and install.

## Releasing a new version

```bash
./tools/release.sh          # bump + build + tests + hashes
git add -A
git commit -m "Release vX.Y.Z"
git tag vX.Y.Z
git push origin master --tags
```

The GitHub Action will build and publish all platform artifacts automatically.

> [!IMPORTANT]
> This branch is for **Project Radium**, a rewrite of the Emerald Launcher in C++ with SDL3 and [it's own UI system, Lazuli.](https://github.com/LCE-Hub/Lazuli).

> [!IMPORTANT]
> This project does **NOT** tolerate Generative AI usage in any of the code and/or assets.

<div align="center">
  <img height="150" src="https://raw.githubusercontent.com/LCE-Hub/LCE-Emerald-Launcher/refs/heads/main/public/images/icon.png" alt="LCE Emerald Launcher Logo">
  <h1>LCE Emerald Launcher</h1>
  <p><strong>FOSS cross-platform launcher for Minecraft Legacy Console Edition</strong></p>
  <p>
    <img src="https://img.shields.io/badge/version-2.0.0-blue?style=flat-square" alt="Version">
    <img src="https://img.shields.io/badge/license-GPL--3.0-green?style=flat-square" alt="License">
    <img src="https://img.shields.io/badge/platform-Windows%20%7C%20macOS%20%7C%20GNU/Linux%20%7C%20Android-lightgrey?style=flat-square" alt="Platforms">
  </p>
</div>

<p align="center">
  <a href="https://ko-fi.com/kayjann">
    <img src="https://img.shields.io/badge/ko--fi-Donate%20to%20the%20Project-grey?style=for-the-badge&logo=kofi&logoColor=white&labelColor=FF5E5B" alt="Donate to the Project">
  </a>
  <a href="https://discord.gg/cQVKhQXcCx">
    <img src="https://img.shields.io/badge/discord-Join%20the%20Community-grey?style=for-the-badge&logo=discord&logoColor=white&labelColor=5865F2" alt="Join the Community">
  </a>
</p>

---

| Main Screen | Versions Menu | Workshop |
|-------------|---------------|----------|
| <img width="1388" height="918" alt="image" src="https://github.com/user-attachments/assets/28269ade-db3b-4bff-ac15-e8a6eb53a69e" /> | <img width="1551" height="997" alt="image" src="https://github.com/user-attachments/assets/dca543ab-94cf-48ce-8e61-dfe92fe278a7" /> | <img width="1551" height="997" alt="image" src="https://github.com/user-attachments/assets/d7bc0ed2-3bf4-4704-83c3-75c716d13a65" /> |

<a href="https://github.com/LCE-Hub/LCE-Emerald-Launcher/releases/latest">
  <img src="https://raw.githubusercontent.com/rubenpgrady/get-it-on-github/refs/heads/main/get-it-on-github.png" style="width: 160px">
</a>

---

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Installation](#installation)
  - [Windows](#windows)
  - [macOS](#macos)
  - [GNU/Linux](#gnulinux)
- [Building from Source](#building-from-source)
- [Emerald Debugging Protocol (EDB)](#emerald-debugging-protocol-edb)
- [Troubleshooting](#troubleshooting)
- [Acknowledgments](#acknowledgments)
- [License](#license)

---

## Overview

LCE Emerald Launcher is the easiest way to play Minecraft Legacy Console Edition on PC. Install community builds, manage versions, customize skins, and launch instantly from one lightweight hub.

**Why Emerald?** Traditional launchers often rely on bloated frameworks, consuming excessive resources. Emerald is written in the C++ programming language, using only a **very low amount** of RAM (Sorry, Sam Altman.), leaving your PC's resources dedicated to the game itself. As well as the many features that enhances your experiences such as Skins, Capes, Workshop, LCEOnline, etc.

---

## Features

| Feature | Description |
|---------|-------------|
| **Automated Setup** | One-click installation for neoLegacy, NTCE, Revelations, Hellish Ends, Moon Edition and others |
| **Cross-Platform** | Native support for Windows, macOS (Intel & Apple Silicon), Linux (Steam Deck is also supported!) and Android (via [DiamondRuntime](https://github.com/LCE-Hub/DiamondRuntime)) |
| **Lightweight** | Very light RAM usage thanks to the [Lazuli UI Framework](https://github.com/LCE-Hub/Lazuli) and C++ |
| **Easy Configuration** | Built-in settings for username, game parameters, and profiles |
| **Skin Viewer** | Interactive skin preview with layers |
| **Custom Skins** | Import and manage your own skins and capes |
| **Controller Support** | Full gamepad navigation support (keyboard support included) |
| **Discord Rich Presence** | Show your current activity and game status on Discord |
| **Workshop** | Community content like DLCs, Textures, Skins, Mods and more |
| **Free Multiplayer** | Powered by LCEOnline, Emerald provides a free multiplayer service so you can play with anyone without port forwarding! |
| **Developer Tools** | Create and edit 4J's propriatery file formats with ease! |
| **World conversion** | Import `.ms` files, Java worlds or even an Xbox 360/PS3 world! (Beta) |
| **Playtime counting** | Count your playtime and see your most active days! |
| **Controls Customization** | Customize every single bind on any device to any other button! |

---

## Installation

### Windows

| Format | Best For |
|--------|----------|
| `.exe` (NSIS) | Standard installation with uninstaller |
| `.msi` | A fallback option in case the `.exe` does not work |

**⚠️ Windows SmartScreen Warning:**
> Since the launcher is unsigned, Windows may show a "Windows protected your PC" warning. To proceed:
> 1. Click **"More info"**
> 2. Click **"Run anyway"**

### macOS

| Format | Architecture |
|--------|-------------|
| `.dmg` (x64) | Intel Macs |
| `.dmg` (aarch64) | Apple Silicon (M-series and A-series) |
| Homebrew Cask | Intel & Apple Silicon (via tap) |

**Installation Steps:**
1. Download the appropriate DMG for your Mac
2. Open the DMG and drag the app to Applications
3. If you see "app is damaged" error:
   - Right-click the app → **Open** → confirm **Open**
   - Or run: `xattr -cr "/Applications/Emerald Legacy Launcher.app"`

**Homebrew:**
```bash
# Tap the repository
brew tap LCE-Hub/lce-emerald-launcher https://github.com/LCE-Hub/LCE-Emerald-Launcher

# Install stable release
brew install --cask lce-emerald-launcher
```

### GNU/Linux

Multiple distribution formats available:

| Format | Distribution |
|--------|------------|
| `.deb` | Debian, Ubuntu, Linux Mint and other Debian-based distros |
| `.rpm` | RHEL, Fedora, openSUSE and other RHEL-based distros |
| `.AppImage` | Universal (no installation required, recommended) |
| `.flatpak` | Universal with sandboxing |
| Nix flake | NixOS and any Linux with [Nix](https://nixos.org/download/) installed |
| Homebrew | Any Linux with [Homebrew](https://brew.sh/) installed |

**AUR:**
Special thanks to [AntiApple4life](https://aur.archlinux.org/packages?O=0&SeB=m&K=AntiApple4life) for the AUR packages!
```bash
# git version
paru -S emerald-legacy-launcher-git # or yay

# stable version
paru -S emerald-legacy-launcher # or yay

# binary stable version
paru -S emerald-legacy-launcher-bin # or yay
```

**Nix:**
Requires [Nix](https://nixos.org/download/) with flakes enabled (`experimental-features = nix-command flakes` in `nix.conf`).
```bash
# stable release (default)
nix run github:LCE-Hub/LCE-Emerald-Launcher
# or explicitly:
nix run github:LCE-Hub/LCE-Emerald-Launcher#emerald-legacy-launcher

# git / latest main
nix run github:LCE-Hub/LCE-Emerald-Launcher#emerald-legacy-launcher-git

# Install to your user profile
nix profile install github:LCE-Hub/LCE-Emerald-Launcher                  # stable
nix profile install github:LCE-Hub/LCE-Emerald-Launcher#emerald-legacy-launcher-git  # git
```

On NixOS, add the flake as an input and install `packages.<system>.default` / `emerald-legacy-launcher` (stable) or `emerald-legacy-launcher-git` (main).

**Gentoo:**
This repository includes a local Portage overlay under [`gentoo/`](gentoo/). Point `repos.conf` at that directory, then emerge the package (build fetches Cargo/npm deps over the network; Wine/Proton is needed at runtime to launch games):
```bash
# /etc/portage/repos.conf/emerald-legacy-launcher.conf
[emerald-legacy-launcher]
location = /path/to/LCE-Emerald-Launcher/gentoo
auto-sync = no

sudo emerge games-util/emerald-legacy-launcher          # 1.6.1
# sudo emerge =games-util/emerald-legacy-launcher-9999  # live git
```

**Flatpak Installation:**
```bash
flatpak install emerald.flatpak
```

**Homebrew:**
```bash
# Tap the repository
brew tap LCE-Hub/lce-emerald-launcher https://github.com/LCE-Hub/LCE-Emerald-Launcher

# Install stable release
brew install lce-emerald-launcher
```

**Dependencies (if building from source):**
```bash
# Ubuntu/Debian
sudo apt install libwebkit2gtk-4.1-dev libappindicator3-dev librsvg2-dev patchelf libudev-dev

# Fedora
sudo dnf install webkit2gtk4.1-devel libappindicator-gtk3-devel librsvg2-devel patchelf systemd-devel
```

---

## Building from Source

Refer to [BUILDING.md](BUILDING.md).

---

## Emerald Debugging Protocol (EDB)

EDB is a *very* small local TCP server built into the launcher for debugging and live UI work. Implementing it in other launchers is welcome as well. It starts automatically with the launcher and listens on `127.0.0.1:42069`

EDB is intentionally bound to loopback only (except for Android being on any), so it is not reachable from other machines.

### Protocol

Commands are newline-terminated text. Arguments containing spaces must be quoted:

```text
[TOKEN]:COMMAND "argument with spaces" "another one lol"
```

Command names are case-insensitive. Token is required except for the LIST command . Example responses:

```
OK
OK queued
ERR unknown command: YAOI
```

---

## Troubleshooting

### macOS "App is Damaged" Error

```bash
# Remove quarantine attributes
xattr -cr /path/to/Emerald\ Legacy\ Launcher.app
```

### Game Not Launching

1. Verify game files are properly installed via the launcher (also try clicking Repair which will reinstall it but keeps your data)
2. Check that Wine/Proton is installed (Linux only)
3. Check that Wine/GPTK3 are installed (macOS only)
4. Ensure your GPU drivers are up to date

### Controller Not Detected

- Connect controller before launching the launcher or game.
- PlayStation controllers are not supported in-game but work in launcher. **Enable GoldMapper from Help & Options -> Controls**, or use Steam Input.

---

## Acknowledgments

- **neoapps** - Main and most active developer of the Emerald Launcher
- **The Emerald Team** - Technical development and maintenance
- **4J Studios & Mojang** - Original creators of Legacy Console Edition
- **The LCE Community** - Research and foundations for LCE on PC
- **[LCERD](https://github.com/LCERD)** - Research on LCE formats (especially PCK!! thank you so much LCERD!)
- **[MayNL](https://maynl.com)** - Her research on [LCE ANIM values](https://www.maynl.com/lce/anim/) and [Quiver](https://github.com/LCERD/Quiver)/[PCK Studio](https://github.com/LCERD/PCK-Studio) (which were used as a base for the PCK Editor)
- **Str1k3r** - Original creator of LCEOnline
- **DTention** - Original creator of [LCE-Save-Converter](https://github.com/dtentiion/LCE-Save-Converter)
- **dydymiku** - French translation
- **Hvrket** - Russian translation
- **HuntedRaven (Quinn)** - Homebrew, Nix and Gentoo packaging
- **AntiApple4life** - AUR packaging
- **Lilliethelily** - LCEOnline and Cafeberry Artwork
- **DaPogLord** - Help with a lot of Emerald's update artwork
- **Dllie/LCEGuys** - A lot of Workshop content and help with Beta Testing

<img height="150" src="https://raw.githubusercontent.com/LCE-Hub/LCE-Emerald-Launcher/refs/heads/main/no-ai.png" alt="Emerald Launcher was created with zero  Generative AI. Support the humans!">

---

## License

This project is licensed under the **[GNU GPL v3 License](LICENSE)**.

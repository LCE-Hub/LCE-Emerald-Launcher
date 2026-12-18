#!/bin/sh
EMERALD_ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
PRODUCT_NAME=${PRODUCT_NAME:-Emerald Legacy Launcher}
PKG_NAME=${PKG_NAME:-emerald-legacy-launcher}
BIN_NAME=${BIN_NAME:-emerald-legacy-launcher}
DESKTOP_ID=${DESKTOP_ID:-emerald-legacy-launcher}
BUNDLE_ID=${BUNDLE_ID:-com.emerald.legacy}
PUBLISHER=${PUBLISHER:-LCE-Hub}
MAINTAINER=${MAINTAINER:-neoapps <neo@lcehub.org>}
HOMEPAGE=${HOMEPAGE:-https://lcehub.org}
LICENSE=${LICENSE:-GPL-3.0-or-later}
DESCRIPTION=${DESCRIPTION:-FOSS cross-platform launcher for Minecraft Legacy Console Edition}
LONG_DESCRIPTION=${LONG_DESCRIPTION:-Emerald Legacy Launcher is a cross-platform launcher for Minecraft Legacy Console Edition.}
DEEP_LINK_SCHEMES=${DEEP_LINK_SCHEMES:-emerald emeraldlauncher discord-1482504445152460871}
APP_VERSION=${APP_VERSION:-$(sed -n 's/.*VERSION \([0-9][0-9.]*\).*/\1/p' "$EMERALD_ROOT/CMakeLists.txt" | head -n 1)}
DIST_DIR=${DIST_DIR:-dist}
OUT_DIR=${OUT_DIR:-.}
PACKAGE_DIR=${PACKAGE_DIR:-build/package}
ICON_FILE=${ICON_FILE:-$EMERALD_ROOT/public/images/icon.png}
EXTRA_ICONS=${EXTRA_ICONS:-}
RPM_RELEASE=${RPM_RELEASE:-1}
TARGET_ARCH=${TARGET_ARCH:-$(uname -m)}
map_arch() {
    case "$1" in
        x86_64|amd64)
            DEB_ARCH=amd64
            RPM_ARCH=x86_64
            DMG_ARCH=x64
            ;;
        aarch64|arm64)
            DEB_ARCH=arm64
            RPM_ARCH=aarch64
            DMG_ARCH=aarch64
            ;;
        *)
            echo "unsupported architecture: $1" >&2
            exit 1
            ;;
    esac
}

rpm_version() {
    version=$1
    core=${version%%[-+]*}
    if [ "$core" = "$version" ]; then
        printf '%s' "$version"
        return
    fi
    suffix=${version#"$core"}
    suffix=${suffix#-}
    suffix=${suffix#+}
    suffix=$(printf '%s' "$suffix" | sed 's/-/./g; s/+/./g')
    printf '%s~%s' "$core" "$suffix"
}

desktop_mime_types() {
    result=
    for scheme in $DEEP_LINK_SCHEMES; do
        result="${result}x-scheme-handler/${scheme};"
    done
    printf '%s' "$result"
}

write_desktop_file() {
    target=$1
    mkdir -p "$(dirname "$target")"
    {
        printf '[Desktop Entry]\n'
        printf 'Categories=Game;\n'
        printf 'Comment=%s\n' "$DESCRIPTION"
        printf 'Exec=%s %%u\n' "$BIN_NAME"
        printf 'StartupWMClass=%s\n' "$BIN_NAME"
        printf 'Icon=%s\n' "$DESKTOP_ID"
        printf 'Name=%s\n' "$PRODUCT_NAME"
        printf 'Terminal=false\n'
        printf 'Type=Application\n'
        printf 'MimeType=%s\n' "$(desktop_mime_types)"
        printf 'StartupNotify=true\n'
    } > "$target"
}

copy_payload() {
    data=$1
    mkdir -p "$data/usr/bin" \
        "$data/usr/share/applications" \
        "$data/usr/share/icons/hicolor/128x128/apps" \
        "$data/usr/share/doc/$PKG_NAME"
    install -m 755 "$BIN_SOURCE" "$data/usr/bin/$BIN_NAME"
    if [ -f "$EMERALD_ROOT/README.md" ]; then
        install -m 644 "$EMERALD_ROOT/README.md" "$data/usr/share/doc/$PKG_NAME/README.md"
    fi
    if [ -f "$EMERALD_ROOT/LICENSE" ]; then
        install -m 644 "$EMERALD_ROOT/LICENSE" "$data/usr/share/doc/$PKG_NAME/LICENSE"
    fi
    write_desktop_file "$data/usr/share/applications/$DESKTOP_ID.desktop"
    install -m 644 "$ICON_FILE" "$data/usr/share/icons/hicolor/128x128/apps/$DESKTOP_ID.png"
    for entry in $EXTRA_ICONS; do
        size=${entry%%:*}
        source=${entry#*:}
        mkdir -p "$data/usr/share/icons/hicolor/${size}x${size}/apps"
        install -m 644 "$source" "$data/usr/share/icons/hicolor/${size}x${size}/apps/$DESKTOP_ID.png"
    done
}

write_maintainer_scripts() {
    control=$1
    cat > "$control/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q /usr/share/applications || true
fi
if command -v update-mime-database >/dev/null 2>&1; then
    update-mime-database /usr/share/mime >/dev/null 2>&1 || true
fi
EOF
    cat > "$control/prerm" <<'EOF'
#!/bin/sh
set -e
if [ "$1" = "remove" ] || [ "$1" = "deconfigure" ]; then
    if command -v update-desktop-database >/dev/null 2>&1; then
        update-desktop-database -q /usr/share/applications || true
    fi
    if command -v update-mime-database >/dev/null 2>&1; then
        update-mime-database /usr/share/mime >/dev/null 2>&1 || true
    fi
fi
EOF
    chmod 755 "$control/postinst" "$control/prerm"
}

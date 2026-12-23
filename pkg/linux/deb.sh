#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/pkg/common.sh"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --version)
            APP_VERSION=$2
            shift 2
            ;;
        --dist)
            DIST_DIR=$2
            shift 2
            ;;
        --out)
            OUT_DIR=$2
            shift 2
            ;;
        --arch)
            TARGET_ARCH=$2
            shift 2
            ;;
        --product)
            PRODUCT_NAME=$2
            shift 2
            ;;
        --package-dir)
            PACKAGE_DIR=$2
            shift 2
            ;;
        *)
            echo "unknown argument: $1" >&2
            exit 2
            ;;
    esac
done

map_arch "$TARGET_ARCH"
BIN_SOURCE=${BIN_SOURCE:-$DIST_DIR/$BIN_NAME}
mkdir -p "$OUT_DIR"
OUT_FILE=$(CDPATH= cd -- "$OUT_DIR" && pwd)/"${PRODUCT_NAME}_${APP_VERSION}_${DEB_ARCH}.deb"
WORK="$PACKAGE_DIR/deb/${PRODUCT_NAME}_${APP_VERSION}_${DEB_ARCH}"
CONTROL="$WORK/control"
DATA="$WORK/data"
rm -rf "$WORK"
mkdir -p "$CONTROL" "$DATA"
copy_payload "$DATA"
INSTALLED_SIZE=$(find "$DATA" -type f -printf '%s\n' | awk '{ total += $1 } END { printf "%d", total / 1024 }')
{
    printf 'Package: %s\n' "$PKG_NAME"
    printf 'Version: %s\n' "$APP_VERSION"
    printf 'Architecture: %s\n' "$DEB_ARCH"
    printf 'Installed-Size: %s\n' "$INSTALLED_SIZE"
    printf 'Maintainer: %s\n' "$MAINTAINER"
    printf 'Section: games\n'
    printf 'Priority: optional\n'
    printf 'Homepage: %s\n' "$HOMEPAGE"
    if [ -n "${DEB_DEPENDS:-}" ]; then
        printf 'Depends: %s\n' "$DEB_DEPENDS"
    fi
    if [ -n "${DEB_RECOMMENDS:-}" ]; then
        printf 'Recommends: %s\n' "$DEB_RECOMMENDS"
    fi
    if [ -n "${DEB_PROVIDES:-}" ]; then
        printf 'Provides: %s\n' "$DEB_PROVIDES"
    fi
    if [ -n "${DEB_CONFLICTS:-}" ]; then
        printf 'Conflicts: %s\n' "$DEB_CONFLICTS"
    fi
    if [ -n "${DEB_REPLACES:-}" ]; then
        printf 'Replaces: %s\n' "$DEB_REPLACES"
    fi
    printf 'Description: %s\n' "$DESCRIPTION"
    printf ' .\n'
    printf '%s\n' "$LONG_DESCRIPTION" | fold -s -w 78 | sed 's/[[:space:]]*$//; s/^/ /'
} > "$CONTROL/control"
write_maintainer_scripts "$CONTROL"
(CDPATH= cd -- "$DATA" && find . -type f -printf '%P\0' | sort -z | xargs -0 md5sum) > "$CONTROL/md5sums"
printf '2.0\n' > "$WORK/debian-binary"
(CDPATH= cd -- "$CONTROL" && tar --sort=name --mtime='@0' --owner=0 --group=0 --numeric-owner -cf - .) | gzip -n -9 > "$WORK/control.tar.gz"
(CDPATH= cd -- "$DATA" && tar --sort=name --mtime='@0' --owner=0 --group=0 --numeric-owner -cf - .) | gzip -n -9 > "$WORK/data.tar.gz"
(CDPATH= cd -- "$WORK" && ar rcD "$OUT_FILE" debian-binary control.tar.gz data.tar.gz)
printf '%s\n' "$OUT_FILE"

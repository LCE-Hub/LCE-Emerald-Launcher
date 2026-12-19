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
        --release)
            RPM_RELEASE=$2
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
case "$PACKAGE_DIR" in
    /*) ;;
    *) PACKAGE_DIR="$PWD/$PACKAGE_DIR" ;;
esac
map_arch "$TARGET_ARCH"
BIN_SOURCE=${BIN_SOURCE:-$DIST_DIR/$BIN_NAME}
RPM_VERSION=$(rpm_version "$APP_VERSION")
mkdir -p "$OUT_DIR"
OUT_FILE=$(CDPATH= cd -- "$OUT_DIR" && pwd)/"${PRODUCT_NAME}-${APP_VERSION}-${RPM_RELEASE}.${RPM_ARCH}.rpm"
BASE="${PRODUCT_NAME}-${APP_VERSION}-${RPM_RELEASE}.${RPM_ARCH}"
WORK="$PACKAGE_DIR/rpm/$BASE"
PAYLOAD="$WORK/payload"
SPEC="$WORK/SPECS/$PKG_NAME.spec"
rm -rf "$WORK"
mkdir -p "$WORK/BUILD" "$WORK/RPMS" "$WORK/SOURCES" "$WORK/SPECS" "$WORK/BUILDROOT" "$WORK/SRPMS" "$PAYLOAD"
copy_payload "$PAYLOAD"
{
    printf '%%define __strip /bin/true\n'
    printf 'Name: %s\n' "$PKG_NAME"
    printf 'Version: %s\n' "$RPM_VERSION"
    printf 'Release: %s\n' "$RPM_RELEASE"
    printf 'Summary: %s\n' "$DESCRIPTION"
    printf 'License: %s\n' "$LICENSE"
    printf 'URL: %s\n' "$HOMEPAGE"
    printf 'Vendor: %s\n' "$PUBLISHER"
    printf 'Packager: %s\n' "$MAINTAINER"
    printf 'BuildArch: %s\n' "$RPM_ARCH"
    printf 'BuildRoot: %%{_topdir}/BUILDROOT\n'
    if [ -n "${RPM_REQUIRES:-}" ]; then
        printf 'Requires: %s\n' "$RPM_REQUIRES"
    fi
    if [ -n "${RPM_PROVIDES:-}" ]; then
        printf 'Provides: %s\n' "$RPM_PROVIDES"
    fi
    if [ -n "${RPM_RECOMMENDS:-}" ]; then
        printf 'Recommends: %s\n' "$RPM_RECOMMENDS"
    fi
    if [ -n "${RPM_CONFLICTS:-}" ]; then
        printf 'Conflicts: %s\n' "$RPM_CONFLICTS"
    fi
    if [ -n "${RPM_OBSOLETES:-}" ]; then
        printf 'Obsoletes: %s\n' "$RPM_OBSOLETES"
    fi
    printf '\n%%description\n'
    printf '%s\n' "$LONG_DESCRIPTION"
    printf '\n%%prep\n'
    printf '\n%%build\n'
    printf '\n%%install\n'
    printf 'rm -rf %%{buildroot}\n'
    printf 'mkdir -p %%{buildroot}\n'
    printf "cp -a '%s/.' %%{buildroot}/\n" "$PAYLOAD"
    printf '\n%%clean\n'
    printf 'rm -rf %%{buildroot}\n'
    printf '\n%%post\n'
    printf 'if [ -x /usr/bin/update-desktop-database ]; then /usr/bin/update-desktop-database -q /usr/share/applications >/dev/null 2>&1 || :; fi\n'
    printf 'if [ -x /usr/bin/update-mime-database ]; then /usr/bin/update-mime-database /usr/share/mime >/dev/null 2>&1 || :; fi\n'
    printf '\n%%postun\n'
    printf 'if [ -x /usr/bin/update-desktop-database ]; then /usr/bin/update-desktop-database -q /usr/share/applications >/dev/null 2>&1 || :; fi\n'
    printf 'if [ -x /usr/bin/update-mime-database ]; then /usr/bin/update-mime-database /usr/share/mime >/dev/null 2>&1 || :; fi\n'
    printf '\n%%files\n'
    printf '%%defattr(-,root,root,-)\n'
    if [ -f "$PAYLOAD/usr/share/doc/$PKG_NAME/README.md" ]; then
        printf '%%doc /usr/share/doc/%s/README.md\n' "$PKG_NAME"
    fi
    if [ -f "$PAYLOAD/usr/share/doc/$PKG_NAME/LICENSE" ]; then
        printf '%%doc /usr/share/doc/%s/LICENSE\n' "$PKG_NAME"
    fi
    printf '/usr/bin/%s\n' "$BIN_NAME"
    printf '/usr/share/applications/%s.desktop\n' "$DESKTOP_ID"
    printf '/usr/share/icons/hicolor/128x128/apps/%s.png\n' "$DESKTOP_ID"
    for entry in $EXTRA_ICONS; do
        size=${entry%%:*}
        printf '/usr/share/icons/hicolor/%sx%s/apps/%s.png\n' "$size" "$size" "$DESKTOP_ID"
    done
} > "$SPEC"
rpmbuild --define "_topdir $WORK" --define "_builddir $WORK/BUILD" \
    --define "_sourcedir $WORK/SOURCES" --define "_specdir $WORK/SPECS" \
    --define "_rpmdir $WORK/RPMS" --define "_buildrootdir $WORK/BUILDROOT" \
    --define "_srcrpmdir $WORK/SRPMS" -bb "$SPEC"
cp "$(find "$WORK/RPMS/$RPM_ARCH" -type f -name '*.rpm' | head -n 1)" "$OUT_FILE"
printf '%s\n' "$OUT_FILE"

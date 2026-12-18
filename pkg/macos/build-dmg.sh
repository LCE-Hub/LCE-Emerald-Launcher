#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/pkg/common.sh"
APP_SOURCE=
while [ "$#" -gt 0 ]; do
    case "$1" in
        --version)
            APP_VERSION=$2
            shift 2
            ;;
        --app)
            APP_SOURCE=$2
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
APP_SOURCE=${APP_SOURCE:-$ROOT/build/src/$BIN_NAME.app}
if [ ! -d "$APP_SOURCE" ]; then
    echo "app bundle not found: $APP_SOURCE" >&2
    exit 1
fi
command -v hdiutil >/dev/null 2>&1 || {
    echo "hdiutil is required" >&2
    exit 1
}

BASE="${PRODUCT_NAME}_${APP_VERSION}_${DMG_ARCH}"
mkdir -p "$OUT_DIR"
OUT_FILE=$(CDPATH= cd -- "$OUT_DIR" && pwd)/"$BASE.dmg"
WORK="$PACKAGE_DIR/dmg/$BASE"
STAGE="$WORK/stage"
APP="$STAGE/$PRODUCT_NAME.app"
INFO="$APP/Contents/Info.plist"
rm -rf "$WORK"
mkdir -p "$STAGE"
ditto "$APP_SOURCE" "$APP"
PLISTBUDDY=${PLISTBUDDY:-/usr/libexec/PlistBuddy}
plist_delete() {
    "$PLISTBUDDY" -c "Delete $1" "$INFO" >/dev/null 2>&1 || true
}

plist_add() {
    "$PLISTBUDDY" -c "$1" "$INFO"
}

plist_delete ':CFBundleURLTypes'
plist_add 'Add :CFBundleURLTypes array'
index=0
for scheme in $DEEP_LINK_SCHEMES; do
    plist_add "Add :CFBundleURLTypes:$index dict"
    plist_add "Add :CFBundleURLTypes:$index:CFBundleURLName string $BUNDLE_ID $scheme"
    plist_add "Add :CFBundleURLTypes:$index:CFBundleURLSchemes array"
    plist_add "Add :CFBundleURLTypes:$index:CFBundleURLSchemes:0 string $scheme"
    index=$((index + 1))
done
plist_delete ':CFBundleDisplayName'
plist_add "Add :CFBundleDisplayName string $PRODUCT_NAME"
plist_delete ':NSHighResolutionCapable'
plist_add 'Add :NSHighResolutionCapable bool true'
plist_delete ':LSApplicationCategoryType'
plist_add 'Add :LSApplicationCategoryType string public.app-category.games'
if [ -f "$ICON_FILE" ]; then
    ICONSET="$WORK/$DESKTOP_ID.iconset"
    mkdir -p "$ICONSET" "$APP/Contents/Resources"
    for size in 16 32 128 256 512; do
        double=$((size * 2))
        sips -s format png -z "$size" "$size" "$ICON_FILE" --out "$ICONSET/icon_${size}x${size}.png" >/dev/null
        sips -s format png -z "$double" "$double" "$ICON_FILE" --out "$ICONSET/icon_${size}x${size}@2x.png" >/dev/null
    done
    python3 - "$ICONSET" "$APP/Contents/Resources/$DESKTOP_ID.icns" <<'PY' #neo: forgive me lord for the sins i have done
import struct
import sys
iconset, output = sys.argv[1], sys.argv[2]
entries = [
    ('icp4', 'icon_16x16.png', 16),
    ('icp5', 'icon_16x16@2x.png', 32),
    ('icp6', 'icon_32x32@2x.png', 64),
    ('ic11', 'icon_32x32@2x.png', 64),
    ('ic07', 'icon_128x128.png', 128),
    ('ic12', 'icon_128x128.png', 128),
    ('ic08', 'icon_128x128@2x.png', 256),
    ('ic09', 'icon_256x256@2x.png', 512),
    ('ic13', 'icon_256x256@2x.png', 512),
    ('ic10', 'icon_512x512@2x.png', 1024),
    ('ic14', 'icon_512x512@2x.png', 1024),
]
chunks = []
for icon_type, name, size in entries:
    with open('%s/%s' % (iconset, name), 'rb') as source:
        data = source.read()
    width, height = struct.unpack('>II', data[16:24])
    if width != size or height != size:
        raise SystemExit('%s: expected %dx%d, got %dx%d' % (name, size, size, width, height))
    chunks.append(icon_type.encode('ascii') + struct.pack('>I', len(data) + 8) + data)
body = b''.join(chunks)
with open(output, 'wb') as destination:
    destination.write(b'icns' + struct.pack('>I', len(body) + 8) + body)
PY
    plist_delete ':CFBundleIconFile'
    plist_add "Add :CFBundleIconFile string $DESKTOP_ID.icns"
fi
plutil -lint "$INFO" >/dev/null
if [ -n "${APPLE_SIGNING_IDENTITY:-}" ]; then
    codesign --force --deep --options runtime --sign "$APPLE_SIGNING_IDENTITY" "$APP"
fi

ln -s /Applications "$STAGE/Applications"
RAW="$WORK/raw.dmg"
hdiutil create -volname "$PRODUCT_NAME" -srcfolder "$STAGE" -fs HFS+ -format UDRW -ov "$RAW"
if [ "${DMG_LAYOUT:-0}" = 1 ] && [ -z "${CI:-}" ]; then
    MOUNT="$WORK/volume"
    mkdir -p "$MOUNT"
    hdiutil attach "$RAW" -noverify -noautoopen -readwrite -mountpoint "$MOUNT" >/dev/null
    osascript - "$PRODUCT_NAME" <<'APPLESCRIPT'
on run argv
    set volumeName to item 1 of argv
    tell application "Finder"
        tell disk volumeName
            open
            set current view of container window to icon view
            set toolbar visible of container window to false
            set statusbar visible of container window to false
            set bounds of container window to {100, 100, 700, 500}
            set viewOptions to icon view options of container window
            set arrangement of viewOptions to not arranged
            set icon size of viewOptions to 96
            set position of item (volumeName & ".app") of container window to {140, 180}
            set position of item "Applications" of container window to {440, 180}
            close
        end tell
    end tell
end run
APPLESCRIPT
    tries=0
    while [ ! -f "$MOUNT/.DS_Store" ] && [ "$tries" -lt 20 ]; do
        sleep 0.2
        tries=$((tries + 1))
    done
    hdiutil detach "$MOUNT" >/dev/null
fi

hdiutil convert "$RAW" -format UDZO -imagekey zlib-level=9 -o "$OUT_FILE"
if [ -n "${APPLE_SIGNING_IDENTITY:-}" ]; then
    codesign --force --sign "$APPLE_SIGNING_IDENTITY" "$OUT_FILE"
fi
if [ -n "${APPLE_API_KEY_PATH:-}" ] && [ -n "${APPLE_API_KEY:-}" ] && [ -n "${APPLE_API_ISSUER:-}" ]; then
    xcrun notarytool submit "$OUT_FILE" --key "$APPLE_API_KEY_PATH" --key-id "$APPLE_API_KEY" --issuer "$APPLE_API_ISSUER" --wait
    xcrun stapler staple "$OUT_FILE"
fi
printf '%s\n' "$OUT_FILE"

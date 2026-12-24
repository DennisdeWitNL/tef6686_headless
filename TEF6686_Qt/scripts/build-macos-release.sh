#!/usr/bin/env bash
set -euo pipefail

# Usage (derived from qt-radio/scripts/build-macos-release.sh):
#   scripts/build-macos-release.sh
#   QT_DIR="$HOME/Qt/6.11.0/macos" CLEAN=1 scripts/build-macos-release.sh
#   CREATE_DMG=1 SIGN_IDENTITY="Developer ID Application: Name (TEAMID)" scripts/build-macos-release.sh
#
# Output:
#   dist/macos/TEF6686Display.app
#   dist/TEF6686Display-mac.zip (default; set CREATE_ZIP=0 to skip)
#
# Qt needs the Serial Port module. Without QT_DIR the first Qt that has it is used.

APP_NAME="TEF6686Display"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$REPO_ROOT/build-release-macos}"
DIST_DIR="${DIST_DIR:-$REPO_ROOT/dist/macos}"
MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-}"
ARCHS="${ARCHS:-}"
SIGN_IDENTITY="${SIGN_IDENTITY:--}"
CREATE_DMG="${CREATE_DMG:-0}"
CREATE_ZIP="${CREATE_ZIP:-1}"
CLEAN="${CLEAN:-0}"
RUN_TESTS="${RUN_TESTS:-1}"

die() { printf 'error: %s\n' "$*" >&2; exit 1; }
info() { printf '==> %s\n' "$*"; }

for tool in cmake otool file codesign install_name_tool; do
    command -v "$tool" >/dev/null 2>&1 || die "Command not found: $tool"
done

has_serialport() {
    [[ -x "$1/bin/macdeployqt" && ( -f "$1/lib/cmake/Qt6SerialPort/Qt6SerialPortConfig.cmake" ) ]]
}

find_qt_dir() {
    local candidate
    if [[ -n "${QT_DIR:-}" ]]; then
        has_serialport "$QT_DIR" || die "No bin/macdeployqt or no Qt Serial Port module in $QT_DIR. Add Qt Serial Port with the Qt MaintenanceTool."
        printf '%s\n' "$QT_DIR"
        return
    fi
    while IFS= read -r candidate; do
        if has_serialport "$candidate"; then
            printf '%s\n' "$candidate"
            return
        fi
    done < <(ls -d "$HOME"/Qt/6.*/macos 2>/dev/null | sort -rV; printf '%s\n' /opt/homebrew /usr/local)
    die "No Qt with the Serial Port module found. Add Qt Serial Port with the Qt MaintenanceTool, or: brew install qtbase qtserialport"
}

find_mach_o_files() {
    while IFS= read -r file_path; do
        if file "$file_path" | grep -q 'Mach-O'; then printf '%s\n' "$file_path"; fi
    done < <(find "$1" -type f \( -perm -111 -o -name '*.dylib' \))
}

QT_DIR_RESOLVED="$(find_qt_dir)"

if [[ "$CLEAN" == "1" ]]; then
    info "Cleaning previous release build and dist output"
    rm -rf "$BUILD_DIR" "$DIST_DIR"
fi

GENERATOR="Unix Makefiles"
command -v ninja >/dev/null 2>&1 && GENERATOR="Ninja"
if [[ -f "$BUILD_DIR/CMakeCache.txt" ]]; then
    GENERATOR="$(sed -n 's/^CMAKE_GENERATOR:INTERNAL=//p' "$BUILD_DIR/CMakeCache.txt" | head -n 1)"
fi

info "Qt: $QT_DIR_RESOLVED"
info "Build directory: $BUILD_DIR"
info "CMake generator: $GENERATOR"
CMAKE_ARGS=(-S "$REPO_ROOT" -B "$BUILD_DIR" -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_PREFIX_PATH="$QT_DIR_RESOLVED")
[[ -n "$MACOSX_DEPLOYMENT_TARGET" ]] && CMAKE_ARGS+=("-DCMAKE_OSX_DEPLOYMENT_TARGET=$MACOSX_DEPLOYMENT_TARGET")
[[ -n "$ARCHS" ]] && CMAKE_ARGS+=("-DCMAKE_OSX_ARCHITECTURES=$ARCHS")
cmake "${CMAKE_ARGS[@]}"

info "Building $APP_NAME"
cmake --build "$BUILD_DIR" --config Release --parallel

if [[ "$RUN_TESTS" == "1" ]]; then
    info "Running tests"
    QT_QPA_PLATFORM=offscreen ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

BUILT_APP="$BUILD_DIR/$APP_NAME.app"
[[ -d "$BUILT_APP" ]] || die "Built app was not found in $BUILD_DIR"

info "Copying app bundle to dist"
DIST_APP="$DIST_DIR/$APP_NAME.app"
mkdir -p "$DIST_DIR"
rm -rf "$DIST_APP"
/usr/bin/ditto "$BUILT_APP" "$DIST_APP"

info "Deploying Qt frameworks and plugins into app bundle"
# Only the window system and the style are needed. All other plugins would drag in dozens of libraries.
PLUGINS_FROM="$("$QT_DIR_RESOLVED/bin/qmake" -query QT_INSTALL_PLUGINS)"
CONTENTS="$DIST_APP/Contents"
for plugin in platforms/libqcocoa.dylib styles/libqmacstyle.dylib; do
    [[ -f "$PLUGINS_FROM/$plugin" ]] || die "Qt plugin not found: $PLUGINS_FROM/$plugin"
    mkdir -p "$CONTENTS/PlugIns/$(dirname "$plugin")"
    cp -L "$PLUGINS_FROM/$plugin" "$CONTENTS/PlugIns/$plugin"
    chmod u+w "$CONTENTS/PlugIns/$plugin"
done
mkdir -p "$CONTENTS/Resources"
printf '[Paths]\nPlugins = PlugIns\n' > "$CONTENTS/Resources/qt.conf"
"$QT_DIR_RESOLVED/bin/macdeployqt" "$DIST_APP" -no-plugins -always-overwrite -no-codesign

# macdeployqt does not know the plugins copied above, and leaves some references between libraries as they were.
# Point every reference to a library outside the system at the copy in the app; copy what is still missing.
inside_name() {   # /opt/homebrew/.../QtGui.framework/Versions/A/QtGui -> QtGui.framework/Versions/A/QtGui
    case "$1" in
        *.framework/*) printf '%s\n' "$1" | sed -E 's#^.*/([^/]+\.framework/.*)$#\1#' ;;
        *) basename "$1" ;;
    esac
}
for pass in 1 2 3 4 5; do
    copied=0
    while IFS= read -r binary; do
        own="$(otool -D "$binary" | awk 'NR == 2')"
        changes=()
        while IFS= read -r dep; do
            [[ "$dep" == "$own" ]] && continue
            name="$(inside_name "$dep")"
            if [[ ! -f "$CONTENTS/Frameworks/$name" ]]; then
                [[ "$dep" == /* && "$name" != *.framework/* ]] || die "$(basename "$binary") needs $dep, which is not in the app"
                cp -L "$dep" "$CONTENTS/Frameworks/$name"
                chmod u+w "$CONTENTS/Frameworks/$name"
                copied=1
            fi
            changes+=(-change "$dep" "@executable_path/../Frameworks/$name")
        done < <(otool -L "$binary" | awk 'NR > 1 { print $1 }' | grep -E '^(/opt/homebrew/|/usr/local/|/Users/|@rpath/)' || true)
        case "$own" in
            /opt/homebrew/*|/usr/local/*|/Users/*|@rpath/*) changes+=(-id "@executable_path/../Frameworks/$(inside_name "$own")") ;;
        esac
        if (( ${#changes[@]} > 0 )); then
            install_name_tool "${changes[@]}" "$binary" 2>&1 | grep -v 'will invalidate the code signature' || true
        fi
    done < <(find_mach_o_files "$DIST_APP")
    [[ "$copied" == "0" ]] && break
done

info "Signing app bundle with identity: $SIGN_IDENTITY"
SIGN_ARGS=(--force --sign "$SIGN_IDENTITY")
[[ "$SIGN_IDENTITY" != "-" ]] && SIGN_ARGS+=(--options runtime --timestamp)
xattr -cr "$DIST_APP"
# From the inside out: libraries and plugins, then frameworks, then the app itself
find "$CONTENTS/Frameworks" "$CONTENTS/PlugIns" -type f -name '*.dylib' -print0 | xargs -0 -n 1 codesign "${SIGN_ARGS[@]}"
find "$CONTENTS/Frameworks" -maxdepth 1 -name '*.framework' -print0 | xargs -0 -n 1 codesign "${SIGN_ARGS[@]}"
codesign "${SIGN_ARGS[@]}" "$DIST_APP"
codesign --verify --deep --strict "$DIST_APP"

OUTSIDE="$(find_mach_o_files "$DIST_APP" | while IFS= read -r f; do otool -L "$f" | awk 'NR > 1 { print $1 }'; done \
    | grep -E '^(/opt/homebrew|/usr/local|/Users)' | sort -u || true)"
[[ -z "$OUTSIDE" ]] || die "The app still needs libraries from this Mac:"$'\n'"$OUTSIDE"
info "No non-portable library references found"
MINIMUM="$(find_mach_o_files "$DIST_APP" | while IFS= read -r f; do otool -l "$f" | awk '/minos/ { print $2 }'; done | sort -rV | head -n 1)"
info "Runs on macOS $MINIMUM and later, on: $(lipo -archs "$DIST_APP/Contents/MacOS/$APP_NAME")"

if [[ "$CREATE_DMG" == "1" ]]; then
    info "Creating DMG"
    rm -f "$DIST_DIR/../$APP_NAME-mac.dmg"
    hdiutil create -volname "$APP_NAME" -srcfolder "$DIST_APP" -format UDZO "$DIST_DIR/../$APP_NAME-mac.dmg"
fi
if [[ "$CREATE_ZIP" == "1" ]]; then
    ZIP_PATH="$DIST_DIR/../$APP_NAME-mac.zip"
    info "Creating zip: $ZIP_PATH"
    rm -f "$ZIP_PATH"
    /usr/bin/ditto -c -k --sequesterRsrc --keepParent "$DIST_APP" "$ZIP_PATH"
fi
info "Release app is ready: $DIST_APP"

#!/bin/sh
# ============================================================================
# build_rpm.sh — byg en aarch64-RPM af dette depot med Sailfish SDK eller
# generisk rpmbuild (samme tilgang som Fastgrundr).
#
# Kør fra repo-roden:
#   ./tools/build_rpm.sh [VERSION] [TARGET]
#
#   VERSION   standard: værdien "Version:" i rpm/*.spec
#   TARGET    Sailfish-mål, standard: SailfishOS-latest-aarch64
#
# Miljøvariabler:
#   RPM_BUILD_CMAKE_ARGS   ekstra cmake-argumenter, f.eks. toolchain-fil ved
#                          cross-build uden Sailfish SDK.
#
# Kun committede ændringer pakkes (git archive HEAD).
# ============================================================================
set -eu

REPO_ROOT=$(git rev-parse --show-toplevel)
cd "$REPO_ROOT"

REPO=$(git remote get-url origin | sed -E 's#.*[:/]([^/]+)/([^/]+?)(\.git)?$#\1/\2#')
SPEC=$(ls rpm/*.spec | head -n 1)
NAME=$(sed -n 's/^Name:[[:space:]]*//p' "$SPEC" | head -n 1)
SPEC_VERSION=$(sed -n 's/^Version:[[:space:]]*//p' "$SPEC" | head -n 1)
VERSION="${1:-$SPEC_VERSION}"
TARGET="${2:-SailfishOS-latest-aarch64}"
TARBALL="${NAME}-${VERSION}.tar.gz"

log() { printf '[build-rpm][%s] %s\n' "$1" "$2"; }

log INFO "Repo: $REPO   Pakke: $NAME   Version: $VERSION   Target: $TARGET"

# --- 1. Kildetræ som Source0 ---------------------------------------------------
log INFO "Laver kildetræ: $TARBALL (git archive HEAD)"
git archive --format=tar.gz --prefix="${NAME}-${VERSION}/" -o "$TARBALL" HEAD

mkdir -p build

# --- 2. Byg RPM'en --------------------------------------------------------------
RPM=""
if command -v mb2 >/dev/null 2>&1; then
    WORK=$(mktemp -d)
    cp "$SPEC" "$TARBALL" "$WORK/"
    sed -i "s/^Version:.*/Version:        $VERSION/" "$WORK/$(basename "$SPEC")"
    log INFO "Bygger med mb2 (target: $TARGET) ..."
    (cd "$WORK" && mb2 -t "$TARGET" -s "$(basename "$SPEC")")
    RPM=$(find "$WORK/rpmbuild/RPMS" -name "${NAME}-*.aarch64.rpm" 2>/dev/null | sort | tail -n 1 || true)
elif command -v sfdk >/dev/null 2>&1; then
    log INFO "Bygger med sfdk (target: $TARGET) ..."
    sfdk build -t "$TARGET"
    RPM=$(find "$REPO_ROOT/rpmbuild" "$HOME/rpmbuild" -name "${NAME}-*.aarch64.rpm" 2>/dev/null | sort | tail -n 1 || true)
elif command -v rpmbuild >/dev/null 2>&1; then
    # Generisk fallback (CI/plain Linux): rpmbuild --nodeps --target aarch64-linux
    WORK=$(mktemp -d)
    mkdir -p "$WORK/BUILD" "$WORK/RPMS" "$WORK/SOURCES" "$WORK/SPECS" "$WORK/SRPMS"
    cp "$TARBALL" "$WORK/SOURCES/"
    SPEC_COPY="$WORK/SPECS/$(basename "$SPEC")"
    cp "$SPEC" "$SPEC_COPY"
    sed -i "s/^Version:.*/Version:        $VERSION/" "$SPEC_COPY"
    if [ -n "${RPM_BUILD_CMAKE_ARGS:-}" ]; then
        sed -i "s|cmake -S synergi-node -B build -DCMAKE_BUILD_TYPE=Release|cmake -S synergi-node -B build -DCMAKE_BUILD_TYPE=Release $RPM_BUILD_CMAKE_ARGS|" "$SPEC_COPY"
    fi
    log INFO "Bygger med rpmbuild (topdir: $WORK) ..."
    rpmbuild -bb --nodeps --target aarch64-linux \
        --define "_topdir $WORK" \
        --define "_arch aarch64" \
        --define "__os_install_post %{nil}" \
        "$SPEC_COPY"
    RPM=$(find "$WORK/RPMS" -name "${NAME}-*.aarch64.rpm" 2>/dev/null | sort | tail -n 1 || true)
else
    log FATAL "Hverken mb2, sfdk eller rpmbuild fundet."
    rm -f "$TARBALL"
    exit 1
fi

if [ -z "$RPM" ]; then
    log FATAL "Ingen aarch64-RPM produceret — se byggeloggen ovenfor."
    rm -rf "${WORK:-}" "$TARBALL"
    exit 1
fi

# --- 3. Kopier resultatet til build/ --------------------------------------------
cp "$RPM" build/
rm -rf "${WORK:-}"
rm -f "$TARBALL"
log OK "RPM klar: build/$(basename "$RPM")"
log INFO "On-device: én linje i telefonens terminal — se scripts/on-device-check.sh i README"

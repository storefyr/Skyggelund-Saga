#!/bin/sh
# ============================================================================
# Skyggelund Saga — on-device check af synergi-node på Jolla Phone 2026.
#
# Henter seneste release-RPM, installerer den og kører "synergi_node --selftest"
# (synergi-reglen + loopback-transport, ingen vindue), analyserer output og
# udskriver en kopier-venlig PASS/FAIL-rapport.
#
# ÉN kommandolinje i telefonens terminal (pipe virker via /dev/tty re-exec):
#   <hent dette script fra raw.githubusercontent.com, storefyr/Skyggelund-Saga,
#    main, scripts/on-device-check.sh> | sh
# Valgfrit argument = ønsket version (f.eks. "0.1.0").
# ============================================================================
set -u

REPO="storefyr/Skyggelund-Saga"
BRANCH="${SKYGGELUND_BRANCH:-main}"
API="https://api.github.com/repos/${REPO}/releases/latest"
PKG="skyggelund-synergi-node"
BIN="/usr/bin/synergi_node"
TMP="${TMPDIR:-/tmp}/${PKG}-latest.aarch64.rpm"
RUN_LOG="/tmp/synergi-node-selftest.log"
RAPPORT="/tmp/synergi-node-rapport.txt"
SELF_URL="${SKYGGELUND_SELF_URL:-https://raw.githubusercontent.com/${REPO}/${BRANCH}/scripts/on-device-check.sh}"

fetch() {
    url="$1"
    out="${2:-}"
    if command -v curl >/dev/null 2>&1; then
        if [ -n "$out" ]; then curl -fsSL "$url" -o "$out"; else curl -fsSL "$url"; fi
    elif command -v wget >/dev/null 2>&1; then
        if [ -n "$out" ]; then wget -qO "$out" "$url"; else wget -qO- "$url"; fi
    else
        echo "Fejl: curl eller wget kræves" >&2
        return 1
    fi
}

# Bootstrap til én-linjes-kørsel (pipe): re-exec med stdin fra /dev/tty
if [ ! -t 0 ] && [ -z "${SKYGGELUND_REEXEC:-}" ]; then
    tmp="/tmp/$(basename "$SELF_URL")"
    ok=0
    if command -v curl >/dev/null 2>&1; then
        curl -fsSL "$SELF_URL" -o "$tmp" && ok=1
    fi
    if [ "$ok" -eq 0 ] && command -v wget >/dev/null 2>&1; then
        wget -qO "$tmp" "$SELF_URL" && ok=1
    fi
    if [ "$ok" -eq 1 ] && [ -s "$tmp" ]; then
        SKYGGELUND_REEXEC=1
        if sh -c 'exec < /dev/tty' 2>/dev/null; then
            exec sh "$tmp" "$@" < /dev/tty
        else
            exec sh "$tmp" "$@"
        fi
    fi
    echo "Advarsel: kører uden terminal på stdin — devel-su kan muligvis ikke spørge om kodeord." >&2
fi

WANT="${1:-}"
if [ -n "$WANT" ]; then
    WANT=$(printf '%s' "$WANT" | sed -E 's/^v//')
    echo "Ønsker version: ${WANT} (venter indtil den findes; prøver hver 12. sekund)"
fi

echo "[1/4] Henter release-info for ${REPO} ..."
attempt=0
URL=""
while :; do
    attempt=$((attempt + 1))
    URL=""
    if JSON=$(fetch "$API"); then
        if [ -n "$WANT" ]; then
            case "$WANT" in
                *.*) PAT="${PKG}-${WANT}-[0-9]*\\.aarch64\\.rpm$" ;;
                *)   PAT="[-]${WANT}\\.aarch64\\.rpm$" ;;
            esac
            URL=$(printf '%s\n' "$JSON" | grep -oE '"browser_download_url": *"[^"]*aarch64\.rpm"' \
                | sed -E 's/^.*"([^"]*)"$/\1/' | grep -E "$PAT" | sort -V | tail -n 1)
        else
            URL=$(printf '%s\n' "$JSON" | grep -oE '"browser_download_url": *"[^"]*aarch64\.rpm"' \
                | sed -E 's/^.*"([^"]*)"$/\1/' | sort -V | tail -n 1)
        fi
    fi
    if [ -n "$URL" ]; then break; fi
    if [ "$attempt" -ge 100 ]; then
        echo "Fejl: fandt ikke ${WANT:+version $WANT }efter 100 forsøg (~20 min)." >&2
        exit 1
    fi
    echo "Ikke klar endnu (forsøg ${attempt}) — prøver igen om 12s ..."
    sleep 12
done
NAME=${URL##*/}
echo "Seneste RPM: ${NAME}"

echo "[2/4] Downloader + installerer ..."
fetch "$URL" "$TMP" || { echo "Fejl: download fejlede." >&2; exit 1; }
if command -v devel-su >/dev/null 2>&1; then
    rc=1
    attempt=0
    while [ "$attempt" -lt 2 ]; do
        if devel-su pkcon install-local -y --allow-untrusted "$TMP"; then rc=0; break; fi
        rc=$?
        attempt=$((attempt + 1))
        [ "$rc" -ne 1 ] && break
        echo "devel-su fejlede (exit 1) — prøv igen og tast kodeordet." >&2
    done
    case "$rc" in
        0) echo "Installeret: $(rpm -q "$PKG")" ;;
        5) echo "Allerede nyeste — OK." ;;
        *) echo "Advarsel: pkcon exit $rc — kører selftest alligevel." >&2 ;;
    esac
else
    echo "Advarsel: devel-su ikke fundet — antager pakken er installeret." >&2
fi

echo "[3/4] Kører synergi_node --selftest ..."
"$BIN" --selftest > "$RUN_LOG" 2>&1
EXIT_KODE=$?

echo "[4/4] Analyserer ..."
selftest=$(grep -c "synergi-selftest\] OK" "$RUN_LOG" 2>/dev/null || true)
sigsegv=$(grep -ci "segmentation fault" "$RUN_LOG" 2>/dev/null || true)

if [ "$selftest" -gt 0 ] && [ "$EXIT_KODE" = "0" ] && [ "$sigsegv" -eq 0 ]; then
    resultat="PASS"
else
    resultat="FAIL"
fi

if [ "$selftest" -gt 0 ]; then s1="OK"; else s1="FEJL"; fi
if [ "$EXIT_KODE" = "0" ]; then s2="0 (ingen crash)"; else s2="exit=$EXIT_KODE"; fi
if [ "$sigsegv" -eq 0 ] && [ "$EXIT_KODE" != "139" ]; then s3="nej"; else s3="JA — crash!"; fi

{
    echo "=============================================================="
    echo " RAPPORT — synergi-node selftest på Jolla Phone 2026"
    echo "=============================================================="
    echo "Dato:        $(date '+%Y-%m-%d %H:%M:%S')"
    echo "RPM:         $NAME"
    echo "Installeret: $(rpm -q "$PKG" 2>/dev/null || echo '?')"
    echo
    echo "[1] Synergi-selftest (regler + loopback-sync) ... $s1"
    echo "[2] Exit-kode ................................. $s2"
    echo "[3] SIGSEGV ................................... $s3"
    echo
    echo "--- selftest-log ---"
    cat "$RUN_LOG" 2>/dev/null
    echo
    echo "--------------------------------------------------------------"
    echo " SAMLET RESULTAT: $resultat"
    echo "=============================================================="
} > "$RAPPORT"

echo
echo "=== KOPIÉR FRA HER (kopiér ind i PR/issue) ==="
cat "$RAPPORT"
echo "=== KOPIÉR TIL HER ==="
echo
echo "Fuld log: $RUN_LOG — rapport gemt på enheden: $RAPPORT"
[ "$resultat" = "PASS" ]

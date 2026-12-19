#!/bin/sh
#
# Unified test runner for duti.
#
# Usage:
#   ./tests/run_tests.sh [--sanitizers] [--baseline | --security | --all]
#                        [--allow-unsandboxed] [DUTI_BIN]
#
# Options:
#   --sanitizers         Build duti and C unit tests with ASan + fatal UBSan
#   --baseline           Run baseline unit & functional characterization tests (default)
#   --security           Run security regression unit & CLI tests
#   --all                Run both baseline and security test suites
#   --allow-unsandboxed  Allow running self-built stubbed binaries when Seatbelt
#                        sandbox-exec cannot be applied (rejected for caller-supplied
#                        DUTI_BIN, which always requires active Seatbelt isolation)
#

set -u

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
REPO_ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)"
SANDBOX_PROFILE="${SCRIPT_DIR}/sandbox.sb"
LS_STUB_HEADER="${SCRIPT_DIR}/ls_stub.h"

USE_SANITIZERS=0
ALLOW_UNSANDBOXED=0
MODE="baseline"
DUTI_BIN=""

while [ $# -gt 0 ]; do
    case "$1" in
        --sanitizers)
            USE_SANITIZERS=1
            shift
            ;;
        --baseline)
            MODE="baseline"
            shift
            ;;
        --security)
            MODE="security"
            shift
            ;;
        --all)
            MODE="all"
            shift
            ;;
        --allow-unsandboxed)
            ALLOW_UNSANDBOXED=1
            shift
            ;;
        -h|--help)
            sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            DUTI_BIN="$1"
            shift
            ;;
    esac
done

BUILD_TMP="$(mktemp -d /tmp/duti_testbuild_XXXXXX)" || {
    echo "ERROR: mktemp -d failed" >&2
    exit 1
}
trap 'rm -rf "$BUILD_TMP"' EXIT

CC="${CC:-clang}"

# Apply macOS Seatbelt isolation by default; fail closed unless explicitly allowed.
SANDBOX_ACTIVE=0
if command -v sandbox-exec >/dev/null 2>&1 && [ -f "$SANDBOX_PROFILE" ]; then
    if sandbox-exec -f "$SANDBOX_PROFILE" /usr/bin/true 2>/dev/null; then
        SANDBOX_ACTIVE=1
    fi
fi

if [ "$SANDBOX_ACTIVE" -eq 0 ]; then
    if [ -n "$DUTI_BIN" ]; then
        echo "ERROR: Active Seatbelt sandbox-exec is required for caller-supplied binary: $DUTI_BIN" >&2
        echo "Omit DUTI_BIN to build and run against compile-time LaunchServices stubs instead." >&2
        exit 1
    fi
    if [ "$ALLOW_UNSANDBOXED" -eq 1 ]; then
        echo "Note: sandbox-exec unavailable; continuing with compile-time LaunchServices stubs (--allow-unsandboxed)." >&2
    else
        echo "ERROR: Seatbelt sandbox-exec could not be applied (refusing to fail open)." >&2
        echo "Re-run with --allow-unsandboxed (without DUTI_BIN) to build and test against compile-time LaunchServices stubs." >&2
        exit 1
    fi
fi

if [ "$USE_SANITIZERS" -eq 1 ]; then
    export UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1"
    export ASAN_OPTIONS="detect_leaks=0:abort_on_error=1"
fi

run_sandboxed() {
    if [ "$SANDBOX_ACTIVE" -eq 1 ]; then
        sandbox-exec -f "$SANDBOX_PROFILE" "$@"
    else
        "$@"
    fi
}

# Compile helper that preserves whitespace in REPO_ROOT, SCRIPT_DIR, and output paths,
# stubs out LaunchServices write APIs via ls_stub.h, and enables fatal UBSan when requested.
compile_test_bin() {
    out_bin="$1"
    shift
    if [ "$USE_SANITIZERS" -eq 1 ]; then
        "$CC" \
            -I "$REPO_ROOT" \
            -include "$LS_STUB_HEADER" \
            -g -Wall -Wextra -Wno-deprecated-declarations \
            -fsanitize=address,undefined \
            -fno-sanitize-recover=undefined \
            -fno-omit-frame-pointer \
            -framework ApplicationServices -framework CoreFoundation \
            "$@" -o "$out_bin"
    else
        "$CC" \
            -I "$REPO_ROOT" \
            -include "$LS_STUB_HEADER" \
            -g -Wall -Wextra -Wno-deprecated-declarations \
            -framework ApplicationServices -framework CoreFoundation \
            "$@" -o "$out_bin"
    fi
}

# Generate a temporary version.c without touching the working tree
sed 's/@PACKAGE_VERSION@/test/' "${REPO_ROOT}/version.c.in" > "${BUILD_TMP}/version.c" || exit 1

if [ -z "$DUTI_BIN" ]; then
    DUTI_BIN="${BUILD_TMP}/duti"
    compile_test_bin "$DUTI_BIN" \
        "${REPO_ROOT}/duti.c" \
        "${REPO_ROOT}/handler.c" \
        "${REPO_ROOT}/plist.c" \
        "${REPO_ROOT}/util.c" \
        "${BUILD_TMP}/version.c" || exit 1
fi

OVERALL_RC=0

run_baseline() {
    echo "=== Building & running baseline unit tests ==="
    if ! compile_test_bin "${BUILD_TMP}/test_unit" \
        "${SCRIPT_DIR}/test_unit.c" \
        "${REPO_ROOT}/handler.c" \
        "${REPO_ROOT}/plist.c" \
        "${REPO_ROOT}/util.c"; then
        OVERALL_RC=1
        return 1
    fi
    run_sandboxed "${BUILD_TMP}/test_unit" || OVERALL_RC=1

    echo "=== Running baseline functional CLI tests ==="
    run_sandboxed sh "${SCRIPT_DIR}/test_functional.sh" "$DUTI_BIN" || OVERALL_RC=1
}

run_security() {
    echo "=== Building & running security unit tests ==="
    if ! compile_test_bin "${BUILD_TMP}/test_security_unit" \
        "${SCRIPT_DIR}/test_security_unit.c" \
        "${REPO_ROOT}/handler.c" \
        "${REPO_ROOT}/plist.c" \
        "${REPO_ROOT}/util.c"; then
        OVERALL_RC=1
        return 1
    fi
    run_sandboxed "${BUILD_TMP}/test_security_unit" || OVERALL_RC=1

    echo "=== Running security CLI tests ==="
    run_sandboxed sh "${SCRIPT_DIR}/test_security.sh" "$DUTI_BIN" || OVERALL_RC=1
}

case "$MODE" in
    baseline)
        run_baseline || OVERALL_RC=1
        ;;
    security)
        run_security || OVERALL_RC=1
        ;;
    all)
        run_baseline || OVERALL_RC=1
        run_security || OVERALL_RC=1
        ;;
esac

exit "$OVERALL_RC"

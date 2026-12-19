#!/bin/sh
#
# Security regression test suite for duti CLI.
#
# Tests memory safety, CoreFoundation type-confusion hardening, DoS bounds,
# FIFO/TOCTOU protection, input validation, error propagation, and terminal
# escape-sequence sanitization.
#

set -u

DUTI_BIN="${1:-./duti}"

if [ ! -x "$DUTI_BIN" ]; then
    echo "ERROR: duti binary not found or not executable: $DUTI_BIN" >&2
    exit 1
fi

TMPDIR="$(mktemp -d /tmp/duti_sec_XXXXXX)" || {
    echo "ERROR: mktemp -d failed" >&2
    exit 1
}
trap 'rm -rf "$TMPDIR"' EXIT

TESTS_RUN=0
TESTS_FAILED=0

pass() {
    TESTS_RUN=$((TESTS_RUN + 1))
}

fail() {
    TESTS_RUN=$((TESTS_RUN + 1))
    TESTS_FAILED=$((TESTS_FAILED + 1))
    echo "FAIL [security-cli]: $1" >&2
}

# Helper: run command with a timeout (seconds) using python3 so FIFO hangs fail fast
run_with_timeout() {
    secs="$1"
    shift
    python3 -c '
import subprocess, sys
timeout = float(sys.argv[1])
cmd = sys.argv[2:]
try:
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
    sys.stdout.buffer.write(p.stdout + p.stderr)
    sys.exit(p.returncode)
except subprocess.TimeoutExpired:
    sys.stderr.write("TIMEOUT\n")
    sys.exit(124)
' "$secs" "$@"
}

# Check exit code is normal (not signal-killed >= 128 or negative) and equals expected
assert_clean_rc() {
    desc="$1"
    want="$2"
    got="$3"
    if [ "$got" -eq "$want" ]; then
        pass
    elif [ "$got" -ge 128 ]; then
        fail "$desc (CRASHED with signal $((got - 128)), want rc=$want)"
    else
        fail "$desc (got rc=$got, want rc=$want)"
    fi
}

assert_clean_nonzero() {
    desc="$1"
    got="$2"
    if [ "$got" -gt 0 ] && [ "$got" -lt 128 ]; then
        pass
    elif [ "$got" -ge 128 ]; then
        fail "$desc (CRASHED with signal $((got - 128)))"
    else
        fail "$desc (got rc=$got, want clean non-zero exit)"
    fi
}

# 1. Leading NUL byte stack-buffer-underflow (line[-1])
out="$(printf '\000hello\n' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_clean_rc "leading NUL byte does not crash/underflow" 2 "$rc"

# 2. Embedded NUL byte smuggling rejected explicitly
out="$(printf 'com.apple.Safari\000public.html all\n' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_clean_rc "embedded NUL byte rejected cleanly" 2 "$rc"
case "$out" in
    *"NUL"*)
        pass
        ;;
    *)
        fail "embedded NUL byte should report NUL error (got: $out)"
        ;;
esac

# 3. Valid last line without trailing newline is handled cleanly (not 'line too long')
out="$(printf '# comment without trailing newline' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_clean_rc "EOF without trailing newline accepted" 0 "$rc"

# 4. CRLF settings file with leading/trailing whitespace handled cleanly
printf '   # indented comment\r\n   \r\n' > "$TMPDIR/crlf.duti"
out="$("$DUTI_BIN" "$TMPDIR/crlf.duti" 2>&1)"
rc=$?
assert_clean_rc "CRLF and indented comments handled cleanly" 0 "$rc"

# 5. Extra 4th token on settings line rejected as parse error
out="$(printf 'com.apple.Safari public.html all extra_token\n' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_clean_rc "extra 4th token rejected" 1 "$rc"

# 6. fsethandler propagates duti_handler_set failure in exit status
out="$(printf 'com.apple.Safari public.html bogusrole\n' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_clean_nonzero "fsethandler propagates handler_set error" "$rc"

# 7. Malformed plist type confusion: root <array>
cat > "$TMPDIR/tc_root_array.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><array><string>boom</string></array></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/tc_root_array.plist" 2>&1)"
rc=$?
assert_clean_rc "plist root <array> rejected without crash" 1 "$rc"

# 8. Malformed plist type confusion: DUTISettings is <string>
cat > "$TMPDIR/tc_settings_str.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>DUTISettings</key><string>not_an_array</string></dict></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/tc_settings_str.plist" 2>&1)"
rc=$?
assert_clean_rc "plist DUTISettings=<string> rejected without crash" 1 "$rc"

# 9. Malformed plist type confusion: DUTISettings entry is <integer>
cat > "$TMPDIR/tc_entry_int.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>DUTISettings</key><array><integer>123</integer></array></dict></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/tc_entry_int.plist" 2>&1)"
rc=$?
assert_clean_rc "plist entry=<integer> rejected without crash" 1 "$rc"

# 10. Malformed plist type confusion: DUTIBundleIdentifier is <integer>
cat > "$TMPDIR/tc_bid_int.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>DUTISettings</key><array><dict>
<key>DUTIBundleIdentifier</key><integer>42</integer>
<key>DUTIURLScheme</key><string>http</string>
</dict></array></dict></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/tc_bid_int.plist" 2>&1)"
rc=$?
assert_clean_rc "plist DUTIBundleIdentifier=<integer> rejected without crash" 1 "$rc"

# 11. Malformed plist type confusion: DUTIURLScheme is <array>
cat > "$TMPDIR/tc_scheme_arr.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>DUTISettings</key><array><dict>
<key>DUTIBundleIdentifier</key><string>com.apple.Safari</string>
<key>DUTIURLScheme</key><array><string>http</string></array>
</dict></array></dict></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/tc_scheme_arr.plist" 2>&1)"
rc=$?
assert_clean_rc "plist DUTIURLScheme=<array> rejected without crash" 1 "$rc"

# 12. Malformed plist type confusion: DUTIUniformTypeIdentifier is <true/>
cat > "$TMPDIR/tc_uti_bool.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>DUTISettings</key><array><dict>
<key>DUTIBundleIdentifier</key><string>com.apple.Safari</string>
<key>DUTIUniformTypeIdentifier</key><true/>
<key>DUTIRole</key><string>all</string>
</dict></array></dict></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/tc_uti_bool.plist" 2>&1)"
rc=$?
assert_clean_rc "plist DUTIUniformTypeIdentifier=<true/> rejected without crash" 1 "$rc"

# 13. Malformed plist type confusion: DUTIRole is <dict/>
cat > "$TMPDIR/tc_role_dict.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>DUTISettings</key><array><dict>
<key>DUTIBundleIdentifier</key><string>com.apple.Safari</string>
<key>DUTIUniformTypeIdentifier</key><string>public.html</string>
<key>DUTIRole</key><dict/>
</dict></array></dict></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/tc_role_dict.plist" 2>&1)"
rc=$?
assert_clean_rc "plist DUTIRole=<dict/> rejected without crash" 1 "$rc"

# 14. Oversized plist file (>16 MiB) rejected cleanly before parsing (DoS bound)
python3 -c '
import sys
with open(sys.argv[1], "wb") as f:
    f.seek(17 * 1024 * 1024)
    f.write(b"\n")
' "$TMPDIR/oversized.plist"
out="$(run_with_timeout 5 "$DUTI_BIN" "$TMPDIR/oversized.plist")"
rc=$?
assert_clean_rc "oversized >16MiB plist rejected cleanly" 1 "$rc"
case "$out" in
    *"maximum allowed size"*)
        pass
        ;;
    *)
        fail "oversized plist not rejected by size cap (got: $out)"
        ;;
esac

# 15. FIFO / named pipe fails immediately without hanging
mkfifo "$TMPDIR/evil_fifo"
out="$(run_with_timeout 3 "$DUTI_BIN" "$TMPDIR/evil_fifo")"
rc=$?
assert_clean_rc "FIFO rejected immediately without hanging" 1 "$rc"

# 16. Unknown UTI with -u does not crash or emit internal null CFStringRef error
out="$("$DUTI_BIN" -u com.example.duti.does.not.exist.9876 2>&1)"
rc=$?
assert_clean_nonzero "-u unknown UTI exits cleanly non-zero" "$rc"
case "$out" in
    *"null CFStringRef"*)
        fail "-u unknown UTI leaked internal cf2c null CFStringRef error"
        ;;
    *)
        pass
        ;;
esac

# 17. Unknown extension with -e does not crash or emit internal null CFStringRef error
out="$("$DUTI_BIN" -e dutiunknownextxyz9876 2>&1)"
rc=$?
if [ "$rc" -ge 128 ]; then
    fail "-e unknown extension crashed with signal $((rc - 128))"
else
    pass
fi
case "$out" in
    *"null CFStringRef"*)
        fail "-e unknown extension leaked internal cf2c null CFStringRef error"
        ;;
    *)
        pass
        ;;
esac

# 18. -h combined with -s must print usage and exit 1 (must NOT invoke setter)
out="$("$DUTI_BIN" -h -s com.apple.Safari public.html bogusrole 2>&1)"
rc=$?
assert_clean_rc "-h -s exits 1 without calling handler setter" 1 "$rc"
case "$out" in
    *"usage:"*)
        pass
        ;;
    *)
        fail "-h -s did not print usage (output: $out)"
        ;;
esac

# 19. Input validation: invalid bundle IDs rejected BEFORE calling LaunchServices
for bad_bid in "" "com.evil/app" "com.evil:app" "com.evil app" "$(printf 'com.evil\033[31m')"; do
    out="$("$DUTI_BIN" -s "$bad_bid" public.html all 2>&1)"
    rc=$?
    assert_clean_rc "invalid bundle ID rejected" 2 "$rc"
    case "$out" in
        *"invalid bundle identifier"*)
            pass
            ;;
        *)
            fail "invalid bundle ID was not rejected by validator (got: $out)"
            ;;
    esac
done

# 19b. MIME type with '/' still accepted by type validator (reaches dynamic UTI check)
out="$("$DUTI_BIN" -s com.apple.Safari application/x-duti-unknown-9876 all 2>&1)"
rc=$?
assert_clean_rc "MIME type with slash reaches dynamic UTI check" 2 "$rc"
case "$out" in
    *"dynamic UTI"*)
        pass
        ;;
    *)
        fail "MIME type with slash was unexpectedly rejected by type validator (got: $out)"
        ;;
esac

# 20. Input validation: invalid URL schemes rejected BEFORE calling LaunchServices
for bad_scheme in "" "http://evil.com" "foo:bar" "-bad" "$(printf 'http\033[31m')"; do
    out="$("$DUTI_BIN" -s com.apple.Safari "$bad_scheme" 2>&1)"
    rc=$?
    assert_clean_rc "invalid URL scheme rejected" 2 "$rc"
    case "$out" in
        *"invalid URL scheme"*)
            pass
            ;;
        *)
            fail "invalid URL scheme was not rejected by validator (got: $out)"
            ;;
    esac
done

# 21. Terminal escape-sequence sanitization: ESC (0x1b) must not appear raw in output
esc_arg="$(printf 'bad\033[31mrole')"
python3 -c '
import subprocess, sys
p = subprocess.run([sys.argv[1], "-s", "com.apple.Safari", "public.html", sys.argv[2]],
                   stdout=subprocess.PIPE, stderr=subprocess.PIPE)
combined = p.stdout + p.stderr
sys.exit(0 if b"\x1b" not in combined else 1)
' "$DUTI_BIN" "$esc_arg"
rc=$?
if [ "$rc" -eq 0 ]; then
    pass
else
    fail "raw ESC (0x1b) control byte emitted in stderr/stdout"
fi

# 22. Large directory (500 files) finishes quickly
mkdir -p "$TMPDIR/bigdir"
python3 -c '
import os, sys
d = sys.argv[1]
for i in range(500):
    with open(os.path.join(d, f"{i:04d}.duti"), "w") as f:
        f.write("# ok\n")
' "$TMPDIR/bigdir"
out="$(run_with_timeout 5 "$DUTI_BIN" "$TMPDIR/bigdir")"
rc=$?
assert_clean_rc "500-file directory finishes within timeout" 0 "$rc"

# 23. Binary plist containing embedded U+0000 NUL in string must be rejected (no silent truncation)
python3 -c '
import plistlib, sys
data = {
    "DUTISettings": [
        {
            "DUTIBundleIdentifier": "com.apple.Safari\x00evil",
            "DUTIURLScheme": "ftp",
        }
    ]
}
with open(sys.argv[1], "wb") as f:
    plistlib.dump(data, f, fmt=plistlib.FMT_BINARY)
' "$TMPDIR/bin_nul.plist"
out="$("$DUTI_BIN" "$TMPDIR/bin_nul.plist" 2>&1)"
rc=$?
assert_clean_rc "binary plist embedded NUL rejected" 1 "$rc"
case "$out" in
    *"failed to set com.apple.Safari"*)
        fail "binary plist embedded NUL silently truncated and reached setter (got: $out)"
        ;;
    *"embedded NUL"*)
        pass
        ;;
    *)
        fail "binary plist embedded NUL did not report embedded NUL error (got: $out)"
        ;;
esac

# 24. 2047-byte line boundary accepted consistently with LF, EOF, and CRLF
python3 -c '
import subprocess, sys
duti = sys.argv[1]
payload = b"#" + b"a" * 2046  # 2047 bytes = MAXPATHLEN*2 - 1
for label, suffix, want in [("LF", b"\n", 0), ("EOF", b"", 0), ("CRLF", b"\r\n", 0), ("2048+CRLF", b"a\r\n", 2)]:
    p = subprocess.run([duti], input=payload + suffix, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode != want:
        sys.stderr.write(f"line boundary {label}: got rc={p.returncode}, want {want}\n")
        sys.exit(1)
' "$DUTI_BIN"
rc=$?
if [ "$rc" -eq 0 ]; then
    pass
else
    fail "2047-byte line CRLF/LF/EOF consistency check failed"
fi

# 25. argv[0] / option errors must be sanitized against ESC injection (-h, -Z, -d, -\x1b)
python3 -c '
import subprocess, sys
duti = sys.argv[1]
cases = [
    ["duti\x1b[31m", "-h"],
    ["duti\x1b[31m", "-Z"],
    ["duti\x1b[31m", "-d"],
    ["duti", "-\x1b"],
]
for argv in cases:
    p = subprocess.run(argv, executable=duti,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    combined = p.stdout + p.stderr
    if p.returncode != 1 or b"\x1b" in combined:
        sys.stderr.write(f"argv/getopt ESC leak for {argv!r}: rc={p.returncode}\n")
        sys.exit(1)
' "$DUTI_BIN"
rc=$?
if [ "$rc" -eq 0 ]; then
    pass
else
    fail "raw ESC (0x1b) emitted via argv[0] or getopt() error output"
fi

echo "security CLI tests: $TESTS_RUN run, $TESTS_FAILED failed"
[ "$TESTS_FAILED" -eq 0 ]

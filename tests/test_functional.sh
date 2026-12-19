#!/bin/sh
#
# Baseline functional & CLI characterization test suite for duti.
#
# Verifies existing legitimate CLI flags, settings file parsing, XML plist
# handling, symlink support, directory lexical ordering, and exit codes.
# Never mutates real macOS LaunchServices user defaults.
#

set -u

DUTI_BIN="${1:-./duti}"

if [ ! -x "$DUTI_BIN" ]; then
    echo "ERROR: duti binary not found or not executable: $DUTI_BIN" >&2
    exit 1
fi

TMPDIR="$(mktemp -d /tmp/duti_func_XXXXXX)" || {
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
    echo "FAIL: $1" >&2
}

assert_rc() {
    desc="$1"
    want="$2"
    got="$3"
    if [ "$got" -eq "$want" ]; then
        pass
    else
        fail "$desc (got rc=$got, want rc=$want)"
    fi
}

assert_contains() {
    desc="$1"
    haystack="$2"
    needle="$3"
    case "$haystack" in
        *"$needle"*)
            pass
            ;;
        *)
            fail "$desc (expected substring '$needle' in '$haystack')"
            ;;
    esac
}

assert_not_contains() {
    desc="$1"
    haystack="$2"
    needle="$3"
    case "$haystack" in
        *"$needle"*)
            fail "$desc (unexpected substring '$needle' in '$haystack')"
            ;;
        *)
            pass
            ;;
    esac
}

# 1. -V prints version and exits 0
out="$("$DUTI_BIN" -V 2>&1)"
rc=$?
assert_rc "-V exits 0" 0 "$rc"
if [ -n "$out" ]; then
    pass
else
    fail "-V outputs non-empty version"
fi

# 2. -h prints usage to stderr and exits 1
out="$("$DUTI_BIN" -h 2>&1)"
rc=$?
assert_rc "-h exits 1" 1 "$rc"
assert_contains "-h prints usage" "$out" "usage:"

# 3. Unknown flag exits 1
out="$("$DUTI_BIN" -Z 2>&1)"
rc=$?
assert_rc "unknown flag exits 1" 1 "$rc"
assert_contains "unknown flag prints usage" "$out" "usage:"

# 4. -s with invalid argument counts exits 1
for extra in "" "com.apple.Safari" "a b c d"; do
    # shellcheck disable=SC2086
    out="$("$DUTI_BIN" -s $extra 2>&1)"
    rc=$?
    assert_rc "-s with invalid arg count ($extra) exits 1" 1 "$rc"
done

# 5. Multiple positional arguments without -s exits 1
out="$("$DUTI_BIN" foo bar 2>&1)"
rc=$?
assert_rc "two positional args without -s exits 1" 1 "$rc"

# 6. Non-existent settings file exits 2
out="$("$DUTI_BIN" "$TMPDIR/does_not_exist.duti" 2>&1)"
rc=$?
assert_rc "nonexistent settings path exits 2" 2 "$rc"

# 7. Unsupported special file (/dev/null) exits 1
out="$("$DUTI_BIN" /dev/null 2>&1)"
rc=$?
assert_rc "/dev/null exits 1" 1 "$rc"
assert_contains "/dev/null unsupported message" "$out" "not a supported settings path"

# 8. -s with unrecognized role exits 2
out="$("$DUTI_BIN" -s com.apple.Safari public.html bogusrole 2>&1)"
rc=$?
assert_rc "-s bogus role exits 2" 2 "$rc"
assert_contains "-s bogus role message" "$out" "unrecognized"

# 9. -s with empty dot extension exits 2
out="$("$DUTI_BIN" -s com.apple.Safari . all 2>&1)"
rc=$?
assert_rc "-s empty dot extension exits 2" 2 "$rc"

# 10. -s with unregistered extension exits 2 (dynamic UTI check)
out="$("$DUTI_BIN" -s com.apple.Safari .dutitestunknownext9876 all 2>&1)"
rc=$?
assert_rc "-s unregistered extension exits 2" 2 "$rc"
assert_contains "-s unregistered extension mentions dynamic UTI" "$out" "dynamic UTI"

# 11. -s with unregistered MIME type exits 2 (dynamic UTI check)
out="$("$DUTI_BIN" -s com.apple.Safari application/x-duti-unknown-9876 all 2>&1)"
rc=$?
assert_rc "-s unregistered MIME type exits 2" 2 "$rc"
assert_contains "-s unregistered MIME mentions dynamic UTI" "$out" "dynamic UTI"

# 12. -s with non-conformant UTI exits 2
out="$("$DUTI_BIN" -s com.apple.Safari com.example.duti.nonconformant.9876 all 2>&1)"
rc=$?
assert_rc "-s non-conformant UTI exits 2" 2 "$rc"
assert_contains "-s non-conformant UTI message" "$out" "does not conform"

# 13. -x and -e with empty extension after dot exit 2
for flag in -x -e; do
    for arg in "." "foo."; do
        out="$("$DUTI_BIN" "$flag" "$arg" 2>&1)"
        rc=$?
        assert_rc "$flag $arg exits 2" 2 "$rc"
        assert_contains "$flag $arg message" "$out" "no extension provided"
    done
done

# 14. -d and -l on nonexistent UTI exit 1
out="$("$DUTI_BIN" -d com.example.duti.nonexistent.uti.9876 2>&1)"
rc=$?
assert_rc "-d nonexistent UTI exits 1" 1 "$rc"
assert_contains "-d nonexistent message" "$out" "no default handler"

out="$("$DUTI_BIN" -l com.example.duti.nonexistent.uti.9876 2>&1)"
rc=$?
assert_rc "-l nonexistent UTI exits 1" 1 "$rc"
assert_contains "-l nonexistent message" "$out" "no handlers"

# 15. Stdin: empty input exits 0
out="$("$DUTI_BIN" < /dev/null 2>&1)"
rc=$?
assert_rc "empty stdin exits 0" 0 "$rc"

# 16. Stdin: comments and blank lines only exits 0
out="$(printf '# comment line\n\n# another comment\n' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_rc "comments and blanks on stdin exits 0" 0 "$rc"

# 17. Stdin: single-token line fails parsing and exits 1
out="$(printf 'only_one_token\n' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_rc "single-token stdin exits 1" 1 "$rc"
assert_contains "single-token stdin parsing failed" "$out" "parsing failed"

# 18. Stdin: oversized line (>2048 chars) exits 2
out="$(python3 -c 'print("A" * 3000)' | "$DUTI_BIN" 2>&1)"
rc=$?
assert_rc "oversized line exits 2" 2 "$rc"
assert_contains "oversized line message" "$out" "line too long"

# 19. Settings file mode + symlink to settings file
cat > "$TMPDIR/settings.duti" <<'EOF'
# Sample valid comments-only settings file

# End of file
EOF
out="$("$DUTI_BIN" "$TMPDIR/settings.duti" 2>&1)"
rc=$?
assert_rc "valid comments-only settings file exits 0" 0 "$rc"

ln -s "$TMPDIR/settings.duti" "$TMPDIR/settings_link.duti"
out="$("$DUTI_BIN" "$TMPDIR/settings_link.duti" 2>&1)"
rc=$?
assert_rc "symlink to settings file exits 0" 0 "$rc"

# 20. Settings file with valid 3-token line reaches role/UTI check without parse error
cat > "$TMPDIR/parse_check.duti" <<'EOF'
# Valid 3-token syntax with non-conformant UTI
com.apple.Safari	com.example.duti.nonconformant.9876	all
EOF
out="$("$DUTI_BIN" "$TMPDIR/parse_check.duti" 2>&1)"
assert_contains "settings file 3-token reaches UTI conformant check" "$out" "does not conform"
assert_not_contains "settings file 3-token has no parse error" "$out" "parsing failed"

# 21. Plist file mode: valid empty plist + symlink + missing settings + malformed XML
cat > "$TMPDIR/empty.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>DUTISettings</key>
	<array/>
</dict>
</plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/empty.plist" 2>&1)"
rc=$?
assert_rc "valid empty plist exits 0" 0 "$rc"

ln -s "$TMPDIR/empty.plist" "$TMPDIR/link.plist"
out="$("$DUTI_BIN" "$TMPDIR/link.plist" 2>&1)"
rc=$?
assert_rc "symlink to plist exits 0" 0 "$rc"

cat > "$TMPDIR/no_settings.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>WrongKey</key><array/></dict></plist>
EOF
out="$("$DUTI_BIN" "$TMPDIR/no_settings.plist" 2>&1)"
rc=$?
assert_rc "plist missing DUTISettings exits 1" 1 "$rc"

printf '<plist><broken' > "$TMPDIR/malformed.plist"
out="$("$DUTI_BIN" "$TMPDIR/malformed.plist" 2>&1)"
rc=$?
assert_rc "malformed plist exits 1" 1 "$rc"

# 22. Directory mode: lexical ordering, skip dotfiles, skip subdirs, follow symlinked file
mkdir -p "$TMPDIR/confdir/subdir"
printf '# third\n' > "$TMPDIR/confdir/03-gamma"
printf '# first\n' > "$TMPDIR/confdir/01-alpha"
cp "$TMPDIR/empty.plist" "$TMPDIR/confdir/02-beta.plist"
printf 'invalid_dotfile_line\n' > "$TMPDIR/confdir/.hidden"
printf 'invalid_subdir_line\n' > "$TMPDIR/confdir/subdir/nested"
ln -s "$TMPDIR/settings.duti" "$TMPDIR/confdir/04-delta-link"

out="$("$DUTI_BIN" -v "$TMPDIR/confdir" 2>&1)"
rc=$?
assert_rc "directory mode exits 0" 0 "$rc"
assert_not_contains "directory skips dotfiles" "$out" ".hidden"
assert_not_contains "directory skips subdirectories" "$out" "subdir"

expected_order="$(printf 'Applying settings from %s/confdir/01-alpha\nApplying settings from %s/confdir/02-beta.plist\nApplying settings from %s/confdir/03-gamma\nApplying settings from %s/confdir/04-delta-link' \
    "$TMPDIR" "$TMPDIR" "$TMPDIR" "$TMPDIR")"
if [ "$out" = "$expected_order" ]; then
    pass
else
    fail "directory mode lexical ordering mismatch:\ngot:\n$out\nwant:\n$expected_order"
fi

# 23. Symlink to directory
ln -s "$TMPDIR/confdir" "$TMPDIR/confdir_link"
out="$("$DUTI_BIN" "$TMPDIR/confdir_link" 2>&1)"
rc=$?
assert_rc "symlink to directory exits 0" 0 "$rc"

echo "functional CLI tests: $TESTS_RUN run, $TESTS_FAILED failed"
[ "$TESTS_FAILED" -eq 0 ]

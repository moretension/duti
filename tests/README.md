# duti Test Suite

This directory contains regression, functional, and security tests for `duti`.
All local tests are designed to run **without modifying host macOS LaunchServices
preferences or files outside temporary directories**.

## Isolation Safeguards

1. **Fail-closed Seatbelt sandbox (`sandbox.sb`)**: `run_tests.sh` applies macOS
   `sandbox-exec` by default, denying Mach IPC to LaunchServices daemons
   (`com.apple.lsd.*`, `com.apple.coreservices.launchservicesd`) and blocking
   filesystem writes outside `/tmp`, `/private/tmp`, `/private/var/folders`, and
   standard devices. If `sandbox-exec` cannot be applied (for example, when the
   parent shell is already sandboxed):
   - Testing a caller-supplied `DUTI_BIN` **always fails closed** (active
     Seatbelt is mandatory because an external binary does not have write stubs
     compiled in).
   - Passing `--allow-unsandboxed` is permitted **only** when omitting
     `DUTI_BIN`, so `run_tests.sh` builds and runs binaries with compile-time
     LaunchServices write stubs (`ls_stub.h`).
2. **Compile-time LaunchServices write stubs (`ls_stub.h`)**: Every binary
   compiled by `run_tests.sh` (`duti`, `test_unit`, `test_security_unit`) is
   built with `-include tests/ls_stub.h`, replacing
   `LSSetDefaultRoleHandlerForContentType` and `LSSetDefaultHandlerForURLScheme`
   with no-op stubs so host preferences cannot be mutated even if run with
   `--allow-unsandboxed`.

## Test Suites

- **`test_unit.c`** — Baseline C unit tests for `util.c`, `plist.c`, and
  non-mutating paths in `handler.c` (`parseline`, `c2cf`, `cf2c`, `cfurl2path`,
  `read_plist`, `psethandler`, role/UTI/extension validation).
- **`test_functional.sh`** — End-to-end CLI characterization tests covering
  flags (`-V`, `-h`, `-s`, `-d`, `-l`, `-e`, `-x`), stdin/file/plist/directory
  modes, lexical directory ordering, dotfile skipping, and symlink handling.
- **`test_security_unit.c`** — Fork-isolated C security regression unit tests
  (out-of-bounds memory access, CoreFoundation type confusion, embedded NUL in
  `CFStringRef`, NULL pointer dereferences, parser edge cases).
- **`test_security.sh`** — CLI security regression tests (NUL-byte underflow and
  smuggling, binary plist embedded NUL truncation, malformed plist type
  confusion, oversized plist DoS cap, FIFO blocking/TOCTOU, input validation,
  2047-byte CRLF consistency, error propagation, terminal escape sanitization).

## Running Tests

```sh
# Run baseline characterization tests (normal build, Seatbelt enforced)
./tests/run_tests.sh

# Run baseline tests with ASan + fatal UBSan (-fno-sanitize-recover=undefined)
./tests/run_tests.sh --sanitizers --baseline

# Run security regression tests with ASan + fatal UBSan
./tests/run_tests.sh --sanitizers --security

# Run all suites with ASan + fatal UBSan
./tests/run_tests.sh --sanitizers --all

# Test an already-built duti binary under Seatbelt
./tests/run_tests.sh --baseline ./duti
```

# Security Policy

## Supported Versions

Security fixes are applied to the `master` branch and included in subsequent
releases.

| Version | Supported |
| ------- | --------- |
| `master` | Yes |
| Older releases | Best effort (please upgrade) |

## Reporting a Vulnerability

Please **do not** report security vulnerabilities through public GitHub issues.

Instead, report vulnerabilities privately via GitHub's Private Vulnerability
Reporting feature under the repository's **Security** tab ("Report a
vulnerability"). If Private Vulnerability Reporting is unavailable, please
contact the repository maintainers directly.

When reporting an issue, please include:

- A clear description of the vulnerability and its potential impact.
- Minimal reproduction steps or a proof-of-concept input (e.g., crafted `.duti`
  settings file, `.plist` file, or CLI invocation).
- Your macOS version and build configuration (e.g., Homebrew vs. source build).

We aim to acknowledge reports promptly and coordinate a fix before public
disclosure.

## Threat Model & Security Scope

`duti` is a command-line utility that reads settings from `stdin`, plain-text
files, XML/binary `.plist` files, directories, and command-line arguments, and
queries or updates per-user macOS LaunchServices default handler mappings.

Relevant security boundaries include:

- **Untrusted input parsing:** Handling malformed, oversized, binary/NUL-laden,
  or type-confused settings files and `.plist` inputs without memory corruption
  or crashes.
- **Filesystem & TOCTOU safety:** Safely handling symlinks, non-regular files
  (FIFOs, device nodes), and shared directories without blocking or race
  conditions.
- **Terminal & output safety:** Preventing control-character / ANSI escape
  sequence injection or newline spoofing when displaying LaunchServices data
  sourced from third-party application bundles.
- **Supply-chain & build integrity:** Pinned CI dependencies, compiler memory
  hardening, static analysis, and SHA-256 release verification.

Note that `duti` intentionally modifies the invoking user's LaunchServices
default handlers according to the settings explicitly supplied to it; callers
must treat settings files and directories as trusted configuration inputs.

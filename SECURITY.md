# Security Policy

## Reporting a Vulnerability

If you discover a security vulnerability in **VOID**, please report it privately via [GitHub Security Advisories](https://github.com/ShinraBanshouNoRyuushin/Volume-Optimization-and-Inline-Densifier-VOID/security/advisories/new) rather than opening a public issue.

## Security Architecture

- Operates strictly on user-selected local NTFS paths using standard Windows WOF/CompactOS interfaces.
- Zero network telemetry, zero credential collection, and strict symlink/junction loop guards during directory traversal.
- Automated Dependabot security alerts, secret scanning, and push protection are enforced on this repository.

# Contributing to VOID

Thank you for your interest in **Volume Optimization and Inline Densifier (VOID)**!

## Engineering & Quality Gates

1. **Full Issues Audit First:** Review all open and closed GitHub Issues before modifying code so architectural constraints and past regressions are respected.
2. **One Issue Per Entity:** Track each discrete bug, feature, or enhancement in its own GitHub Issue with accurate labels and milestone assignment.
3. **UI/UX & Dual-Icon Standard:** Preserve polished, punchy, interactive UI/UX and dual application icon presence (system tray + window/executable).
4. **Clean-Room Windows VM LBBDSA:** All PRs must pass GitHub Actions CI with `0` compiler warnings, `0` CI annotations, verified video-first + screenshot visual checks, and `0` leaked handles/processes.
5. **Zero Secrets:** Never commit credentials, PATs, or personal system paths.

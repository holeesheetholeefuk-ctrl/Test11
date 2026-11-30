# cool-retro-term for Windows + retroplay

Windows port of cool-retro-term (Qt 6, ConPTY terminal backend) bundled with `retroplay`, a local-album player.

Layout: `app/` (UI + shaders), `qmltermwidget/` (terminal engine, Windows ConPTY in `lib/Pty.*`),
`KDSingleApplication/src/` (single-instance helper), `retroplay/` (Rust player).

Build: push to GitHub, Actions -> "Windows" -> Run workflow, download `cool-retro-term-windows`.
Run: `retro-player.bat "D:\Music"` (or `cool-retro-term.exe` for PowerShell).

# Auto Font Fit

A systemd user service that sets GNOME's text scale to 1.0 while an external monitor is connected and 1.05 otherwise (larger text for the smaller screen). `README.md` covers use and structure; `ante.md` is the Ante spec and follows the code.

## Commands

- Build: `make`. Test: `make -j test`. Install and restart: `make install`. Logs: `journalctl --user -u auto-font-fit`.
- Fedora needs `glib2-devel`.

## Decisions

- C rather than Rust: one small program, and it needs only GLib.
- Event-driven through Mutter's `MonitorsChanged`; no polling.
- The scale is written only when a monitor comes or goes (and at start), so a size set by hand in between survives.
- A change is acted on one second after the first signal, because GNOME emits several per plug event.
- Every failure notifies, retries with backoff (2 to 60 s) and withdraws its notification on success.

## Testing without a monitor

- `tests/test_service.c` runs the real binary on a private bus with a stand-in for GNOME and the keyfile settings backend, so the live setting is not touched.
- Against real Mutter: inside `dbus-run-session`, with scratch `XDG_CONFIG_HOME` and `XDG_RUNTIME_DIR`, run `mutter --headless --wayland --no-x11 --virtual-monitor 1920x1080`. Its virtual monitor counts as external.

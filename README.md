# Auto Font Fit

Makes text slightly larger on a GNOME laptop while an external monitor is connected, and returns it to normal when the monitor is disconnected.

## Features

- Text scale 1.05 with an external monitor, 1.0 without one.
- Starts at login and works in the background.
- A text size chosen by hand is left alone until a monitor is next connected or disconnected, or until the next login.
- If the size cannot be changed, a notification gives the reason. It closes itself once a retry succeeds.

## How it works

A small C program (GLib/GIO) runs as a systemd user service. GNOME's compositor, Mutter, announces display changes on the session bus. On each announcement the program asks Mutter which displays are connected and whether each one is built in, then sets GNOME's `text-scaling-factor`. It does not poll.

- `src/main.c`: the service: signals, retries, notifications, the setting
- `src/displays.c`: decides whether an external monitor is connected
- `packaging/auto-font-fit.service`: the systemd unit
- `tests/`: unit tests, and a test of the whole program on a private session bus

## Requirements

GNOME on a Linux distribution with systemd. On Fedora:

    sudo dnf install gcc make glib2-devel

Then:

    git clone https://github.com/Overhypedcat/auto-font-fit.git
    cd auto-font-fit
    make install

This builds the program, installs it for the current user and starts it. No root access is needed. `make uninstall` removes it and sets the text scale to 1.0. `make -j test` runs the tests.

## Notes

- The two sizes are `SCALE_LAPTOP_ONLY` and `SCALE_WITH_EXTERNAL` at the top of `src/main.c`. Run `make install` again after changing them.
- The text scale applies to all displays, including the laptop's own. GNOME has no per-monitor text scale.
- GNOME's Large Text accessibility option uses the same setting, so connecting or disconnecting a monitor overrides it.
- To see what it has done: `journalctl --user -u auto-font-fit`
- Licensed under the MIT License; see `LICENSE`.

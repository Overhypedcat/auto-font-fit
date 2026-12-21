# Ante spec: auto_font_fit
<!-- ante-format 3 -->

> Written in Ante for the builder. Conventions:
> - Parts form a tree. `in` names the containing part; `-` means top level.
> - `kind` gives the part's category and, in parentheses, what that category means.
> - Other fields are the author's answers. A missing field is unanswered: choose sensibly and state the choice.
> - `tech.<key>: decide` leaves that technical choice to you.
> - Links read `from -> to: what passes between them`.
> - Flow steps run in listed order. A `question` jumps along its branches; an `end` stops. `by` names the part doing the step.
> - Values are single lines; `\n` is a line break. `[Name]` after an id is a reminder of that part's name.
> - `## Style` is the look of the software; `decide` leaves a value to you.
> - `## Screens` sketches each page on a frame of `frame` pixels: shapes at `x,y` with size `WxH`, later ones drawn on top, a shape inside another listed under it. The sketch is a reference: build the page responsive, as each shape's text and `note` say.
> - In a screen, `-> P5` goes to page P5, or opens it if it is a dialog, sheet or pop-up; `=> P7` sends to part P7; `-> close` closes the dialog it is on.

## Overview
Make text slightly larger on a GNOME laptop while an external monitor is connected (text scale 1.05), and put it back to 1.0 when the monitor is disconnected, without the user doing anything.

## Parts
### P1: Laptop user
- kind: user (a person or role who uses or is affected by the software; context only, nothing to build)
- in: -
- does: Plugs an external monitor into the laptop and unplugs it
- wants: Text that is comfortable to read in both situations

### P2: Auto Font Fit
- kind: job (work that runs on its own, on a schedule, a queue or an event, with no user waiting for it)
- in: -
- does: Sets the text scale to 1.05 when an external monitor is connected and to 1.0 when none is
- trigger: Login, and GNOME's signal that the displays changed
- result: The text scale is written once per connect or disconnect; a failure shows a desktop notification that closes itself when a retry succeeds
- tech.runtime: C with GLib/GIO, as a systemd user service

### P3: GNOME desktop
- kind: external (a third-party API or platform the software uses but does not build, such as payments, email, maps, AI or sign-in)
- in: -
- does: Reports the connected displays, stores the text scale and shows notifications
- which: Mutter DisplayConfig, GSettings and desktop notifications, over the session bus
- account: No
- tech.api: D-Bus and GSettings, through GIO

## Links
- L1: P1 [Laptop user] -> P3 [GNOME desktop]: connects or disconnects a monitor
- L2: P3 [GNOME desktop] -> P2 [Auto Font Fit]: signals that the displays changed
- L3: P2 [Auto Font Fit] -> P3 [GNOME desktop]: reads the displays, sets the text scale, shows errors

## Flows
### F1: A monitor is connected or disconnected
- S1 step by P3 [GNOME desktop]: Signals that the displays changed
- S2 step by P2 [Auto Font Fit]: Waits one second for the displays to settle and reads which are connected
- S3 question by P2 [Auto Font Fit]: Could the displays be read?
  - "yes" -> S4
  - "no" -> S8
- S4 question by P2 [Auto Font Fit]: Has an external monitor come or gone since the last change?
  - "yes" -> S5
  - "no" -> S7
- S5 step by P2 [Auto Font Fit]: Sets the text scale to 1.05 with an external monitor or 1.0 without
- S6 question by P2 [Auto Font Fit]: Was the new text scale kept?
  - "yes" -> S7
  - "no" -> S8
- S7 end by P2 [Auto Font Fit]: The text scale is right, and any error notification is closed
- S8 step by P2 [Auto Font Fit]: Shows a notification with the reason and retries after 2 seconds, doubling up to 60
- S9 end by P2 [Auto Font Fit]: The retry starts again from reading the displays

<!-- ante-layout {"P1":[0,0],"P2":[920,0],"P3":[460,0]} -->

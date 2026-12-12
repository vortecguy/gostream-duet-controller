# User guide

This guide is for the person running the show. It covers what's on the screen and how to use it.
To set the controller up for the first time, see the Wi-Fi setup section of the [README](../README.md#wi-fi-setup-from-your-phone).

## The main screen

```
┌──────────────────────────────────────────────────────────┐
│ ● GoStream Duet                       PGM IN 1  PVW IN 2 │  ← top bar
├─────────────┬─────────────┬─────────────┬────────────────┤
│     IN      │     IN      │     IN      │     IN         │
│      1      │      2      │      3      │      4         │  ← input buttons
│   PROGRAM   │   PREVIEW   │             │                │
├─────────────┴─────────────┴─────────────┴────────────────┤
│                         AUTO                             │  ← transition button
│                PREVIEW IN 2  >  PROGRAM                  │
└──────────────────────────────────────────────────────────┘
```

| What you see | Meaning |
|---|---|
| **Red** input button, "PROGRAM" | That input is on air |
| **Green** input button, "PREVIEW" | That input is next. AUTO will take it to air |
| Grey input button | Not on program or preview |
| **Amber** AUTO button | Ready. Tap it to run the transition |
| **AUTO blinking**, with a countdown and progress bar | A transition is running. The countdown uses the auto transition rate set on the GoStream for the current style (MIX, DIP or WIPE). Taps are ignored until it finishes |
| Dark, greyed-out buttons | Not connected. Look at the dot in the top bar |

### Everyday use

1. Tap an input button to put that input on **preview**. It turns green.
2. Tap **AUTO**. The switcher runs its auto transition (the type and length set on the GoStream). Preview goes to program, and the buttons update when it finishes.

The screen always shows what the switcher is doing. If someone cuts on the GoStream's own panel or in GoStream Studio, the buttons change to match within about a second.

### The status dot

| Dot | Meaning |
|---|---|
| Green | Connected. Buttons work |
| Amber | On Wi-Fi but can't reach the GoStream, or in setup mode |
| Red | Not on Wi-Fi |

## Controller info screen

**Hold "GoStream Duet" in the top bar for 3 seconds.** The info screen shows:

- **Settings page URL.** Type it into a browser on any phone or computer on the same Wi-Fi to change the GoStream IP and the camera tally IPs.
- **Controller IP**, **Wi-Fi** network name and **GoStream** connection status.
- **WI-FI SETUP HOTSPOT** turns on the setup hotspot so you can pick a different Wi-Fi.
- **BACK** returns to the main screen. The info screen also closes by itself after 60 seconds.

## Setup screen (hotspot)

The setup screen appears when:

- the controller has never been set up,
- you tap **WI-FI SETUP HOTSPOT**, or
- the saved Wi-Fi has been gone for 3 minutes.

It shows the hotspot's name (**GoStream-Setup-XXXX**) and its address (**http://10.10.10.1**). Join the hotspot on your phone. The setup page usually opens by itself.

When the setup screen opened on its own because Wi-Fi was lost, you don't have to do anything. The controller keeps trying the saved Wi-Fi every 30 seconds and goes back to the main screen once it reconnects.
When you opened it yourself, tap **EXIT** to close it without changing anything.

## Camera tally lights

When camera IPs are filled in on the settings page, the camera on **program** turns its tally lamp on and the others turn theirs off.
AVer cameras have one tally lamp each, so there's no separate preview colour on the camera.
USB-only cameras (such as the CAM520) can't be controlled. Leave their input blank.

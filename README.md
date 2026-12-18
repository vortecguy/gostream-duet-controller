# GoStream Duet touch controller

Firmware for the **Freenove ESP32-S3 3.5" IPS touch display (FNK0104N, 320×480)**.
It turns the screen into a simple controller for an **OSEE GoStream Duet**:

- Tap one of **4 input buttons** to put that input on **preview**. Preview shows green and program shows red.
- Tap the big **AUTO** button to run the switcher's auto transition.
- Program and preview stay correct when someone uses the switcher's own panel or GoStream Studio, because the switcher pushes its state changes to the controller.

## Documentation

| Guide | For |
|---|---|
| [User guide](docs/USER_GUIDE.md) | Operators: the screen, colours, everyday use |
| [Hardware](docs/HARDWARE.md) | The board, pins, power, mounting and PoE options |
| [Protocol notes](docs/PROTOCOL.md) | Developers: GoStream TCP, AVer VISCA tally, touch controller |
| [Troubleshooting](docs/TROUBLESHOOTING.md) | When something doesn't connect or respond |
| [Flyer](docs/flyer/flyer.pdf) ([PNG](docs/flyer/flyer.png), [HTML source](docs/flyer/flyer.html)) | A one-page Letter handout |

## Flashing

1. Install [PlatformIO](https://platformio.org/) (VS Code extension or CLI).
2. Plug the board in with USB-C and run `pio run -t upload`. Use `pio device monitor` to see logs.
   If the upload doesn't start, hold **BOOT**, tap **RESET**, release **BOOT**, then upload again.

You don't need to put Wi-Fi details in the code. Setup happens on the device.

## Updating the firmware

Once a board runs 0.2.0 or later, update it over Wi-Fi: open the controller's settings page
(`http://<controller-ip>/`) and click **Update firmware** at the bottom, or go straight to `/update`.

- **Download and install** appears when a newer release is out. The page fetches it from the
  project site, checks its size and SHA-256, and installs it. The browser needs internet access.
- Or download `gostream-controller-<version>-update.bin` from
  [Releases](https://github.com/vortecguy/gostream-duet-controller/releases) and upload it on the page.

The page and the controller both refuse the wrong file: another chip, the complete USB image, or
another project's firmware. Settings are kept. For a new board, or one on firmware older than 0.2.0, flash
`gostream-controller-<version>.bin` once over USB at address 0x0 (or use `pio run -t upload`).

Making a release: bump `GSCTL_VERSION` in `platformio.ini`, run `tools/make-release.sh`, commit
`docs/firmware/`, push, and publish `release/<version>/*` with `gh release create`.

## Wi-Fi setup (from your phone)

1. When nothing is saved yet, the screen shows **Wi-Fi setup** and the board broadcasts an open
   hotspot called **GoStream-Setup-XXXX**.
2. Join that hotspot on your phone. The setup page should open by itself. If it doesn't, browse to **http://10.10.10.1**.
3. Pick your Wi-Fi (2.4 GHz only), enter its password and the **GoStream's IP address**, then tap **Save and connect**.
4. The board joins your Wi-Fi, the hotspot turns off, and the switcher screen appears.

Settings are kept in flash, so they survive power cycles and firmware updates.

### Automatic fallback

| Situation | What happens |
|---|---|
| Saved Wi-Fi not reachable | Retries every 15 s; the top bar counts down "setup in m:ss" |
| Still no Wi-Fi after **3 minutes** | Setup hotspot turns on |
| While the hotspot is on | Keeps retrying the saved Wi-Fi every 30 s, paused while a phone is on the hotspot so setup isn't interrupted |
| Saved Wi-Fi comes back | Connects, hotspot turns off, back to the switcher screen |

### Changing settings later

**Hold the top bar ("GoStream Duet") for 3 seconds** to open the **Controller info** screen. It shows:

- the settings page URL (`http://<controller IP>`). Open it on any phone or computer on the same Wi-Fi to change the GoStream IP or the camera tally IPs.
- the controller's IP, the Wi-Fi it's on and whether the GoStream is connected.
- **WI-FI SETUP HOTSPOT**, which turns the setup hotspot on (for example, to move the controller to a different Wi-Fi), and **BACK**.

Tap **EXIT** on the setup screen to leave without changing anything. The info screen closes by itself after 60 seconds.

`include/secrets.h` (copied from `secrets.example.h`) is optional. It only pre-fills the settings on a board that has never been set up.

## Camera tally lights (AVer)

Open the settings page: hold the top bar for 3 s to see its URL. Under **Camera tally lights**, enter
the IP of the AVer camera on each GoStream input. The camera on **program** gets its tally lamp on,
and the others are turned off. Commands go out when program changes and are resent every 5 s.

- Protocol: VISCA over IP, UDP 52381. Lamp on `81 01 7E 01 0A 00 02 FF`, off `81 01 7E 01 0A 00 03 FF`
  (from the open-source `companion-module-aver-ptz`).
- AVer cameras have a single tally lamp, so there's no separate preview colour.
- Supported: network AVer PTZ/tracking cameras (PTZ310/330, TR311/313/320/333/530 families).
  USB-only cameras such as the CAM520 have no network control, so leave their input blank.

## Status bar

| Dot | Meaning |
|---|---|
| Red | Not on Wi-Fi yet |
| Amber | On Wi-Fi, trying to reach the switcher at its IP on port 19010 (or in setup mode) |
| Green | Connected; buttons are live |

The input and AUTO buttons are greyed out and ignore taps until the dot is green.

## How it works

| Part | File |
|---|---|
| ST77922 QSPI panel driver. The init sequence comes from Freenove's repo; the screen is drawn sideways in software. | `lib/ST77922/ST77922.cpp` |
| Touch controller (I²C 0x55, in the panel) | `lib/ST77922/ST77922Touch.cpp` |
| GoStream TCP protocol (port 19010) | `lib/GoStream/GoStream.cpp` |
| AVer tally over VISCA-IP (UDP 52381) | `lib/AverTally/AverTally.cpp` |
| Wi-Fi, saved settings, setup hotspot + page | `src/net.cpp` |
| UI layout + touch handling | `src/main.cpp` |

The protocol comes from the open-source Bitfocus Companion module
`companion-module-osee-gostream`. Each packet is `EB A6 00 <len LE16> <JSON> <CRC16-Modbus LE16>`,
and the JSON looks like `{"id":"pvwIndex","type":"set","value":[2]}` or `{"id":"autoTransition","type":"set"}`.

**Input numbering:** newer GoStream firmware reports its source IDs (`inputList`, normally `1,2,3,4`),
and the controller uses them automatically. Older firmware uses `0..3`, which is the fallback.
If button 1 selects black (or the wrong camera), update the switcher's firmware.
If you can't update it, change the default `inputIds_` in `lib/GoStream/GoStream.h`.

## License

MIT. See [LICENSE](LICENSE). Not affiliated with OSEE, AVer or Freenove.

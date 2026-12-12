# Protocol notes

These are the protocols the firmware speaks, with the sources they came from. None of them come from an official SDK.

## OSEE GoStream (TCP 19010)

Source: the open-source Bitfocus Companion module `companion-module-osee-gostream`.
Implemented in [`lib/GoStream/GoStream.cpp`](../lib/GoStream/GoStream.cpp).

### Framing

```
EB A6 00 <length: u16 LE> <JSON, UTF-8> <CRC16-Modbus: u16 LE>
```

- `length` = JSON byte count + 2 (it includes the CRC).
- The CRC is CRC-16/Modbus (poly `0xA001` reflected, init `0xFFFF`) over everything before it, header included.

### Messages

```json
{"id":"pvwIndex","type":"set","value":[2]}
{"id":"autoTransition","type":"set"}
{"id":"pgmIndex","type":"get"}
```

`type` is `get`, `set`, or `pus` (a state push from the switcher).

| id | Used for |
|---|---|
| `pgmIndex` | Program source (read and push) |
| `pvwIndex` | Preview source (set and push) |
| `autoTransition` | Run the auto transition |
| `transitionStatus` | Whether a transition is running. Polled every 250 ms during one |
| `transitionStyle` | Current style: `"Mix"`, `"Dip"` or `"Wipe"` |
| `transitionMixRate` / `transitionDipRate` / `transitionWipeRate` | Auto transition length in seconds for each style. Polled every 5 s and used to time the AUTO button's blink and countdown |
| `inputList` | Source IDs. Newer firmware reports `1..4`. Older firmware doesn't answer, so the default is `0..3` |

### Older firmware (before 2.3.0)

On connect, the controller sends `version` (for example `["2.2.0"]`). Firmware older than 2.3.0 uses different names, and the controller switches to them automatically.
Tested on a GoStream Duet running 2.2.0:

| Newer firmware | 2.2.0 | Notes |
|---|---|---|
| `transitionStatus` | `autoTransition` (get / push) | `1` = running, `0` = idle, `2` = PGM and PVW are the same source |
| `transitionStyle` | `transitionIndex` | `0` mix, `1` dip, `2` wipe |
| `transitionMixRate` etc. | `transitionRate` with value `[style]` | Answers `[style, seconds]` |
| `inputList` | not supported | Inputs are numbered `0..3` |

Unknown ids are answered with `{"id":"parse_error","type":"err","value":["PARSE_ERROR_NOT_FOND_ID"]}`.

On 2.2.0, the switcher sometimes takes about 2 s to start a transition after AUTO. The controller keeps waiting for 1.5 s, and it also picks up a transition that starts later.

### Connection behaviour

- The connect is non-blocking, so the UI never freezes while the switcher is unreachable.
- State is polled every 1 s as a backup to pushes. With no data for 5 s, the controller reconnects.
- A transition that never reports finished is cleared 3 s after its expected end (10 s if the rate is unknown).

## AVer tally (VISCA over IP, UDP 52381)

Source: the open-source `companion-module-aver-ptz`.
Implemented in [`lib/AverTally/AverTally.cpp`](../lib/AverTally/AverTally.cpp).

```
01 00 00 08 <sequence: u32 BE>  81 01 7E 01 0A 00 <02 on | 03 off> FF
```

- Sent whenever program changes, and resent every 5 s so cameras that reboot catch up.
- One packet per unique camera IP. A camera whose IP is removed in settings gets one "off" packet.

## Touch controller (Sitronix ST77922 TDDI, I²C 0x55)

Implemented in [`lib/ST77922/ST77922Touch.cpp`](../lib/ST77922/ST77922Touch.cpp). Registers are 16-bit, big-endian.

| Register | Meaning |
|---|---|
| `0x0001` | Status |
| `0x0009` | Max touch points (5 on this panel) |
| `0x0010` | Touch info. Bit `0x08` = "with coordinates" |
| `0x0014` + 7·n | Point *n*: X hi (bit 7 = valid), X lo, Y hi, Y lo, … |

**Gotcha:** when the "with coordinates" bit is set, the host **must read through the last byte of the last supported point** (`0x0010`–`0x0036` for 5 points).
If it doesn't, the controller never releases the report. Every later read returns the same stale touch, and the screen appears to stop responding after the first tap.

## Display (ST77922 over QSPI)

Implemented in [`lib/ST77922/ST77922.cpp`](../lib/ST77922/ST77922.cpp). The init table comes from Freenove's sample code.
Pixel data uses command `0x32` with address `0x003C00` and big-endian RGB565.
The panel is portrait (320×480). The firmware draws a 480×320 landscape frame off-screen and rotates it in software while sending it.

# Troubleshooting

## Dot stays amber ("NOT CONNECTED TO SWITCHER")

The controller is on Wi-Fi but can't reach the GoStream.

1. Hold the top bar for 3 seconds and check the **GoStream** IP on the info screen.
2. Check the switcher's real IP in its network menu or in GoStream Studio. Give the switcher a **static IP** so it doesn't change.
3. From a computer on the same network, run `ping <switcher IP>`. If that fails, the problem is the network, not the controller.
4. The controller and switcher must be on the same network, or the network must route between them on TCP port **19010**.
5. If the GoStream's network menu shows an address starting with **169.254**, it didn't get an address from the network. Its cable isn't reaching the network. Reseat the cable at both ends (at JP2, reseating it at the switch fixed this), or try a switch port you know works.
6. From a computer on the same network, `nc -z <switcher IP> 19010` should say "succeeded".

## Dot stays red / the setup hotspot keeps appearing

- The Wi-Fi must be **2.4 GHz**. The ESP32 can't see 5 GHz networks.
- Re-enter the Wi-Fi password on the setup page. Passwords are case-sensitive.
- Networks with a login page (hotel or guest Wi-Fi) won't work.

## The setup page doesn't open on my phone

Browse to **http://10.10.10.1** while joined to the GoStream-Setup hotspot.
Some phones drop a hotspot that has no internet. When asked, choose "Stay connected" or "Use without internet".

## Button 1 selects the wrong source (or black)

Older GoStream firmware numbers its inputs `0..3`, and newer firmware uses `1..4`. The controller detects this automatically.
If it still picks the wrong source, update the GoStream firmware.
If you can't update it, change the default `inputIds_` in [`lib/GoStream/GoStream.h`](../lib/GoStream/GoStream.h).

## Taps don't register

- Make sure the board is the **FNK0104N** (ST77922 panel), not the ST7796 version.
- Watch the serial log (`pio device monitor`). At boot it should print `[touch] ready, 5 touch points`. If it doesn't, the touch chip didn't answer. Unplug and replug the USB cable.

## Camera tally lamp doesn't light

- Check the camera's IP on the settings page, under the right input number.
- Make sure the camera's own tally lamp is enabled in its menu or web page.
- The camera must accept VISCA over IP on UDP **52381**. Some models need it switched on in the camera's network settings.

## Upload fails

Close any serial monitor that's using the port. If it still fails, hold **BOOT**, tap **RESET**, release **BOOT**, then upload again.

# JJ's desk buddy

A little face for the desk, on a two-USB 2.8" Cheap Yellow Display (ESP32-2432S028).

## For JJ

1. Plug it in.
2. Scan the code on its screen with your phone, then pick your Wi-Fi. (Or tap **Skip for now**.)

That's all. Then:

| Do this | It does this |
|---|---|
| Tap it | Smiles. Five quick taps make it dizzy |
| Stroke it side to side | Giggles |
| Swipe | Face, clock and weather, focus timer |
| Press and hold | Goes to sleep. Tap to wake it |
| Pick it up or shake it | Giggles or gets dizzy (needs the motion sensor) |

To send a note, open the address shown on the clock page from a phone on the same Wi-Fi.
Name, city, bedtime and sound are under **Settings** there. New Wi-Fi? Swipe to the clock and tap it.

**Notes from anywhere:** on that page open **Send notes from anywhere** and save the private link on your phone.
The link works away from home, with no account or app. A note arrives within a minute or so. If it arrives at night, it waits until morning.

**Keep it as an app:** on that page, use the browser's *Add to Home Screen*. Opening it as
`http://buddy.local` first is best, because the number address can change. It works at home, on the same Wi-Fi.

## Loading the software

**Easiest:** plug the board into a computer, open Espressif's [web flasher](https://espressif.github.io/esptool-js/)
in Chrome or Edge, connect at 460800, and program `ready-to-load/desk-buddy.bin` at address `0x0`.
If it won't connect, hold the board's BOOT button while connecting.

**To change things:** open this folder in VS Code with PlatformIO, edit `src/config.h`, and press Upload.

**Later updates need no computer:** save `ready-to-load/desk-buddy-update.bin` on your phone. In the app choose
**Settings > Change Wi-Fi or update**, scan the code on the buddy, then open **Update the software** and pick the file.
Settings are kept.
If the pop-up page can't pick files, open `http://192.168.4.1` in the phone's normal browser.

Test it before closing the case. If the picture is upside down, set `SCREEN_ROTATION` to 3 in `src/config.h`.

## Optional extras

Unplug the USB first. Match the names printed on the board, not wire colours.

| Part | Plugs into | Wiring |
|---|---|---|
| Thin 28 mm speaker, 8 ohm | SPEAK, 2-pin 1.25 mm | Either way round |
| GY-521 (MPU6050) motion sensor | CN1, 4-pin 1.25 mm | 3.3V to VCC, GND to GND, IO27 to SDA, IO22 to SCL |

The buddy finds the sensor by itself at power-up, and works without either part.

## Good to know

- Anyone on the same Wi-Fi can send notes and change the settings. Settings can't be reached from outside the home.
- Anyone with the private link can send notes and read recent ones. They pass through the free service ntfy.sh, which could
  read them, so treat them like postcards. **Make a new link** stops the old one, and Settings can turn this off.
- The Wi-Fi password is stored on the board. Before passing the board on, erase it with the web flasher.
- Weather comes from open-meteo.com, which receives the city name and location. No account is needed.
- Notes show plain letters only: emoji and accents are left out.

## Checking changes on a computer

`sim/run.sh PATH_TO_LovyanGFX` runs the real face, touch and timer code, checks it, and saves a picture of every screen.

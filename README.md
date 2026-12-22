# MontanaTime

A 24-hour almanac clock for the Waveshare **ESP32-P4-WIFI6-Touch-LCD-3.4C**
(800 x 800 round MIPI-DSI touch panel, ESP32-C6 for Wi-Fi 6, ES8311 audio).

![Face preview](sim/face.png)

## What it does

- Time from NTP, shown as large `HH:MM` in the centre.
- 24-hour dial: noon at the top, midnight (24) at the bottom. Large numerals at 6, 12, 18
  and 24, a mark across both arcs at every other hour. A red marker shows where "now" is on the dial.
- A blinking white segment (1 Hz, black stroke either side) steps around the rim once a
  minute to mark the current second.
- On the outside edge, a sun arc coloured by the sun's altitude (twilight gradients either
  side of yellow daylight), with a grey moon arc directly inside it that fades in at
  moonrise and out at moonset. Both are calculated on the device from latitude and
  longitude.
- A yellow triangle marks local solar noon. A moon phase icon, name and illuminated
  percentage sit on the bottom line, below the temperature and alarm.
- The backlight follows the sun: full brightness by day, dim (10 %) after civil twilight,
  fading between the two as the sun passes through 6 degrees either side of the horizon.
  A touch brings it to full for 10 seconds; a ringing alarm ramps it to full.
- Weather icon and temperature every 3 hours around the dial, from Open-Meteo. The slots
  sit on the half hours (1:30, 4:30, 7:30 ...) so they clear the large time digits.
- Alarm, set from the face: hold a finger on the rim for most of a second and the alarm is
  set to that time of day, to the nearest half hour. A green tab on the rim marks it. Hold
  on the bell line under the time to switch it off (or back on). Tapping the time opens an
  editor for exact minutes.
- When the alarm rings an MP3 plays over and over. Touching the screen snoozes it for 9
  minutes, as many times as you like; touching with three fingers stops it.

- Setup with a USB keyboard: plug one into the Type-A port and a text screen asks for the
  Wi-Fi name, Wi-Fi password and a US zip code. Latitude, longitude and time zone are looked
  up from the zip.

The dial is a rolling **next 24 hours**: anything clockwise of the red marker is ahead of
you, and the spot just behind the marker is about 24 hours away. An arc end with a round
cap is a real rise or set.

## Status

| Part | Checked how |
| --- | --- |
| Sun / moon math (`main/almanac.c`) | Host unit test, `test/almanac_test.c`: passes |
| Backlight levels and ramps (`main/brightness.c`) | Host unit test, `test/brightness_test.c`: passes |
| Clock face (`main/face.c`) | Built against LVGL 9.5.0 on a PC and rendered: `sim/face.png` |
| Keyboard decoding, time zone table, zip lookup parsing (`main/kbd_decode.c`, `main/geo.c`) | Host unit test, `test/setup_test.c`: passes |
| Setup screen (`main/setup_ui.c`) | Built against LVGL 9.5.0 on a PC and rendered: `sim/setup.png` |
| Rim touch to alarm time (`main/rim.c`) | Host unit test, `test/rim_test.c`: passes |
| Alarm screens, snooze and three-finger stop (`main/alarm.c`) | Compiles in the firmware build only |
| Whole firmware | Compiles and links with ESP-IDF v5.5.5 (no warnings in the app code) |
| Anything on the real board | **Not tested** |

## Build and flash

Needs ESP-IDF **v5.5.x** (the board's BSP requires 5.5 or newer). On this PC ESP-IDF v5.5.5 is
in `C:\esp\esp-idf-v5.5.5`; load it into a PowerShell window first:

```powershell
. C:\esp\esp-idf-v5.5.5\export.ps1
```

Then, in this folder:

```powershell
idf.py set-target esp32p4
```

```powershell
idf.py menuconfig
```

`menuconfig` is optional: everything under **MontanaTime** there is only a first-boot default,
and Wi-Fi and location are normally entered on the device (see Setup below). Then, with the
board on the **USB TO UART** Type-C port:

```powershell
idf.py -p COM5 flash monitor
```

The defaults target ESP32-P4 silicon revision 3.x. If the boot log reports a revision 1.x
chip, rebuild with the override file:

```powershell
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rev1_3" fullclean build
```

## Setup

![Setup screen preview](sim/setup.png)

Plug a USB keyboard into the **USB-OTG** Type-A port. The setup screen opens by itself.

- Type the Wi-Fi name, Wi-Fi password and a 5-digit US zip code. Enter, Tab or the down arrow
  moves to the next field; Shift+Tab or the up arrow moves back.
- Enter on the zip code saves: the clock joins the network, looks the zip up with Open-Meteo's
  geocoding service, stores latitude, longitude and time zone, and returns to the clock face.
  It stays on the setup screen only if something fails (wrong password, zip not found).
- Esc, or unplugging the keyboard, leaves without saving. While the keyboard stays plugged
  in, any key opens setup again.

The password is shown as typed. US keyboard layout. The keyboard must offer the standard
"boot" keyboard interface, which ordinary wired keyboards and most wireless receivers do.
Temperatures are Fahrenheit unless changed in `menuconfig`.

## Alarm sound

Files in `spiffs/` are flashed to the device as `/spiffs/...`. The default is
`/spiffs/alarm.mp3` (a short chime, repeated while the alarm rings). Replace that file with
your own MP3, or add another MP3 or WAV and point **MontanaTime > Alarm sound file** at it.
`alarm_set.wav` and `alarm_off.wav` are the confirmation sounds for setting the alarm on the
face. Unanswered, the alarm gives up after ten minutes. A speaker (8 ohm, 2 W) goes on the SPK header.

## PC tools

Sun and moon test:

```powershell
gcc -O2 -I main test/almanac_test.c main/almanac.c -lm -o test/almanac_test.exe; ./test/almanac_test.exe
```

Backlight test:

```powershell
gcc -O2 -DMT_HOST_TEST -I main test/brightness_test.c main/brightness.c main/almanac.c -lm -o test/brightness_test.exe; ./test/brightness_test.exe
```

Rim touch test:

```powershell
gcc -O2 -I main test/rim_test.c main/rim.c -lm -o test/rim_test.exe; ./test/rim_test.exe
```

Setup logic test (cJSON comes from ESP-IDF):

```powershell
$j = "C:/esp/esp-idf-v5.5.5/components/json/cJSON"; gcc -O2 -DMT_HOST_TEST -I main -I $j test/setup_test.c main/kbd_decode.c main/geo.c $j/cJSON.c -lm -o test/setup_test.exe; ./test/setup_test.exe
```

Screen previews (writes `sim/face.png` with made-up weather, and `sim/setup.png`): see the top
of `sim/build_sim.py`.

## Case

A 3D-printable back case in the style of a pocket watch, modelled in FreeCAD. It is a first
pass and has not been printed.

| Case with the clock face | Back |
|---|---|
| ![Case with face](case/render_face.png) | ![Back of the case](case/render_back.png) |

- `case/case.py` builds the model: open FreeCAD and run it as a macro. Every dimension is a
  named number at the top of the file; change one and run it again.
- `case/montanatime_case.FCStd` is the built model.
- Two printed parts, glued and located by two 4 mm pins: the **shell** prints back-down with
  the opening up, the **base** prints on its desk face. Neither should need supports.
- The display snaps in from the front under a thin lip and leans back 15 degrees. The board
  sits with its USB-C sockets down; a right-angle plug runs through the base and out the
  back. The USB-A keyboard port has an opening on the left side.
- A pocket under the base takes 1 in x 2 in steel flat bar, up to 3/4 in thick, as ballast.
- Board position, screw positions and the screw thread were read off Waveshare's dimension
  drawing and must be measured on a real board before printing.

## Hardware notes

Taken from Waveshare's schematic and BSP (`waveshare/esp32_p4_wifi6_touch_lcd_xc` 3.0.1):

- **USB-OTG Type-A**: the ESP32-P4's USB 2.0 High-Speed port. 5 V is fed to the socket
  through a DIO7003 power switch, and the BSP provides `bsp_usb_host_start()`, so it can
  host a keyboard or mouse. It is one port: a keyboard and mouse together need a combined
  wireless dongle or a hub.
- **Type-C "USB TO UART"**: CH343 serial bridge, used for flashing and logs.
- Touch is a GT9271 polled over I2C (SDA 7, SCL 8); audio is I2S on GPIO 9-13 with the
  amplifier enable on GPIO 53; the ESP32-C6 hangs off SDIO on GPIO 14-19.

## Not done yet

- Setup for anything beyond Wi-Fi and zip code (units, brightness levels, alarm sound).
- Zip codes outside the US, and manual latitude / longitude entry.
- Alarm sounds from the microSD card.

## Credits

The clock digits are rendered from Montserrat Bold (SIL Open Font License), stretched 20% taller and converted with
`lv_font_conv`. The setup screen uses Cascadia Mono (SIL Open Font License). Weather and zip
code data come from Open-Meteo.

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
- Weather icon and temperature every 3 hours around the dial, from Open-Meteo. The slots
  sit on the half hours (1:30, 4:30, 7:30 ...) so they clear the large time digits.
- Alarm: tap the time to set it. At the alarm time a WAV or MP3 plays in a loop with
  Snooze and Stop buttons on the touchscreen.

The dial is a rolling **next 24 hours**: anything clockwise of the red marker is ahead of
you, and the spot just behind the marker is about 24 hours away. An arc end with a round
cap is a real rise or set.

## Status

| Part | Checked how |
| --- | --- |
| Sun / moon math (`main/almanac.c`) | Host unit test, `test/almanac_test.c`: passes |
| Clock face (`main/face.c`) | Built against LVGL 9.5.0 on a PC and rendered: `sim/face.png` |
| Alarm screens (`main/alarm.c`) | Syntax-checked against LVGL 9.5.0 with stubbed board headers |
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

Under **MontanaTime** set the Wi-Fi SSID and password, latitude, longitude and time zone.
Then, with the board on the **USB TO UART** Type-C port:

```powershell
idf.py -p COM5 flash monitor
```

The defaults target ESP32-P4 silicon revision 3.x. If the boot log reports a revision 1.x
chip, rebuild with the override file:

```powershell
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.rev1_3" fullclean build
```

## Alarm sound

Files in `spiffs/` are flashed to the device as `/spiffs/...`. The default is
`/spiffs/alarm.wav` (a short chime). Drop in your own WAV or MP3 and point
**MontanaTime > Alarm sound file** at it. A speaker (8 ohm, 2 W) goes on the SPK header.

## PC tools

Sun and moon test:

```powershell
gcc -O2 -I main test/almanac_test.c main/almanac.c -lm -o test/almanac_test.exe; ./test/almanac_test.exe
```

Face preview (writes `sim/face.png`, weather is made up): see the top of `sim/build_sim.py`.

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

- On-device configuration (Wi-Fi, location, time zone): currently set in `menuconfig`.
- USB keyboard / mouse input.
- Alarm sounds from the microSD card.

## Credits

The clock digits are rendered from Montserrat Bold (SIL Open Font License), stretched 20% taller and converted with
`lv_font_conv`. Weather data comes from Open-Meteo.

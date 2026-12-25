



[README.md](https://github.com/user-attachments/files/35590792/README.md)
# SimDash
A $25 DIY digital gauge cluster for sim racing. An ESP32 and a 2.8" touchscreen that shows live speed, gear, RPM, shift lights, lap times and more from SimHub. Built for the Moza R5, works with any wheelbase.
# SimDash

**A $25 DIY digital gauge cluster for sim racing.** An ESP32 and a 2.8" touchscreen that shows live speed, gear, RPM, shift lights, lap times and more from SimHub. Built for the Moza R5, works with any wheelbase.

![SimDash v1 on a Moza R5]([IMG_0849.mov](https://github.com/user-attachments/assets/2d7be85e-62ad-4eca-8b49-0be51823f4f3))
<!-- Replace with a real photo or GIF of the dash reacting in game -->

> **Status: v1 (working, ugly, done).** Live data from Assetto Corsa via SimHub. Updates land in [CHANGELOG.md](CHANGELOG.md).

---

## Two ways to get one

| | **Build it yourself** | **Buy a ready-built unit** |
|---|---|---|
| Cost | About $25 in parts | **$50 shipped (US)** |
| You need | Soldering iron or jumper wires, a 3D printer for the mount, 1 to 2 hours | A USB port and SimHub |
| Firmware | Flash it yourself (guide below) | Pre-flashed, plug and play |
| Support | GitHub Issues | Direct support from me |

**To order:** DM me at `@amirlahlouu | Email: amirlahlouu@gmail.com`.

Everything you need to build your own is in this repo, free. Buying one just saves you the time.

---

## Features (v1)

### Race page
- 12-segment shift light bar: green, yellow, red, then flashing blue at redline
- Big gear indicator: flashes red at redline, turns blue with "PIT" when the pit limiter is on
- Speed (km/h or mph) and live RPM
- Live delta to session best: green when faster, red when slower
- Position, lap number, current lap time
- Last lap and best lap
- Throttle and brake bars
- Fuel, TC level, ABS level, water temp

### Minimal page
- Huge gear, speed and delta. Nothing else.

### Other
- **Tap the screen** to switch pages
- **Demo mode:** tap the waiting screen to run fake data and check the layout with no game running
- Waiting screen when no data comes in for 2 seconds
- Runs at about 30 fps using a full-screen sprite (no flicker)
- Optional physical shift LEDs (3 LEDs on spare pins)

---

## How it works

```
Assetto Corsa  -->  SimHub  -->  USB serial (115200 baud)  -->  ESP32  -->  2.8" TFT
                 (reads game)   (Custom Serial Device +        (parses +
                                 JavaScript message)            draws HUD)
```

- **SimHub** reads telemetry from the game.
- A small **JavaScript message** in SimHub packs the data into one line and sends it 30 to 60 times a second.
- The **ESP32** parses that line and draws the HUD.
- **Moza Pit House** keeps running for force feedback. It does not provide telemetry to other hardware, which is why this uses SimHub.

Any game SimHub supports should work. v1 is tested on **Assetto Corsa**.

---

## Parts list (BOM)

| Part | Qty | Approx. cost | Notes |
|---|---|---|---|
| ESP32 DevKit V1 (ESP32-WROOM-32) | 1 | $8 to $10 | Classic ESP32. **Not** S3 or C3, the pins are set for the classic chip |
| 2.8" SPI TFT, ILI9341, 240x320, with XPT2046 touch | 1 | $10 to $15 | Bare module with pin headers |
| Female-to-female Dupont jumper wires, 10 cm | 13 | $5 | Keep them short |
| USB data cable (micro-USB or USB-C to match the DevKit) | 1 | $3 to $5 | Must be a **data** cable, not charge-only |
| 3D printed mount | 1 | Filament | See [`hardware/`](hardware/) |
| M3 screws + rubber/TPU washers | a few | $3 | Damping for force feedback vibration |

**Optional shift LEDs:** 3 LEDs (green, red, blue) + 3x 220 ohm resistors.

> **Got an all-in-one "Cheap Yellow Display" (JC2432S028 / ESP32-2432S028) instead?** That board has the ESP32 built in and needs no wiring. The firmware works on it too. Just plug in USB and flash.

---

## Wiring

### Screen to ESP32

| Screen pin | ESP32 pin | Notes |
|---|---|---|
| VCC | 3V3 | |
| GND | GND | |
| CS | D15 | |
| RESET | 3V3 | Holds the screen out of reset |
| DC / RS | D2 | |
| SDI (MOSI) | D13 | |
| SCK | D14 | |
| LED | D21 | Backlight, allows brightness control |
| SDO (MISO) | **Leave unconnected** | GPIO12 is a boot pin and can block uploads |

### Touch to ESP32

| Screen pin | ESP32 pin | Notes |
|---|---|---|
| T_CLK | D25 | |
| T_CS | D33 | |
| T_DIN | D32 | |
| T_DO | VN | GPIO39 |
| T_IRQ | VP | GPIO36 |

### Optional shift LEDs (active low)

`3V3 -> 220 ohm resistor -> LED -> pin`

| LED | ESP32 pin |
|---|---|
| Green | D16 |
| Red | D4 |
| Blue | D17 |

Set `USE_SHIFT_LEDS true` in the sketch to enable them.

### Wiring tips
- Keep wires under 15 cm. Long wires at 40 MHz SPI cause glitches.
- Once it works, solder it to perfboard or use a short ribbon cable so nothing shakes loose under force feedback.

---

## Install

### 1. Flash the firmware

1. Install **Arduino IDE**.
2. **Boards Manager:** install `esp32` by Espressif.
3. **Library Manager:** install `LovyanGFX`. No library config edits needed, the pin setup is in the sketch.
4. Open `firmware/SimDash_CYD/SimDash_CYD.ino`. The folder and file name must match.
5. **Board:** `ESP32 Dev Module`. **Upload speed:** 921600.
6. Select the COM port and click Upload.
   - Stuck on `Connecting...`? Hold the **BOOT** button on the ESP32 until it starts writing.
7. You should see **SIMDASH / WAITING FOR SIMHUB**. Tap the screen to check demo mode.

> Once flashed, the firmware lives on the ESP32. The PC you race on only needs SimHub and a USB driver. You can flash from a Mac and race on a Windows PC.

### 2. Install the USB driver (Windows)

Plug in the ESP32 and check **Device Manager > Ports (COM & LPT)**.

- If it shows up as `USB-SERIAL CH340` or `Silicon Labs CP210x`, you're good.
- If it shows under "Other devices" with a yellow triangle, check the small chip next to the USB port:
  - **CH340:** install the CH341SER driver from wch-ic.com
  - **CP2102:** install the CP210x VCP driver from silabs.com
- Unplug and replug after installing.

### 3. Set up SimHub

1. **Enable the feature:**
   - Newer SimHub: bottom of the left sidebar > **Add/Remove features** > turn on **Custom serial devices**.
   - Older SimHub: **Settings > Plugins** > tick **Custom serial devices**, then restart SimHub.
2. Left sidebar > **Custom serial devices** > **Add new serial device**.
3. Settings:
   - **Serial port:** the ESP32's COM port
   - **Baud rate:** `115200`
   - **DTR enable:** off
   - **RTS enable:** off (if these are on, the ESP32 reboots every time SimHub connects)
4. It should say **Connected**.
5. Under **Update messages** > **Add new message** > click the **edit / f(x)** button.
6. Tick **Use JavaScript**, delete anything in the box, paste all of [`simhub/simhub_message.js`](simhub/simhub_message.js), click OK.
7. Set the update rate to **30 to 60**.

### 4. Drive

Launch the game and get on track. The dash switches from the waiting screen to the live HUD within a second.

---

## Configuration

All settings are at the top of `SimDash_CYD.ino`:

| Setting | Default | What it does |
|---|---|---|
| `USE_MPH` | `false` | `true` shows MPH instead of KM/H |
| `SHIFT_START` | `0.75` | Shift lights start at 75% of max RPM |
| `SHIFT_FLASH` | `0.96` | Everything flashes at 96% of max RPM |
| `SCREEN_ROT` | `1` | Change to `3` if the screen is upside down |
| `PANEL_ILI9341` / `PANEL_ST7789` | ILI9341 | Switch if the screen stays white or garbled |
| `PANEL_INVERT` | `false` | `true` if colors look like a negative |
| `USE_SHIFT_LEDS` | `false` | `true` if you wired the 3 optional LEDs |
| `freq_write` | `40000000` | Raise to `55000000` for more fps, drop to `27000000` if the image glitches |

---

## Data protocol

SimHub sends one line per update:

```
$speedKmh,gear,rpm,maxRpm,thr,brk,fuel,curMs,lastMs,bestMs,delta,pos,lap,water,tc,abs,pit\n
```

Example:

```
$123,4,6500,8000,80,20,30.5,61000,83456,82901,-0.25,3,5,88,3,2,0
```

### Adding your own data
1. In the SimHub formula editor, find the property you want (tyre temps, brake bias, boost, etc.).
2. Add it to the end of the `fields` list in `simhub_message.js`.
3. In the sketch, add a matching `x.something = atof(f[17]);` line in `parseLine()` and raise the `n < 17` check.
4. Draw it with `drawCell()` or `txt()`.

---

## Troubleshooting

| Problem | Fix |
|---|---|
| White screen | Check the CS, DC, SCK and SDI wires first. Then try `PANEL_ST7789` |
| Mirrored or upside down | `SCREEN_ROT` to `3` |
| Inverted colors | `PANEL_INVERT` to `true` |
| Flicker or glitchy image | Shorter wires, or drop `freq_write` to `27000000` |
| Touch does nothing | T_DO and T_IRQ are probably swapped on VN/VP |
| Upload fails | Make sure SDO/MISO is unconnected. Hold BOOT during upload |
| No COM port | Swap to a data cable, install the CH340 or CP210x driver, use a rear USB port |
| Stuck on "WAITING FOR SIMHUB" | See below |

### Stuck on the waiting screen
1. **Is SimHub reading the game?** The game picker (top left) must be set to your game, and speed/RPM should move on the SimHub home screen while driving.
2. **Test the link with fake data.** Replace the whole JS message with:
   ```js
   return '$123,4,6500,8000,80,20,30.5,61000,83456,82901,-0.25,3,5,88,3,2,0\n';
   ```
   - Dash shows 123 in 4th gear: the link works, the problem is the script. Paste the real one back and remove the `GameRunning` line.
   - Still waiting: check the message is enabled, the update rate is above 0, DTR/RTS are off, baud is 115200, and nothing else (like Arduino Serial Monitor) is holding the COM port.
3. **Check the formula editor's preview box** while on track. It should show a changing line starting with `$`.

---

## Mounting

The mount bolts to the **stationary** part of the setup (the wheelbase mounting bolts or the rig plate), not the wheel hub.

- The screen stays level at any steering angle
- No cable twisting around the shaft
- No extra mass on the rim, so force feedback isn't dulled

Design notes:
- Don't clamp around the motor housing. It gets warm and carries vibration.
- Leave 15 to 20 mm between the back of the wheel and the screen.
- Use rubber or TPU washers between the bracket and screen to absorb FFB buzz.
- Set the screen height so you read it through the top of the rim from your normal seat position.

STL and source files go in [`hardware/`](hardware/).
<!-- Add: print settings (material, layer height, infill, supports) once finalized -->

---

## Repo structure

```
SimDash/
├── README.md
├── CHANGELOG.md
├── LICENSE                     # MIT, firmware and scripts
├── firmware/
│   └── SimDash_CYD/
│       └── SimDash_CYD.ino
├── simhub/
│   └── simhub_message.js
├── hardware/
│   ├── LICENSE                 # CC BY-NC-SA 4.0, 3D files
│   ├── stl/                    # Print-ready files
│   └── source/                 # Fusion 360 files
└── docs/
    └── images/
```

---

## Roadmap

- [x] v1: live speed, gear, RPM and full race HUD from SimHub
- [x] Touch page switching + demo mode
- [ ] Photos and demo video
- [ ] Finalized 3D printed mount for the Moza R5 (STL)
- [ ] Clean wiring: perfboard or custom PCB instead of jumpers
- [ ] Printed enclosure for the ESP32
- [ ] More pages (tyre temps, fuel per lap)
- [ ] Tested on more sims (ACC, iRacing, BeamNG)
- [ ] Real car version (CAN bus, BMW E46)

---

## Contributing

Issues and pull requests are welcome. If you build one, post a photo in Issues or Discussions. Seeing other people's builds is the best part.

When reporting a bug, include: your screen model, ESP32 board, SimHub version, game, and what the screen shows.

---

## License

- **Firmware and SimHub script:** [MIT](LICENSE). Use it, modify it, build on it.
- **3D printable files:** [CC BY-NC-SA 4.0](hardware/LICENSE). Print and modify them for yourself, but don't sell prints or kits made from them.

Want to sell units based on this design? Reach out and we'll work something out.

---

Built by **Amir** in San Diego.

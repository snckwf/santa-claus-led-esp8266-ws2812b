# Glowing 50 cm Santa Claus: 3D printed one colour per part, 49 WS2812B LEDs, ESP8266 and Home Assistant

> 📖 **Full article with step-by-step explanations (in Italian):**  
> **[Glowing 50 cm Santa Claus - www.emgi.it](https://www.emgi.it/2026/12/09/babbo-natale-luminoso-50-cm-stampa-3d/)**
>
> More electronics, Arduino, ESP32, Home Assistant and 3D printing projects at **[www.emgi.it](https://www.emgi.it)**
>
> Also on: [Hackster](https://www.hackster.io/sandrinmassimiliano/glowing-3d-printed-santa-ws2812b-leds-and-home-assistant-52bab2) · [Thingiverse](https://www.thingiverse.com/thing:7448473) · [Printables](https://www.printables.com/model/1948503) · [Makeronline](https://www.makeronline.com/en/model/x/861058.html)

![Glowing 50 cm Santa Claus](images/cover.png)

> 🚧 **Work in progress: not printed/assembled yet.** The model is split and checked (watertight parts, no collisions, outer skin identical to the original sculpture), the assembly guide is ready and the firmware **runs on a real Wemos D1 mini** with Home Assistant, but the figure **has not been printed or assembled yet**. Images are renders. Boots and base plates may still change (the third screw of each base plate is missing): photos, a video and fixes will follow.

A **50 cm Santa Claus** (299 × 314 × 500 mm) 3D printed in PLA **one colour per part**: no filament changes, no AMS, no purge towers. **25 hollow shells** are glued together like a puzzle, with the seams hidden at the bottom of the grooves of the sculpture. **49 WS2812B LEDs** sit behind the thin white parts (beard, fur trims, cuffs, boot cuffs), which glow when the LEDs are on while the coloured parts stay solid. A **Wemos D1 mini** in the right boot drives them, controlled from **Home Assistant** (MQTT discovery), a **web page** on the phone or a **push button**.

![Render](images/render_3_4.png)

## What it does

- **always on**: no on/off (OFF commands from Home Assistant or the web page are ignored, the light stays ON); colour, brightness and zones are still adjustable
- **Auto cycle** (`Ciclo automatico`): at power-up and after every restart the effects play in order, 10 s each, forever; every effect starts clean
- **RGB light in Home Assistant** via MQTT discovery (JSON schema): colour, brightness, effects (`Ciclo automatico` is the first item of the effect list; choosing any other effect keeps it fixed), plus an **Effect in progress** sensor
- **10 effects**: Static, Fireplace, Breathing, Rainbow, Twinkle, Snow, White beard, **Bottom to top** (a soft light front rises from the boots to the pompom using the real height of every LED), **Random strobe**, **Crescendo** (head on, then the trims blink faster and faster from 1 to 15 Hz, then everything on). Effect names in Home Assistant are in Italian: `Statico`, `Fuoco del camino`, `Respiro`, `Arcobaleno`, `Scintillio`, `Neve`, `Barba bianca`, `Dal basso all'alto`, `Strobo casuale`, `Crescendo`
- **3 zone switches**: trims (LED 1–29), beard and face (30–41), hat (42–49)
- **web page** for the phone, stored in the firmware (no internet resources, no login: home network), plus a small JSON API (`GET /api/stato`, `POST /api/set`)
- **push button**: every press leaves the cycle and moves to the next effect, which stays fixed; after the last one (Crescendo) it goes back to the auto cycle. The button never switches the light off. The chosen effect is not saved: after a restart it is always the auto cycle
- **current limit**: 100 % brightness = 80 % of full white → max 2.35 A
- state saved in flash 10 s after the last change; non-blocking WiFi/MQTT reconnection; OTA updates with password; diagnostics (WiFi signal, uptime, IP)

## Parts and colours

![Exploded view](images/exploded_colours.png)

| Colour | Parts | Which | PLA |
|---|---|---|---|
| Red | 6 | legs, coat in three parts, right glove, hat | 457 g |
| White | 9 | boot cuffs, coat bottom and front trims, sleeve cuffs, beard, hat trim | 214 g |
| Green | 2 | sack and sack tail | 213 g |
| Black | 3 | right and left boot, belt buckle | 161 g |
| Brown | 4 | belt in two parts, boot buckles | 77 g |
| Pink | 1 | face and nose | 9 g |
| **Figure total** | **25** | | **~1.1 kg** |

Service parts: **2 black base plates** that close the boots (the right one holds the electronics), **28 LED clips** and **27 LED brackets** in white (a few spares included): about 350 g more. All STL files are in [`stl/`](stl/) (already oriented for printing and lying on Z = 0), STEP files of parts 26–29 in [`step/`](step/).

| File | Colour | Qty |
|---|---|---|
| `01_boot_right_black` … `25_sack_tail_green` | as in the name | 1 each |
| `26_base_plate_right_black`, `27_base_plate_left_black` | black | 1 each |
| `28_led_clip_white` | white | 28 (25 + 3 spare) |
| `29_led_bracket_white` | white | 27 (24 + 3 spare) |

Joints have a 1.6 mm **gluing lip** on the inside and two **asymmetric keys** per joint, so every part fits only in its place. Inside, the figure is one continuous hollow from the base plates to the tip of the hat, for wires and light.

![Cutaway](images/cutaway.png)

## Printing

- **PLA**, 0.4 mm nozzle; the largest part is the sack (162 × 189 × 211 mm)
- **walls 2.4 mm** for the coloured parts (they stay dark) and **1.2 mm** for the white ones (they let the light through): print the white parts with 3 perimeters of 0.4 mm and no infill
- **tree supports** (auto) + **brim**: the shells have irregular edges that follow the grooves; only the boots sit flat
- base plates: black PLA, 0.2 mm, 4 perimeters, 25 % infill, no supports; clips and brackets: white PLA, 0.16 mm, 3 perimeters, fan 100 %, no supports
- total: ~1.1 kg for the figure, ~1.5 kg with base plates, clips and brackets (supports excluded)

💡 Test your white PLA first: print a 1.2 mm square and hold it in front of an LED. A "natural" white lets through more light than a very opaque one.

## Hardware

| Part | Qty | Notes |
|---|---|---|
| Wemos D1 mini (ESP8266) | 1 | in the right boot heel, on two guides |
| WS2812B on 10 mm round PCB | 49 (+3–5 spare) | or 10 mm strip pieces, 60 LED/m |
| 74HCT125 | 1 | 3.3 V → 5 V level shifter for the data line |
| 330 Ω resistor | 1 | in series on the data line |
| 1000 µF 10 V capacitor | 1 | on the 5 V input |
| 70 × 30 mm perfboard (3 × 7 cm, 10 × 24 holes, M2 corner holes) | 1 | 74HCT125 on a DIP-14 socket, capacitor, J5 screw terminal; on 4 standoffs of the base plate |
| 230 V → 5 V 4 A (20 W) enclosed power supply, class II, with internal fuse, short-circuit and overload protection | 1 | in the LEFT boot, chosen to fit: free space about 109 × 37 mm base up to 30 mm high (or 69 × 45 × 30 mm, 97 × 37 × 40 mm); in the heel the space stays open towards the leg with a 75 × 33 mm base; fixed with thick double-sided tape or cable ties, 230 V terminals covered |
| Mains cable 2 × 0.75 mm² with plug, round 5–6.5 mm, and PG7 cable gland | 1.5–2 m + 1 | gland in a 12.7 mm hole in the back of the LEFT heel (strain relief) |
| 5 V cable 2 × 0.75 mm² red/black | 40 cm | from the power supply (left boot) over the base plates to J5 (right boot) |
| 12 mm push button (NO) | 1 | on the back of the right heel |
| 2-pole screw terminal, 5.08 mm pitch | 1 | J5, 5 V input on the perfboard |
| AWG 22 red/black wire, AWG 26–28 wire, JST-SM 3-pin connectors | – / ~10 | power line, data and short links, one connector between two parts |
| M3 heat-set inserts, M3×8 countersunk screws, M2×5 self-tapping screws | 6 + 6 + 4 | base plates and perfboard |
| 8 mm adhesive rubber feet | 8 | under the base plates |

## Wiring

| D1 mini pin | GPIO | Connected to |
|---|---|---|
| RX | GPIO3 | 74HCT125 1A (pin 2) → 1Y (pin 3) → 330 Ω → DIN of LED 1 |
| D5 | GPIO14 | push button to GND (internal pull-up) |
| D4 | GPIO2 | free (optional debug TX on Serial1) |
| 5V (VBUS on V4 boards) | – | +5 V bar of the perfboard (from the power supply in the left boot via J5), 1000 µF to GND |
| G | – | common GND (power supply, 74HCT125, LEDs) |

Mains side: brown = live (L), blue = neutral (N), 2-wire cable (class II power supply, no earth). There is **no DC socket and no external fuse**: the power supply must have its own internal protections, its 230 V terminals must be covered, and the cable must always be held by the PG7 gland. Work on it only with the plug pulled out.

74HCT125: pin 1 (1/OE) to GND, pin 14 to +5 V, pin 7 to GND; unused inputs (pins 5, 9, 12) to GND, the other /OE (pins 4, 10, 13) to +5 V.

- **Why GPIO3 (RX)**: NeoPixelBus' **DMA** method sends the LED data from the I2S hardware, so WiFi interrupts never cause flicker. On the ESP8266 only GPIO3 can do it. That's why the sketch never calls `Serial.begin()`; USB upload still works.
- **Why the 74HCT125**: the D1 mini outputs 3.3 V, LEDs powered at 5 V want at least 3.5 V for a reliable "1".
- **5 V injection**: at full white each LED draws up to 60 mA (almost 3 A for 49). An AWG 22 5 V/GND line feeds the chain at the start, at **LED 10** (coat bottom trim) and at **LED 30** (beard): calculated drop 0.27 V instead of 1.5 V.

![Electronics wiring](assembly/wiring_electronics.png)
![LED chain](assembly/wiring_led_chain.png)
![Perfboard of the 74HCT125 level shifter](assembly/wiring_perfboard.png)
![Wemos D1 mini V4.0.0 pinout with the pins used](assembly/wiring_d1_mini_pinout.png)

**Perfboard** (70 × 30 mm, 10 × 24 holes, used whole): component side and mirrored solder side, hole by hole, with the soldering order and the multimeter checks to do before plugging in the 74HCT125. The standoffs use a 26 × 66 mm hole spacing: measure your board, the spacing is a parameter of the base plate model.

**D1 mini pinout** (our own drawing of the V4.0.0 board, top and bottom view): RX/GPIO3 = LED data, D5/GPIO14 = button, VBUS = +5 V, GND. On older V2/V3 boards the VBUS pin is labelled 5V. Unplug J5 before connecting the USB cable.

The right base plate holds the perfboard, two guides for the D1 mini (USB reachable by removing the plate) and a slotted cable gland, so the LED wires go in without removing the connector.

![Base plate with electronics](images/base_plate_electronics.png)
![LED clip and bracket](images/led_clip_and_bracket.png)

**LED clip**: snap-in channel for a 10 mm round PCB or a strip piece. **LED bracket**: a bridge glued on the white shell that holds the clip **20 mm** away from the wall, for a soft glow instead of a bright dot.

LEDs: **WS2812B on a 10 mm round PCB, 5 V** (a pack of 100 covers the 49 LEDs plus spares). Every bracket and clip position was computed on the assembled model: brackets spread every 5–6 cm on the inner wall of the white shells, feet clear of keys, glue lips and neighbouring parts, no bracket touching another one, 120° light cone covering 68–100 % of each white part. Where a 55 mm bracket does not fit (boot cuffs, sleeve cuffs, head, parts of beard and hat trim) a clip goes on the wall facing the white part: **24 brackets and 25 clips**. The assembly guide has one card per part with a picture, distances in mm from an edge or the centre line, and the wire length to the next LED.

![LED bracket glued on the white shell](assembly/step_led_bracket.png)
![LED clip glued on the red wall](assembly/step_led_clip.png)

![Where the brackets and clips go: coat bottom trim](assembly/led_positions_coat_trim.png)
![Where the brackets and clips go: beard](assembly/led_positions_beard.png)

## Firmware

[`firmware/`](firmware/): `babbo_natale_50cm.ino`, `pagina_web.h`, `secrets.example.h`. Board **LOLIN(WEMOS) D1 R2 & mini** (`esp8266:esp8266:d1_mini`), ESP8266 Arduino core, flash 4 MB (FS 2 MB). Libraries: **NeoPixelBus** by Makuna, **PubSubClient**, **ArduinoJson** 7; WiFi, OTA, LittleFS, web server and mDNS come with the core.

> Code comments, file names and on-screen texts are in Italian (e.g. `babbo_natale` = Santa Claus, `pagina_web` = web page, `effetto` = effect, `zona` = zone, `pulsante` = button).

![Web page](images/web_page.png)

### Home Assistant entities (MQTT discovery)

| Entity | Type | What |
|---|---|---|
| `light.babbo_natale` | RGB light | always ON; colour, brightness, `Ciclo automatico` + 10 effects |
| `sensor.babbo_natale_effetto_in_corso` | sensor | effect shown right now (changes every 10 s in the cycle) |
| `switch.babbo_natale_zona_bordi` | config switch | LED 1–29: boot cuffs, coat trims, sleeve cuffs |
| `switch.babbo_natale_zona_barba_e_viso` | config switch | LED 30–41: beard, moustache, head |
| `switch.babbo_natale_zona_cappello` | config switch | LED 42–49: hat trim |
| `sensor.babbo_natale_segnale_wifi` / `_uptime` / `_indirizzo_ip` | diagnostic | WiFi signal (dBm), uptime (s), IP address |

Topics: `babbo_natale/status` (LWT), `babbo_natale/luce/state` (JSON with `effect` = selected item, `effetto_corrente` = effect shown now, `ciclo` = true/false), `babbo_natale/luce/set`, `babbo_natale/zona_*/set|state`, `babbo_natale/diag`. Discovery is published again when Home Assistant restarts.

## Getting started

1. Copy `firmware/secrets.example.h` to `firmware/secrets.h` and fill in your WiFi, MQTT broker and OTA password. Never share `secrets.h`.
2. Put the three files in a folder called `babbo_natale_50cm` and compile:
   `arduino-cli compile --fqbn esp8266:esp8266:d1_mini babbo_natale_50cm`
3. First upload via USB: `arduino-cli upload -p COMx --fqbn esp8266:esp8266:d1_mini babbo_natale_50cm`; later updates over WiFi (OTA).
4. In Home Assistant (MQTT integration with a broker, e.g. Mosquitto) the "Babbo Natale" device appears by itself.
5. Check it: `mosquitto_sub -h 192.168.1.100 -u IL_TUO_UTENTE_MQTT -P LA_TUA_PASSWORD_MQTT -t 'babbo_natale/#' -v` must show `babbo_natale/status online`; then
   `mosquitto_pub -h 192.168.1.100 -u IL_TUO_UTENTE_MQTT -P LA_TUA_PASSWORD_MQTT -t babbo_natale/luce/set -m '{"effect":"Fuoco del camino"}'` (fixed effect) and `-m '{"effect":"Ciclo automatico"}'` (back to the cycle). `GET /api/stato` also returns `effetto` (effect shown now), `ciclo`, `modalita` and `prossimo_cambio_s`.

## Customize

| Parameter | Where | Example | Notes |
|---|---|---|---|
| WiFi | `secrets.h`: `WIFI_SSID`, `WIFI_PASS` | `"IL_TUO_SSID"`, `"LA_TUA_PASSWORD"` | 2.4 GHz only |
| MQTT broker | `secrets.h`: `MQTT_HOST`, `MQTT_PORT`, `MQTT_USER`, `MQTT_PASS` | `"192.168.1.100"`, `1883` | e.g. the Mosquitto add-on of Home Assistant |
| OTA password | `secrets.h`: `OTA_PASS` | `"LA_TUA_PASSWORD_OTA"` | needed for WiFi updates |
| Network name and topics | sketch: `HOSTNAME`, `DEVICE_ID`, `DEVICE_NAME` | `"babbo-natale"` | change them if you build two figures |
| Button pin | sketch: `PIN_PULSANTE` | `14` (D5) | the data pin is fixed on GPIO3 (DMA) |
| Number of LEDs and zones | sketch: `NUM_LEDS`, `BORDI_*`, `BARBA_*`, `TESTA_*`, `CAPP_*` | `49` | keep the height table the same length |
| LED heights | sketch: `ALTEZZA_LED[49]` | `73, 88, 94, …` (mm) | computed from the bracket and clip positions: measure them on the real figure |
| "Bottom to top" timing | sketch: `SALITA_*` | `3000`, `2000`, `3000` ms | rise, hold, fall |
| "Crescendo" timing | sketch: `CRESC_*` | `5000`, `6000`, `5000` ms, 1 → 15 Hz | phase lengths and blink speed |
| Brightness limit | sketch: `LIMITE_BIANCO` | `204` (80 %) | don't raise it without checking power supply and wires |

💡 **You don't need to know how to program: ask Claude.** Attach the firmware to a chat with Claude and ask for help filling in `secrets.h`, compiling and uploading, one step at a time.

## Assembly

The full **assembly and wiring guide** (22 steps with a render per step, parts list, wiring, perfboard layout of the level shifter, LED mounting details, first power-on and safety checks) is in [`assembly/`](assembly/), as HTML and PDF (in Italian: download the HTML and open it in the browser). In short: **mount and test the LEDs on every white part before gluing**, then glue from the bottom up (boots, legs, coat, belt, arms, beard and face, sack, hat), testing the chain at every level; electronics in the right base plate last.

![LED positions](assembly/led_positions.png)

## Work in progress

- ✅ model split into 25 single-colour shells, base plates, LED clips and brackets
- ✅ assembly and wiring guide
- ✅ firmware with Home Assistant, web page and effects, running on the D1 mini
- ⏳ printing and assembly
- ⏳ testing the mounted LEDs (effects seen for real, LED heights measured)
- ✅ mains input: 230 V cable with PG7 gland in the left heel, class II 5 V 4 A power supply in the left boot
- ⏳ base plates: third screw at the heel

Last modified: 19/12/2026

## License

- Code: [MIT](LICENSE)
- 3D models, diagrams, guides and images: [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)

Santa Claus is a traditional figure; the model is an original sculpture-based design, not affiliated with any brand.

---

**Author:** Massimiliano Sandrin - **[eMGi.it](https://www.emgi.it)** · Questions and comments below the article on the website.

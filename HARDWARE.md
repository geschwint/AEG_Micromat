# Hardware plan — AEG Micromat 143 controller

Companion to `PLAN.md`. The original oven's boards (safety, power, control) are reverse engineered in `ORIGINAL_HARDWARE.md`. Pin facts come from Waveshare's schematic
(`https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-2/ESP32-S3-Touch-LCD-2-SchDoc.pdf`)
and demo code. Mains assumed 230 V / 50 Hz.

## ESP32-S3-Touch-LCD-2: pin availability

### Used on the board (not on the header, or not available)
| GPIO | Function |
|---|---|
| 0 | BOOT button (strapping pin) |
| 1 | LCD backlight |
| 3 | IMU INT1 (strapping pin) |
| 5 | Battery voltage ADC |
| 19, 20 | USB D−/D+ (on the header but needed for USB) |
| 26–37 | Flash / octal PSRAM |
| 38, 39, 40 | LCD + SD SPI (MOSI, SCLK, MISO) |
| 41 | SD card CS (microSD for the debug log; shares the LCD SPI bus; any card up to 32 GB, FAT32) |
| 42, 45 | LCD DC, LCD CS |
| 46 | Touch INT (unused so far; could make touch interrupt-driven) |

### On the header (P1/P2) and free when no camera is fitted
| GPIO | Notes |
|---|---|
| 2, 4, 6, 7, 8, 9, 10 | **ADC1**: the only ADC pins usable with Wi-Fi on (ADC2 = GPIO11–20 is blocked by Wi-Fi) |
| 11, 12, 13, 14, 15, 18 | Plain GPIO (camera data/clock lines, no onboard pulls) |
| 16, 21 | **4.7 kΩ pull-up to 3V3 on board** (camera SCCB). Good for buttons; bad for active-high relay drive |
| 17 | **10 kΩ pull-down on board** (camera PWDN, verify on schematic). Best pin for the magnetron relay |
| 43, 44 | UART0 TX/RX. TX prints the ROM boot log at reset, so don't use 43 for relays |
| 47, 48 | I2C SCL/SDA, shared with touch (0x15) and IMU (0x6B), with 4.7 kΩ pull-ups. **Use for the RTC** and any I/O expander |

Header also has: 3V3, 5V, VBAT, GND (×2+).

## Proposed pin map

| GPIO | Function | Direction | Notes |
|---|---|---|---|
| 17 | Magnetron triac (was K1 relay) | out | onboard pull-down keeps it OFF at boot; switched on at the voltage peak |
| 18 | Fan triac (was K2 relay) | out | high = on (transistor → opto driver) |
| 8 | Turntable triac (was K3 relay) | out | high = on |
| 9 | Lamp triac (was K4 relay) | out | high = on |
| 10 | Mains zero-cross input (on the old K5 spare relay wire, since 2026-12) | in | opto pulls LOW < 1 ms at each crossing; **no external pull-up: the internal one (~45 kΩ) is used**; see "Magnetron by triac" |
| 11 | Encoder A | in | pull-up + RC filter |
| 12 | Encoder B | in | pull-up + RC filter |
| 13 | Encoder push | in | pull-up |
| 4 | Panel buttons (resistor ladder) | analog | ADC1, see below |
| 16 | Free (was the planned zero-cross input until 2026-12) | — | Stop stays on the ladder |
| 14 | Door sense | in | from opto or dry contact, pull-up |
| 15 | Buzzer | out | LEDC PWM → transistor |
| 2 | Power pot | analog | ADC1 |
| 43 | LED "rotation active" | out | via 330 Ω–1 kΩ; flickers during boot log (harmless) |
| 44 | LED "max power" | out | via 330 Ω–1 kΩ |
| 6, 7, 21 | I2S mic SCK / WS / SD | — | optional (popcorn); SD in on 21 (has pull-up) |
| 47, 48 | I2C: RTC (+ expander) | — | shared bus |

Free after this: GPIO16 (the zero-cross input went to GPIO10, the spare relay's wire, when the triacs were fitted in 2026-12). Extra buttons or outputs → I2C expander (PCF8574 / MCP23017) on 47/48.

### Panel buttons: resistor ladder on GPIO4

The original panel buttons are reused: Stop, Quick start, Program, Rotate. The time-set button goes away (time setting moves to the menu).

```
3V3 ──[ R0 10k ]──┬──────────────► GPIO4 (ADC1)
                  │      └─[100nF]─ GND   (noise filter)
                  ├─[ 1k  ]─ Stop ──────── GND
                  ├─[ 3.3k]─ Quick start ─ GND
                  ├─[ 8.2k]─ Program ───── GND
                  └─[ 22k ]─ Rotate ────── GND
```

| Button | Nominal V | Window |
|---|---|---|
| none | 3.3 | > 2.8 |
| Rotate | 2.27 | 2.0–2.7 |
| Program | 1.49 | 1.35–2.0 |
| Quick start | 0.82 | 0.8–1.35 |
| Stop | 0.30 | < 0.8 |

- **Measured on the real panel (verified):** Stop 287–295, Quick start 806–811, Program 1565–1579, Rotate 2266–2272, none 3149 mV. **Later the readings rose** (contact resistance in the pads or the common return): Stop 375–562, Quick start 890–1017, Program 1718–1724, Rotate 2311–2370 mV. With the first windows a Stop at ~555 mV was decoded as Quick start, so Stop seemed to act as Quick start and the oven could only be stopped with the encoder. A third run: Stop 317–614, Quick start 1003–1085 mV (still rising). Windows in `Micromat/config.h` are now < 800 / < 1350 / < 2000 / < 2700 mV. Check the readings on the service screen now and then; cleaning the pads gives more margin (GPIO16, once meant for a dedicated Stop, is planned for the zero-cross input).
- Polled every ~10 ms (no interrupt needed); a key is accepted after 3 identical consecutive readings. As a safeguard against contacts that close gradually, a press acts after settling 60 ms (Stop at once), the lowest key seen during the press wins, and a lower key later in the same press still acts. Each release logs the lowest mV of the press.
- The lowest resistor dominates when several buttons are pressed, so **Stop wins over any combination**. Combos can't be detected.
- Windows tolerate +500 Ω contact resistance per button (membrane/carbon contacts). Set the final thresholds from real readings in `Test_Inputs`.
- An open wire on the ladder reads as "no button". The door interlock covers the magnetron in hardware either way.

## Surrounding hardware (BOM draft)

### Power
- **Isolated 230 V → 5 V, ≥ 1 A** module, e.g. Mean Well IRM-05-5 (certified) or Hi-Link HLK-5M05. The budget is the board (~250 mA, Wi-Fi peaks ~500 mA) plus 4–5 relay coils at ~70 mA each.
- Input side: fuse (e.g. 500 mA T) + varistor (275 VAC MOV) on the module's mains input.
- **Back-feed:** the header 5V pin is tied to USB VBUS. Feed it through a Schottky diode (e.g. SS34), or never plug USB into a PC while mains-powered.

### Relays and drivers
- **K1 magnetron: reuse the original power relay K22 (to be replaced by a triac stage, see "Magnetron by triac"), an Omron G2R-1A-E: 12 VDC coil, SPST-NO, 16 A 250 VAC** (read 2026-10-11). It's already rated for the transformer's inrush. Coil from the 12 V rail of the combined 12 V + 5 V PSU (already chosen); coil ground tied to ESP32 ground.
  - **Changed 2026-10-11 (see `ORIGINAL_HARDWARE.md`):** don't reuse the original driver transistor. The power board's logic side is very likely at mains potential (its triacs are gated directly), so take K22 off that board (desolder it or cut off its corner) and drive the coil with **our own** transistor from GPIO17:
    - NPN (BC337/2N2222, ~1 kΩ base resistor) or a logic-level MOSFET;
    - 1N4148/1N4007 across the coil;
    - the coil takes roughly 40 mA (measure its resistance).
  - Fallback: switch the 12 V coil supply with the spare VMA400 channel (K5) instead (opto-isolated, no transistor work).
- **K2–K5 (fan, turntable, lamp, spare) (decided): Velleman VMA400** 4-channel relay module (same design as Electrokit 4101 8309). 4 × SPDT relays, 10 A @ 250 VAC, opto-isolated **active-high** inputs, 5 VDC supply (~70 mA per energised coil). Users report reliable triggering from 3.3 V (including Velleman's own Raspberry Pi example). One GPIO per channel: GPIO18/8/9/10. No onboard controller, so a reset turns everything off.
  - **Verified with `Test_Relays`:** all four channels switch from 3.3 V in order, and none flicker during upload or reset.
  - 10 kΩ pull-down on each input.
  - Mount on insulated standoffs; cheap boards have little mains-to-logic spacing.
  - (Rejected: SparkFun Qwiic Quad Relay. Relays hold their state through an ESP32 reset, the fan interlock would depend on I2C, and relay noise could lock up the shared I2C bus. It's also a retired product.)
- **K2 fan, K3 turntable:** small motors (~20–30 W); any 10 A relay.
- **K4 lamp:** relay or SSR. A zero-cross SSR is fine for an incandescent lamp; an SSR's snubber leakage can make an LED lamp glow.
- **Done (2026-12):** the magnetron, fan, turntable and lamp are all switched by triacs now, each with a random-phase opto driver lit through a transistor from a 3.3 V high (tested dry by the owner). The relays above are history. See "Lamp, fan and turntable by triac".

### Magnetron by triac (fitted 2026-12, replaces the K1 relay)

Why: the controller restarts while cooking, mostly within seconds of the magnetron switching on (the debug log, October 2026). The likely cause is the transformer's inrush current and the relay's switching spike disturbing the ESP32's supply. The owner is drawing a triac stage to replace K1.

**Switch on near the voltage peak, never at the zero crossing.** The magnetron's high-voltage transformer is a large inductive load that runs close to saturation:
- Its core flux lags the voltage by 90°, so in steady state the flux is zero at the voltage peak. Switching on there starts the core where it would be anyway: almost no inrush.
- Switching on at a zero crossing makes the flux swing from 0 to twice its normal peak in the first half-cycle. The core saturates and the current jumps to many times normal: the worst case. So **no zero-crossing SSR or zero-crossing opto-triac driver (MOC3041/3043 type) for the magnetron**.
- Remanence: the core keeps some flux after switching off, so the best moment is slightly off the peak, on the side that matches the remaining flux. A refinement: always end on the same half-cycle polarity (a triac stops at the next current zero once the gate drive is removed, so the firmware picks the last half-cycle by when it releases the drive), then switch on near the peak of the opposite polarity. Start with plain peak switching; measure the inrush (current clamp on the transformer's primary) before adding this.
- There is no inrush resistor in the original oven's transformer path (checked by the owner): the relay switched it straight on.

**Parts:**
- A random-phase opto-triac driver (MOC3021/MOC3023 type), so the firmware decides the moment of switch-on.
- A triac rated for the transformer's inrush and an inductive load, with an RC snubber, or a snubberless type. Inductive loads give a steep voltage step when the triac turns off, which can re-trigger it.
- **Chosen (owner, 2026-10-31): ST BTA40-800B.** Deliberately oversized. Figures from memory of ST's datasheet: **check against it.**
  - 800 V; 40 A RMS; about 400 A surge for one cycle. The oven draws roughly 5–6 A (about 1.2 kW input, estimated: the rating plate doesn't give it).
  - Insulated tab (BTA, not BTB): it can go on a grounded heatsink or the chassis without an insulating pad. A large package: check that its leads suit the wiring.
  - **Heat:** about 1 V on-state drop, so 4–5 W at 5.5 A (continuously at 750 W). Heatsink about 10 K/W or better; it's warm inside the oven. The 40 A rating doesn't lower the loss at the same current.
  - **Gate:** "B" sensitivity, up to 50 mA trigger current (quadrants 1–3, the ones an opto-triac driver uses). From the MOC302x through **about 470 Ω** from MT2 (not the usual 360 Ω): firing at the 325 V peak then gives about 0.7 A in the first pulse, below the opto's 1 A peak limit, and it still triggers from about 30 V. Plus about 330 Ω–1 kΩ from gate to MT1.
  - **Latching:** a transformer's current rises slowly, so a short gate pulse could end before the triac latches. Keep the opto's LED on for as long as the magnetron runs (as planned): it re-fires every half-cycle.
  - **Snubber** across MT1–MT2: 47–100 Ω in series with 47–100 nF X2. It passes about 5–7 mA while the triac is off; harmless for a transformer. A standard (not snubberless) triac turning off an inductive load at the current zero sees the full voltage step, so the snubber is needed.
  - **MOV** across MT1–MT2 too, in parallel with the snubber: 275 VAC (S14K275 class), clamping well below the 800 V rating.
  - Switching off at the current zero also removes the turn-off spike the relay made when it broke the transformer current mid-cycle, likely part of today's interference.
  - Keep the gate and opto wiring short and away from the transformer leads.
- A zero-cross detector, isolated by an opto, on GPIO10 (planned on GPIO16; wired to the spare relay's GPIO10 when fitted, 2026-12). Candidates from Rod Elliott's [AN-005 "Zero-crossing detectors"](https://sound-au.com/appnotes/an005.htm) (2026-11-01; circuits not copied here, see the page):
  - **What matters is not speed.** At the peak the voltage hardly changes: 0.5 ms off still gives cos 9° = 98.8 % of the peak, 1 ms off 95 %. A detector's constant delay (opto, threshold) is measured once and calibrated into the gate delay, and timing both edges of the pulse (its middle = the crossing) cancels the threshold error, so a wide pulse (0.5–1 ms) is fine as long as it is centred. (The detector built turned out not to be centred: its pulse starts at the crossing, so the firmware uses the leading edge; see below.)
  - **Standby power:** the detector runs whenever the oven is plugged in, inside a closed box. AN-005 fig. 7 (bridge + opto, the classic) burns 0.3–0.8 W continuously and its LED is on 90 % of the time: avoid.
  - **Polarity:** for the remanence refinement above, the firmware must know which half-cycle is starting. A bridge or an AC-input opto (H11AA1 / LTV-814: two LEDs in anti-parallel) gives identical pulses at both crossings and loses that. A half-wave detector, or a second opto on one half-cycle only, keeps it.
  - **First to try: AN-005 fig. 8** (half-wave, storage capacitor, EL817/LTV817 opto): simple, common parts, very low standby power, pulse about 0.5–1 ms. Its 10 µF electrolytic needs about 200 ms to start (no matter) and is the part with the shortest life in a warm oven: 105 °C type. **Check on the bench** whether it pulses at every crossing or one per period (that's how polarity is read); this is inferred from the page, not tested.
  - **Alternative: AN-005 fig. 11** (LM393 comparator + opto): about 70 µs pulse, about 2 mA RMS from the mains (≈ 0.2 W in the resistors). More parts; the comparator input must stay below about 100 pF stray capacitance.
  - **If the oven's original small supply has a low-voltage transformer winding** (not confirmed): a detector on that winding (comparator, AN-005 fig. 1/3 style) keeps all detector parts off the mains side; the transformer's small, constant phase shift is calibrated out like any other delay.
  - Not: fig. 9 (the author calls it too component-sensitive), fig. 5/6 (need trimming), fig. 13 (AMC23C12, not available when written).
  - Mains side as the page says: the opto across the isolation barrier, at least 5 mm creepage with no copper under it, two series 1 W resistors so each stays within its voltage rating.
- The door interlocks stay in hardware, in series with the triac's load as with the relay.

**Timing on the ESP32 (done by its hardware, not by `loop()`):** a `loop()` pass can take up to ~80 ms while the display redraws, far too coarse for a 10 ms half-cycle. The timing runs in interrupts:
1. GPIO10 interrupt on both edges of the zero-cross pulse, time-stamped; the crossing is the edge that matches the real crossing (for the detector built: the leading edge; the trailing edge only gives the width), and a remaining constant delay is a calibration value. With a polarity-aware detector the interrupt also notes which half-cycle starts.
2. When `Outputs` wants the magnetron on, the next crossing starts a one-shot hardware timer (`esp_timer` or `gptimer`) of ~5 ms at 50 Hz (a quarter period, measured from the crossings rather than assumed).
3. The timer interrupt switches GPIO17 on (the opto's LED). It stays on: with the gate driven continuously the triac keeps conducting every half-cycle. Off = GPIO17 off; the triac stops at the next current zero.
4. Interlocks stay in `Outputs`: no magnetron without the fan, door closed, and every output off at start-up. **Without valid zero-cross pulses (missing, or the period outside 18–22 ms, i.e. 50 Hz ± 10 %) the magnetron is not switched on**, and an error is shown and logged; a random-moment start would bring the worst-case inrush back.
5. Precision of about ±0.5 ms (±9°) is enough; interrupt and timer jitter on the ESP32-S3 is in the tens of µs.

**Implemented in firmware 1.5.0** (`Micromat/zero_cross.*`, `MAGNETRON_TRIAC` in `config.h`, on since the triac was fitted in 2026-12; the signal is measured either way):
- **The detector built (AN-005 fig. 8 type), on the scope 2026-11-07:** one LOW pulse per half-cycle, at both crossings alike (no polarity), 762.9 µs wide, about 3.16 V high and close to 0 V low, sharp edges. **The pulse starts at the zero crossing** (within ~50 µs, the photo's resolution) and ends when the mains is back at about 75 V, so it is not centred: its middle is ~380 µs late, and the trailing edge depends on the opto's threshold and the mains voltage. Hence the leading edge is the reference and `ZC_DELAY_US` = 0.
- The detector is expected to give **one pulse per half-cycle**, active LOW (`ZC_ACTIVE_LEVEL`), 200 µs–3 ms wide. **Noise filter** (added 2026-12-19, when the signal on GPIO10 with only the internal pull-up flickered between valid and "no signal"): a leading edge within 8 ms of the last pulse's is ignored and a pulse under 200 µs is dropped; these count as noise and don't restart the run of good crossings. If it still drops out, an external pull-up (4.7–10 kΩ to 3.3 V) at the pin gives sharper edges. A pulse counts if the time since the last one is 9.0–11.1 ms and within 300 µs of the running average; 8 in a row make the signal valid, 25 ms without one loses it.
- Timestamps and the switch-on alarm both use one 1 MHz `gptimer`. The switch-on is planned at the leading edge + half the average half-cycle − `ZC_DELAY_US` (the detector's delay: 0, measured).
- An alarm more than 500 µs late (interrupts held off by a flash write) doesn't switch on; the next half-cycle tries again.
- No switch-on within 500 ms of the request: "Error: no mains sync" on screen and in the log; the cook timer runs on without heating. A signal lost while the magnetron is on only gets logged (the gate stays driven).
- The switch-on and switch-off log lines include GPIO17's output register and its read-back level ("output high, reads high"). Output high but reading low means something pulls the pin down. Both high while the triac board's input stays at 0 V means a broken wire.
- **Verified in the oven 2026-12-19:** the magnetron runs through the triac, switched on 5.00–5.01 ms after the leading edge, with the interrupt 4–15 µs late. The first try failed on a bad cable between GPIO17 and the triac board, now re-soldered. Once, the zero-cross signal was lost for a moment ~2.5 s after a switch-on and then came back. Keep an eye on the `zc:` log lines.
- Console `zc`: frequency, pulse width, rejected pulses, and for each switch-on how long after the leading edge it came and how late the interrupt was; `zc delay N` tries another detector delay (not saved). Service screen: frequency and pulse width.
- **To calibrate:** scope the mains (through an isolated probe or a small transformer) and GPIO10; the leading edge's offset from the real crossing is `ZC_DELAY_US`. Then, with `MAGNETRON_TRIAC = true`, GPIO17 should rise at the voltage peak.

Alternative without firmware timing: a **peak-switching SSR** made for transformer loads (it switches on at the next voltage peak by itself), driven from GPIO17 like a relay. Simpler wiring, but no control over remanence and fewer parts to choose from. Either way, keep the snubber and good supply filtering for the ESP32 (the 5 V module's input fuse and varistor, short ground returns).
- **Driver:** relay coils need more than a 3.3 V GPIO can give. Options:
  - ULN2003A/ULN2803A: 3.3 V compatible, built-in flyback diodes, off when the input floats. Recommended for a custom relay board.
  - Ready-made modules: choose **active-high (high-level trigger)** opto modules that are verified to switch at 3.3 V. Avoid low-trigger modules: a GPIO driven low during boot would switch them ON.
- Add a 10 kΩ pull-down on every relay driver input (except GPIO17, which has one).

### Lamp, fan and turntable by triac (fitted 2026-12)

**Decided in principle (owner, 2026-11-07); do it once the magnetron triac works.** Replace the VMA400 relays K2 (fan), K3 (turntable) and K4 (lamp) with small triacs, each with a snubber, each driven through an opto-triac driver. Why: the relays take space, click, and their contacts wear out. The original oven's power board switched its loads with triacs too (`ORIGINAL_HARDWARE.md`).

**No firmware change.** The GPIOs (18 fan, 8 turntable, 9 lamp) stay, and stay active-high: a high output lights the opto's LED, as it energised the relay. `Outputs`, the interlocks and the all-off at start-up are unchanged, and so is the rule that the fan is on before the magnetron.
- Check before switching over that every output is still active-high (only the magnetron has an active-low option, `MAGNETRON_ACTIVE_LOW`). Keep the 10 kΩ pull-downs on the driver inputs, so a floating pin during boot leaves the load off.
- The opto's LED takes 5–15 mA (by type). From a 3.3 V GPIO through about 150–220 Ω that is possible, but a transistor or a ULN2003A channel per opto keeps the load off the ESP32.

**Parts (figures from memory: check against the datasheets):**
- **Opto driver:** a **zero-cross** type (MOC3041/3043/3063 class) is fine here, unlike the magnetron. These small loads have no transformer that saturates, and switching on at zero voltage gives the least interference.
- **Triac:** a small 600 V triac in TO-220 with an insulated tab, around 4–8 A (BTA06-600 / BT136-600 class). The loads are well under 1 A, so less than 1 W is lost in each and no heatsink is needed. A sensitive-gate or snubberless type ("logic level", "T" or "SW" suffix) suits an opto driver.
- **Snubber** across each triac: about 100 Ω in series with 10–47 nF X2. The fan and turntable motors are inductive, and without a snubber the voltage step at turn-off can switch the triac on again. A MOV (275 VAC) across each is cheap extra protection.
- **Holding and latching current:** small loads may draw less than a triac needs to keep conducting. Keeping the opto's LED on for as long as the load runs (as the firmware already does) re-fires it every half-cycle.
- **Load currents to measure** before choosing parts:
  - The **turntable** synchronous motor is the smallest load (a few watts, ~20 mA). A snubber passes a few mA while the triac is off, which may make a small synchronous motor hum or creep. Use a small capacitor (10 nF) or a snubberless triac there.
  - The **fan** (~20–30 W) is the one load where switching matters for safety. A triac that fails usually fails shorted, which here means the fan always runs: the safe direction.
  - For the **lamp**, an incandescent bulb is no problem. An LED replacement can glow from the snubber's leakage, as noted for K4.
- **Isolation and layout** as for the magnetron stage: the opto across the isolation barrier, at least 5 mm creepage, no copper under it. Mains tracks are sized for the load, with a fuse in the supply as today.

**Order:**
1. The magnetron triac.
2. Check whether the restarts while cooking are gone.
3. These three triacs, which can all go on one small board in place of the VMA400 module.

**As built (owner, 2026-12):** fitted together with the magnetron triac rather than after it, and with **random-phase** opto drivers (like the magnetron's), not zero-cross ones. Each is lit through a transistor from a 3.3 V high and stays lit while the load runs, so the triac fires early in every half-cycle; only the first switch-on lands at a random point of the sine wave. The spare channel K5 is gone and its wire (GPIO10) carries the zero-cross signal.

### Door sense
- The MCU only *reads* the door. Interlock wiring stays original.
- **As built: a mains detector (opto) on GPIO14, low when the door is open.** Its smoothing capacitor must be large enough to keep the opto on through the zero crossings: **47 µF** (the first board). The triac board first had 10 µF (2026-12-19): the output then pulsed at 100 Hz (a meter read ~390 mV with the door open), every short high pulse restarted the firmware's 30 ms debounce, and "door open" came late, once even flickering back to "closed" after 200 ms. Check GPIO14 with a scope after any change: a steady low with the door open.
- **Opening the door while heating causes interference** (log, 2026-11-03 and 2026-11-07). The door switches break the transformer's full primary current, and its magnetising energy arcs across the contacts. Twice this made the RTC set its oscillator-stopped flag, so the clock showed --:--. On 2026-11-03 the controller also restarted. Since 1.5.0 the firmware restores the clock itself (`clock.cpp`), but the spark is still there. To make it smaller:
  - **No snubber across a door interlock switch** (owner's idea, 2026-11-08, not recommended). The RC would carry current with the door open, and a capacitor that fails shorted would bypass the interlock. The monitor switch, which shorts the mains if the interlock fails, must not get one either. The interlock chain stays as original (`PLAN.md`).
  - **Instead, an RC across the transformer primary,** after the interlock chain, as close to the transformer as possible. About 100 Ω (2 W) in series with 100–220 nF X2 (275 VAC), or the snubber and MOV planned for the triac stage. It takes the energy the transformer gives back when any contact opens, door switch or relay. With the door shut it only adds 7–14 mA idle current.
  - **With the triac,** the door-sense switch could also be made to open slightly **before** the interlock switches (latch timing on the switch bracket). The firmware would then turn the triac off first, and the triac stops at the next current zero, within 10 ms, so the interlocks open without current. That needs the turn-off to act on the first edge, without the 30 ms debounce: to do when the triac is in.
- Preferred: a spare / extra low-voltage microswitch contact on the retained switch board, to GND with pull-up.
- Alternative: AC-input optocoupler (H11AA1 / LTV-814) sensing mains after the interlock chain, with suitable series resistors (≥ 2 × 0.5 W, rated for 230 V).

### User inputs
- **Verified:** encoder on GPIO11/12 gives **2 quadrature steps per click**; clockwise = increasing (decoded in a pin-change interrupt). Pot on GPIO2 reads 21–3149 mV across its travel, turning right = higher voltage = more power. Encoder push on GPIO13 verified (after a wiring fix): push = Start, refused with an error beep when no time is set.
- **Rotary encoder:** EC11 bare or KY-040 module. A KY-040 has 10 kΩ pull-ups to its "+" pin, so power it from **3V3, not 5V**. Add 10 nF to GND on A/B for debounce.
- **Buttons:** original panel buttons on the resistor ladder (see pin map). Need: how the panel is wired (one wire per button + common, or a scanned matrix?).
- **LEDs (verified):** panel LEDs on GPIO43 (rotation enabled) and GPIO44 (max power, 750 W) with series resistors. GPIO43 may flicker during the boot log (harmless).
- **Power pot:** 10 kΩ linear between 3V3 and GND, wiper to GPIO2, 100 nF at the pin. The ESP32 ADC is non-linear near the ends, which is fine for the 12 power steps (bands of ~260 mV).

### Sound (decided, tested)
- Buzzer on GPIO15 through an NPN transistor with base resistor, flyback diode across the buzzer. Loudest around 2.5–3 kHz. Drive it with an LEDC tone at **2700 Hz**; "done" signal = 3 × 200 ms beeps (`Test_Buzzer`).

### RTC (decided)
- **Soldered 333051**: PCF85063A breakout, I2C address 0x51, 0.9–5.5 V supply, battery holder, easyC (Qwiic-compatible JST-SH) connector. Arduino library from Soldered.
- Sits on the shared I2C bus (GPIO47/48) at 3.3 V. No address conflicts (touch 0x15, IMU 0x6B, unknown 0x7E).

### Popcorn sensing (optional)
- INMP441 I2S MEMS mic on GPIO 4/6/7. Alternative to try first: the onboard IMU sensing pop vibrations through the case.

### Wiring and environment
- Keep the 5 V / logic wiring physically away from the HV section (transformer, capacitor, diode, magnetron).
- Locking connectors (JST-XH / Molex) for anything that sees vibration; mains-rated wire and spade terminals on the relay side.
- The control compartment gets warm while cooking; keep the board out of the fan's hot-air path, and check temperatures during bring-up.

## eFuse key for the Wi-Fi password (created 2026-10-11)

The Wi-Fi password is stored encrypted (`Micromat/wifi_creds.*`). The AES key isn't stored anywhere: the chip's HMAC peripheral derives it from a secret key in an **eFuse key block** (purpose `HMAC_UP`). Until that eFuse key exists, the firmware refuses to save any Wi-Fi password, so Wi-Fi can't be used. It never falls back to plain text.

**Decision (2026-10-10):** keep this design, rather than plain-text storage (what most ESP32 devices do) or obfuscation with a chip-ID-derived key (cosmetic only). It has no practical effect on further development: uploads, partitions, new features and OTA are unaffected, and five key blocks stay free, enough even for flash encryption plus Secure Boot. Full flash encryption was judged overkill and is not planned. **Status: created 2026-10-11 on the bench board (MAC 44:1b:f6:85:de:78), with the user's approval.** `keygen YES` used BLOCK_KEY0. The eFuse summary (`espefuse --port COM5 summary`, read-only) afterwards: KEY_PURPOSE_0 = HMAC_UP (locked), BLOCK_KEY0 reads `??` and is read- and write-protected (`-/-`), RD_DIS = 1 (that block only); BLOCK_KEY1–5 still unused (USER); flash encryption and Secure Boot off. A saved test password encrypted and decrypted correctly (`wifi` reports "password ok"), and the test network was then forgotten. **The first `keygen YES` attempt crashed** (abort in ESP-IDF `lock_init_generic`: creating the eFuse driver's mutex returned NULL) **before anything was written**: the summary showed all key blocks still empty. Cause, found later the same day: LVGL's font caches had used up the internal RAM (the `texts` checks earlier in that boot), so FreeRTOS couldn't create the lock; fixed by making `malloc()` prefer PSRAM (`crash_report.cpp`). The second attempt worked. Note: `espefuse` leaves the board in download mode; restart it with `esptool --port COM5 --after hard-reset chip-id` or the RESET button.

**Creating it:** automatically when the owner opens Settings → Wi-Fi → Network on a board without a key (decided 2026-10-11: choosing a network is the go-ahead; firmware update and log download never need the key), or with the serial command `keygen YES` (`keygen` alone only prints a warning). If it fails, the menu shows "Security key could not be created" and the setup doesn't open. Either way the firmware it writes a random 256-bit key to the first unused key block, sets its purpose to `HMAC_UP`, and read- and write-protects that block, then reads back that the block has purpose HMAC_UP and is read-protected, and fails otherwise. Only a completely blank block counts as unused, so a block left half-written by a power cut is skipped. The key never leaves the chip, and nothing else burns eFuses. It is never done at start-up, so a crash during the burn can't cause a restart loop: the panic handler restarts the board (all outputs off, as at any start) and the loop watchdog (5 s) covers a hang. To avoid the first attempt's crash, `credsBegin()` creates the eFuse driver's lock at start-up with an empty, cancelled write batch. **Never run `keygen YES`, or any `espefuse burn_*` command, without the user's explicit approval.**

**Risks and consequences:**
- **Permanent:** an eFuse can't be cleared. The block stays used and protected for the life of the chip, and can't be read, changed or reused. A new key could only go into another unused block, which would make the stored password unreadable, so the network would have to be entered again.
- **Uses one of six key blocks.** The others stay free for later use, e.g. flash encryption or Secure Boot.
- **Unchanged after burning:** USB upload, serial, the bootloader and download mode work exactly as before, and the board can still run any firmware, including Waveshare's factory image.
- **Bound to this chip:** a replacement board needs its own `keygen YES` and the network entered again. A flash backup restored onto another board can't decrypt the password; it stops connecting and needs a new setup.
- **The firmware's label must stay the same:** the AES key is derived from the eFuse key together with a fixed label in the firmware (`HMAC_LABEL`, "… v1"). Changing that label in a firmware update makes the stored password unreadable, so the network must be entered again. That is harmless, but don't do it by accident.
- **No practical way to brick the board:** `HMAC_UP` only feeds the HMAC peripheral; it has nothing to do with booting. The burn writes nothing to BLOCK0 apart from the key purpose and the protection bits. Even a burn interrupted by a power cut leaves the board booting normally. At worst that one key block is left unusable, and `keygen YES` can then use another one.

**What it protects against, and what not:**
- **Protects against** reading the flash off the board (`esptool read_flash`, or a desoldered flash chip). That copy holds only ciphertext, plus the Wi-Fi library's area, which `credsBegin()` keeps empty.
- **Does not protect against** someone with physical access uploading their own firmware to *this* chip and having the HMAC hardware derive the key again. Closing that needs **Secure Boot**, which allows only signed firmware, and usually **flash encryption** too. Both are bigger, risky, mostly irreversible steps: a lost signing key means the board can never be updated again, and they change how uploads work. **They are not planned.**
- **Firmware update (OTA) and the key:** any firmware that runs on this chip can have the HMAC hardware derive the key, and so decrypt the password. Without Secure Boot, USB already allows that. OTA adds no new route as long as it stays **on demand** (only while Settings → Firmware update is open, with the oven idle) and **password-protected** (a new random password each time, shown only on the oven's screen). Don't add an always-on or unauthenticated update path.
- The password is also briefly in RAM while connecting. The firmware clears its buffers afterwards, but the Wi-Fi driver keeps its own copy while connected.

**After burning, check:** run `espefuse --port COM5 summary` (read-only). The key block should show purpose `HMAC_UP`, its RD_DIS bit set (the key reads as `?? ??`), and write protection on. Serial `wifi` should report "encryption key ok". Record the date and block number here.

**Testing without burning:** the prebuilt Arduino core has no virtual-eFuse mode (`CONFIG_EFUSE_VIRTUAL` is off). Until the key exists, the serial commands, the menu and the setup screen can be tested up to the save step, which then reports "Could not save the password".

## Open questions
- The door-switch board's contacts: which switch is primary/secondary/monitor and which E-tab is which (photos traced in `ORIGINAL_HARDWARE.md`; continuity checks still needed). Door sense: an extra microswitch (preferred) or a 230 V optocoupler.
- Which power-board card-edge pad/wire feeds the fan, turntable and lamp (`ORIGINAL_HARDWARE.md`, checklist C)
- Keep the pot, or set power by encoder/touch? (frees GPIO2)
- Mic or IMU for popcorn (frees 6/7/21 if IMU)
- ~~Stop on the ladder, or on its own pin (GPIO16)?~~ Stop stays on the ladder; GPIO16 is planned for the zero-cross input (2026-10-31).
- Panel ribbon pinout: buttons and LEDs (photo or multimeter)

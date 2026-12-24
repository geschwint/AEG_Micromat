# Changelog

All notable changes to the Micromat controller, newest first. Versions follow `major.minor.build` (see [README.md](README.md#versions-and-releases)): a bug fix bumps the build, a feature the minor, a major rework the major. Each released version has a branch `releases/<version>`; the latest one is kept at the tip of `master` (documentation-only changes after a release move it forward and are listed under that version). The fingerprint is the build the oven shows in Menu → About, as installed when the version was released.

Sections per version: **Added** (new features), **Changed** (behaviour that works differently), **Fixed** (bugs), **Documentation** (no firmware change). From 2026-12-19 every change has a GitHub issue, named next to its pull request (issues and pull requests share one numbering).

> **Pull request numbers:** the repository was republished on 2026-10-12, before it went public. Pull requests **#1–#8 up to and including version 1.0.2** (also the "(#n)" in those commit messages) were in the earlier repository and don't exist here; the commits and their messages are all kept. Numbering here starts again at #1: in the 1.0.2 section a pull request in this repository is written "new #n"; from the next version on, every number refers to this repository.

## [Unreleased]

Nothing yet.

## [1.7.0] – 2026-12-24

Fingerprint `10471a30`. Issue #19, pull request #20.

### Added
- **Christmas feeling** (Settings → Sound): when cooking has finished, the oven plays a short Christmas carol instead of the three beeps: Jingle Bells, We Wish You a Merry Christmas, Deck the Halls or O Tannenbaum, picked at random and never the same one twice in a row. Turning it on plays one as a sample. It wins over the end-melody easter egg, which plays again when Christmas feeling is turned off. Your settings and favourites are carried over to the new firmware.

## [1.6.0] – 2026-12-21

Fingerprint `539e4672`. Issue #12, pull request #14.

### Added
- Two more power steps, 300 W and 200 W, between 350 and 150 W, for gentler cooking and reheating. The knob now has twelve steps: 750, 700, 600, 500, 450, 350, 300, 250, 200, 150, 80 W and 0 W (timer). The knob's travel is shared evenly between them, so the existing steps sit a little closer together than before. Favourites and programs keep their power.

### Documentation added after the release (same firmware 539e4672)
- A user manual: [MANUAL.md](MANUAL.md), with a printable copy, [MANUAL.pdf](MANUAL.pdf). It explains cooking, the screen, the programs and favourites, the settings, Wi-Fi and the automatic clock, firmware updates, the sounds and what to do when something doesn't work, with a short appendix for the technician. It describes firmware 1.6.0 (with the 300 W and 200 W steps). Issue #13, pull request #15.
- How to build so that the fingerprint matches: it depends on the folder the firmware is built in, not only on the code, so release builds are made in the main project folder. 1.6.0 (`539e4672`) was built in another folder and only gives that fingerprint when built there. Issue #17, pull request #18.

## [1.5.0] – 2026-12-19

Fingerprint `0287e7c7`. Pull request #8.

### Added
- The magnetron is switched by a triac instead of the power relay, to cut the interference that seems to restart the controller while cooking. With the triac, the magnetron is switched on at the peak of the mains voltage, which keeps the transformer's inrush current low, and switched off at once (the triac stops at the next current zero). The timing comes from a mains zero-cross detector (on GPIO10, see below). Without its pulses the magnetron isn't switched on; the screen shows "Error: no mains sync" with the error beep.
- The zero-cross signal is shown on the service screen (mains frequency and pulse width, instead of the free memory) and by the console command `zc` (signal, rejected pulses, switch-on timing); `zc delay N` tries a detector delay.

### Changed
- The fan, turntable and lamp are switched by triacs too, instead of relays: silent, and no contacts to wear out. They switch on as before; only the magnetron waits for the voltage peak.
- The zero-cross detector is connected to the wire that went to the spare relay (GPIO10), and the controller's own pull-up on that pin is used. With that weak pull-up the signal flickered between valid and "no signal" on the service screen, so short glitches and extra edges right after a pulse are now ignored instead of restarting the check. The log records the signal's state shortly after start-up, and once a minute while it keeps dropping out.
- The log records each touch on the screen, and when a touch or button wakes the oven with the door left open (the lamp comes on again), so a lamp that seems to come on late can be explained.
- About shows "Loads: Triacs" and "Magnetron: triac, at peak" instead of the relay board.
- The log shows the level of the magnetron's control pin (GPIO17) when the magnetron is switched on and off, so a broken wire to the triac board can be told apart from a firmware fault.

### Fixed
- The clock could go blank (--:--) after the door was opened while heating, and stayed blank until it was set by hand or the next daily time sync. The spark at the door switches made the clock chip report that its time may be wrong. Now the controller writes the right time back at once from its own count and logs it, and with automatic time on it syncs over Wi-Fi right away. A clock chip that doesn't answer for up to 2 s is bridged too. The console's `s` shows how often the clock was restored.

### Documentation
- Tested in the oven (2026-12-19): the magnetron, fan, turntable and lamp all run through the triacs, and the magnetron is switched on 5.00–5.01 ms after the crossing, at the voltage peak. The first magnetron test failed because of a bad cable between the controller and the triac board, which is now re-soldered. The log's pin read-back showed the controller's pin was high.
- The door detector's smoothing capacitor must be 47 µF (`HARDWARE.md`, "Door sense"). With the 10 µF fitted at first, the door input pulsed at 100 Hz and "door open" (and with it the lamp) came late.
- The fan motor needs a snubber across its triac, or the triac is re-triggered at turn-off and the fan keeps running.
- Plan for switching the magnetron with a triac instead of the relay (`HARDWARE.md`): switched on near the voltage peak, never at the zero crossing, to keep the transformer's inrush low; a zero-cross input on GPIO16 and the timing done by the ESP32's interrupts and timer. The chosen triac (BTA40-800B) with its gate resistor, snubber and MOV. Zero-cross detector candidates (low standby power, knows the half-cycle polarity) from AN-005 on sound-au.com.
- The original power board's ~4.7 Ω resistor belongs to its own small power supply; there is no resistor in the transformer's path.
- The zero-cross detector as built, from the scope: one pulse per half-cycle, starting at the zero crossing, about 0.76 ms long. The firmware uses its leading edge.
- Plan for after the magnetron triac (`HARDWARE.md`): replace the relays for the lamp, fan and turntable with small triacs with snubbers, each through an opto driver. They are quieter and smaller, and they don't wear out. There is no firmware change.
- Opening the door while heating causes a spark at the door switches (`HARDWARE.md`, "Door sense"). A snubber across a door interlock switch is not recommended, because it would carry current with the door open. An RC across the transformer primary is recommended instead, and later the triac could be turned off just before the interlocks open.

### Documentation added after the release (same firmware `0287e7c7`)
- Every change now starts with a GitHub issue: the issue first, then a branch named after it, and a pull request that closes it (`README.md`, "Versions and releases"). Issue #9, pull request #10.

## [1.4.0] – 2026-11-01

Fingerprint `49063ac8`. Pull request #7.

### Changed
- A time left on the display is cleared after 30 seconds without use with the door closed: a time set but not started, and a paused cook. Before, it stayed (also through sleep), so Quick start could start with an old time left over (30 s left + Quick start = 1 minute).
- A door left open for 2 minutes without use puts the oven to sleep, whatever it was doing and whatever the "Dim after" setting, and switches the oven lamp off. Closing the door or pressing anything wakes it; woken with the door still open, the lamp comes on again. This replaces the 5-minute lamp timeout.

## [1.3.1] – 2026-10-31

Fingerprint `a1a3566e`. Pull request #6.

### Fixed
- The controller ran out of memory after about 12 hours switched on, then hung and restarted by itself (logged as "task watchdog", even with the oven idle overnight). Reading the clock four times a second lost about 30 bytes each time. The time is now worked out without that.

### Added
- The debug log records the free memory once an hour, so a slow leak shows up.

## [1.3.0] – 2026-10-20

Fingerprint `c20d309a`. Pull request #5.

### Changed
- The encoder is the one for the oven: it gives two pulses per click, so the controller now counts four steps per click (the bench encoder gave two). The bench encoder remains selectable in the code.
- Pushing the encoder never starts the oven or resumes a pause: on the main screen it gives the "not allowed" beep. Only Quick start starts the oven. The push still confirms choices in the menus and editors (programs, defrost weight, clock, settings).

## [1.2.0] – 2026-10-15

Fingerprint `e17d693a`. Pull request #4.

### Changed
- The volume setting (Settings → Sound → Volume) no longer applies to the signal when the time is up: the three beeps, or the end melody, always sound at full volume, so a low volume for the key clicks doesn't make the end easy to miss. Everything else (key clicks, the refused-action beep, the "turn the food" beeps when defrosting) follows the setting as before.

## [1.1.0] – 2026-10-14

Fingerprint `b19712d8`. Pull request #2.

### Added
- Easter eggs: a hidden menu, opened with the door open and the oven idle by holding Rotate for 10–14 seconds (let go before 14 s; held longer, nothing happens). While it's open, closing the door restarts the oven. Eggs that are settings are kept; the others are forgotten at the restart.
  - **End melody:** the oven plays the opening of Für Elise instead of three beeps when the time is up. It stays on until switched off in the egg menu, or until any sound setting (volume, key clicks) is changed.
  - **Authors:** the names Geschwint and Claude bounce around the screen, changing colour at every wall, until any button, turn or touch.
- Console: `egg` (as the long Rotate press; the door must be open) and `egg melody on|off`.

### Fixed
- A relay that was on when the controller restarted by itself (the easter-egg restart, but also a watchdog or crash restart) came back on after the restart, while the controller showed it as off. Found with the lamp, which stayed on in sleep mode. Every output is now really switched off at start-up. Switching the power on and a USB reset were not affected.

## [1.0.2] – 2026-10-12

Fingerprint `730d4a2c`. Pull request #4; documentation added after the release in #5, #6 and #7 (earlier repository) and new #1 (same firmware).

### Documentation added after the release (same firmware `730d4a2c`)
- `CHANGELOG.md` (this file), with the history back to the start of the project (#5).
- License: GNU General Public License v3.0 (`LICENSE`), copyright Stefan Lindberg. The AEG name and logo are excluded (trademarks of their owner); the embedded Montserrat font keeps its SIL Open Font License (#6).
- README: a "Why" section (the story behind the project); the original board switches its loads with triacs, not SCRs (#6).
- Removed two reference images (`Heatwaves.png`, `MicrowaveIcons.png`) that came from a web search and may not be redistributed (#6).
- The latest release branch is kept at the tip of `master`: documentation-only changes move it forward (#7).
- Repository republished and made public: the two removed reference images are gone from the whole history, and commits carry a no-reply address; a note on the old pull request numbers (new #1).

### Fixed
- Debug log: the first lines after a restart (firmware and build, reset reason, crash report, "settings: loaded") only went to USB serial, never to the SD card log. They are now kept in memory until the card is mounted and written to the log first.
- The log is always in English: the console report `texts N` printed the translated texts into the log (and onto the SD card). It now prints the English text next to the widths measured in language N.

### Documentation
- The SD card log is tested with a 16 GB card: writing, the setting kept across a restart, download over the home network. The first mount of a card can take about 2.5 s.

## [1.0.1] – 2026-10-12

Fingerprint `077bad2a`. Pull requests #2 and #3.

### Changed
- The signal when the timer reaches 00:00 is three 1 s beeps (was 200 ms each).
- Main screen: a Wi-Fi icon left of the magnetron icon, shown only while a home network is set up. The program icon (defrost, preset, favourite) moves left of it.

### Documentation
- Reverse engineering of the oven's original boards (safety/door switches, power, control) in `ORIGINAL_HARDWARE.md`, with the photos and overlays in `Original Hardware/`. The magnetron relay is an Omron G2R-1A-E with a 12 V coil (#1).
- Versioning rules (always bump the version; bug fix → build, feature → minor, major rework → major), pull requests only into `master`, release branches `releases/<version>` (#3).

## [1.0.0] – 2026-10-11

Fingerprint `1987c560`. Tag `v1.0.0`. Feature-complete on the bench and installed over Wi-Fi; not yet in the oven.

### Added
- Firmware update over Wi-Fi (Settings → Firmware update, only when idle): the oven's own hotspot and, if set up, the home network; a browser upload page with a random password shown on screen; network upload with ArduinoOTA. A new image boots on trial and confirms itself after 30 s, otherwise the next reset returns to the previous one. Verified from an Android phone.
- Menu → About: firmware version, date, build fingerprint and slot; the oven's rating plate; the controller hardware (chip, memory, display, touch, clock, relays, LVGL and core versions); Wi-Fi network, state, IP address (or the last one used) and MAC address.
- Start-up splash: the AEG logo, the oven model and the firmware version, for 5 s.
- Power in watts, the original oven's steps: 750/700/600/500/450/350/250/150/80/0 W (0 W = timer only). Turning the power knob shows the watts large for 1 s.
- Encoder steps by the time set (5 s below 2 min up to 5 min above 1 h), with acceleration when turned fast.
- Sleep screen: the red AEG logo at the top and the clock in big grey digits at the bottom.
- Debug log to a microSD card (Settings → Debug log), downloadable over the hotspot page.
- German, French and Spanish, besides English and Swedish. Console `texts N` measures every text with the real fonts to check that translations fit.
- Paused: only the remaining time blinks.
- Crash report: the reset reason, failed memory allocations and the last core dump at start-up and with the console `crash` command; console `mem`.
- Wi-Fi password encryption key (eFuse) created automatically the first time Settings → Wi-Fi → Network is opened on a board without one; console `keygen YES` does the same. Console `wifi` checks that the saved password can be decrypted.
- `tools\build.ps1`: builds the firmware and names the image with version, build date and fingerprint. `README.md` for people. A copy of LVGL's `lv_conf.h` in `config/`.

### Changed
- Power levels in percent became watts. Favourites saved in percent are converted to the nearest watt step (settings key `s2` → `s3`); presets and defrost use watt steps.
- The firmware version became a build fingerprint (part of the image's SHA-256) instead of the compile date and time, which only changed when one particular file was recompiled.
- All log output goes through one log (USB serial and, if on, the SD card).

### Fixed
- Crashes when internal RAM ran out: LVGL's font caches used it all up (504 bytes left after showing every language), and the next system lock created on first use failed. This crashed the first `keygen YES` and opening Wi-Fi setup. Memory now comes from PSRAM first; about 268 KB of internal RAM stays free, and a small leak on each Wi-Fi setup is gone.
- Creating the eFuse key aborted inside the system the first time; the driver's lock is now created at start-up.
- The Firmware update and Wi-Fi setup screens closed at once: their idle timeout compared times taken in the wrong order and wrapped around.
- The hotspot was named `Micromat-0000`: the MAC address was read before the radio had it; it is now read from eFuse.
- Service screen: lines were cut off; firmware, Wi-Fi and fan run-on now each have their own line.
- The display went blank until a restart when the SD card used a different SPI peripheral on the display's pins; the card now shares the display's peripheral.
- Translations that didn't fit the screen were shortened (French/Spanish "door open", some German and French hints, Swedish "Uppdatering" and "Mjukt smör"); the splash drops the word "Firmware" when its line would be too wide.

## Before version control – up to 2026-10-10

The first commit (2026-10-10) holds the work done up to then. Reconstructed from `PLAN.md`, `HARDWARE.md` and the notes in `CLAUDE.md`.

### Added
- Test sketches for bringing up the Waveshare ESP32-S3-Touch-LCD-2: display, LVGL 9.5, touch (own CST816D driver with calibration), inputs, relays, buzzer and the PCF85063A clock.
- The `Micromat` controller: a non-blocking state machine (Idle / Cooking / Paused / Done); relay outputs with interlocks in software (magnetron only with the door closed and the fan running for 1 s; everything off at start-up, reset and door open); a loop watchdog; magnetron power by duty cycle over 24 s.
- Panel inputs: the original buttons on a resistor ladder, the encoder with push, the power pot; the panel LEDs.
- LVGL user interface with menus: defrost by weight, presets, 4 favourites, settings (clock, brightness, dimming, sound, language, Wi-Fi), a service screen (hold Program 5 s); English and Swedish with all fonts from Montserrat (å/ä/ö) and 77 px digits.
- Clock: the PCF85063A keeps UTC, local time with summer time; optional time over Wi-Fi (NTP), synced daily.
- Wi-Fi setup from a phone: the oven opens its own network (QR code), lists the networks in range and saves the chosen one only if it connects. The password is stored encrypted.
- Fan run-on after cooking; Quick start (+30 s while cooking, resumes a pause without adding time).
- Icons drawn on the main screen: magnetron on/off, and a program icon while a program is loaded (snowflake = defrost, one shared icon for all presets, star = favourite).

### Changed
- Fan run-on only after heavy use (at least 3 of the last 4 minutes heating), 5 minutes, like the original oven, instead of after every cook.

### Fixed
- Panel buttons: the carbon contacts close gradually, so a press passed through other buttons' voltage windows and could act as the wrong button. Now the lowest button seen wins and Stop always gets through.
- Input lag: the display was redrawn on every pass even when nothing changed (84 ms stalls 10 times a second); values are now only set when they change.
- Touch: the first readings after touching were stale and are now ignored.

# VFDash

VFDash runs 64 apps on a Raspberry Pi Pico W with a GP1287BI 256×50 vacuum fluorescent display. Use the built-in web console to choose a clock theme, arrange screens, set timers, connect Home Assistant and install signed updates over Wi-Fi.

[Browse all 64 apps](https://dmellok.github.io/vfd-template/) · [Explore the web console](https://dmellok.github.io/vfd-template/#console)

[![Aquarium clock on the VFD](https://dmellok.github.io/vfd-template/apps/aquarium.png)](https://dmellok.github.io/vfd-template/)

## Build and flash

Install PlatformIO Core and OpenSSL on the build machine. Use the project root for all commands. On a Mac with limited OTA staging space, set up the optional gzip optimizer before building. It runs locally and keeps the same signed package format. Without this environment the build uses standard Python gzip.

```sh
python3 -m venv .venv-ota
.venv-ota/bin/python -m pip install zopfli==0.4.3
```

1. Copy `.env.example` to `.env` if you do not already have one. Set `WIFI_SSID` and `WIFI_PASSWORD` for automatic setup or leave both blank to start the hotspot. Values following `=` are literal, including spaces and punctuation.
2. Run `pio run -e pico_w`. The first build creates missing local configuration, a webhook key and a private OTA signing key. Run `python3 scripts/check.py` to check the generated binaries.
3. Run `pio run -e pico_w -t upload` to build and deploy over Wi-Fi. This target uses signed OTA only. Initial provisioning of a blank board or recovery of an unreachable one requires BOOTSEL and the UF2 image.
4. Open [vfdash.local](http://vfdash.local/) or the address shown on the VFD from a device on the same LAN. For USB logs, run `pio device monitor -b 115200`. Type `l` to replay the most recent 32 events. Logs live in RAM and reset on reboot.

For a new device, set `WEATHER_PLACE`, `WEATHER_LAT` and `WEATHER_LON` in your private `.env` or use **Sources → Weather** after setup. Saved dashboard settings take precedence. The defaults use Melbourne time with daylight saving. Edit the POSIX time zone and both NTP servers in **System**. **Sync now** requests a fresh time sample. To change the compiled defaults, edit `TZ`, `NTP_SERVER` and `NTP_FALLBACK` in `.env`, rebuild and install. The Pico needs DNS and outbound UDP 123 for time sync.

## Wi-Fi signal and setup

Open the [Wi-Fi tab](http://vfdash.local/#wifi) or tap **Wi-Fi signal** above the screen controls. The Pico samples the Wi-Fi signal once per second, even when the dashboard is closed. The graph covers the last minute. Tap or hover on the trace, or use the arrow keys, to inspect individual readings. Home and End jump to each end. The low, average and high readings exclude missing samples. Wi-Fi history starts fresh on connection and lives in RAM.

The Network screen shows a pulsing radio tower, a themed meter, a graph and the device IP. When router telemetry is available, WAN status, clients and traffic take the bottom line. Otherwise the bottom line shows the band and signal range. The tower animation follows **Screens → Clock & display**. The browser also respects reduced motion.

Strength labels are approximate. Strong starts at −55 dBm, good at −67 and fair at −75. A lower reading is weak. Use the dBm value for comparisons. The `signal` field in `GET /api/apps` contains 60 values from oldest to newest, with `null` for missing readings.

### Change Wi-Fi

- Hold BOOTSEL for three seconds **while the firmware is running**, or open **Wi-Fi → Setup hotspot**. **Wi-Fi → Change network** also accepts a new SSID and password directly on a trusted LAN. Saving a network restarts the Pico. The hotspot also starts if no SSID is configured or joining takes longer than 25 seconds.
- Join the VFDash network using the one-time password shown on the display. If the portal does not open, go to [192.168.4.1](http://192.168.4.1/). Enter the 2.4 GHz network details and save. The board restarts.
- Portal settings are stored in the last 4 KiB of flash and take precedence over build defaults. Choose **Restore build defaults** in the portal to clear the override. With credentials configured, an unattended hotspot retries the network after five minutes.

## Install a signed update

Use `pio run -e pico_w -t upload` for routine changes. PlatformIO builds and signs the package, checks local artifacts and free space, sends one upload, then waits up to 90 seconds for a fresh boot, the expected build ID and an installed flash CRC32 match. A timeout can mean the board changed networks. Check the VFD before retrying. There is no automatic USB fallback or repeat upload.

The default destination is `vfdash.local`. Set `OTA_HOST` in the local `.env` file to the address on the display if mDNS is unavailable. A one-off `VFDASH_HOST` environment variable takes precedence.

Alternatively select `.pio/build/pico_w/firmware.ota` under **System**. Both paths send the file length in `X-VFDash-Size`. Clients without this header get a byte count on the display. Browser progress measures outgoing bytes. The VFD tracks received package bytes, SHA-256 verification, signature acceptance and restart. Keep power connected. PicoOTA writes the application while the display code is stopped. On boot the new application reads back flash and checks it against the gzip trailer before discarding the staged file.

The 5×7 boot log shows hardware, storage, Wi-Fi, DHCP, HTTP, mDNS and NTP status. Check `/api/logs` for details. The `boot` field in `/api/status` changes at startup. The `otaResult` field is `verified`, `mismatch` or `none` for the current boot. The build ID tracks source and UI changes, excluding private settings.

For manual recovery only, hold BOOTSEL while powering up the Pico, release it when RPI-RP2 mounts and copy `.pio/build/pico_w/firmware.uf2` to that drive.

The build signs the compressed application with RSA-2048 and SHA-256 using `.keys/ota.pem`. PicoOTA applies the image on reboot after signature verification. The application has 1020 KiB of flash. The 1 MiB LittleFS area holds staged updates and any pre-existing data. Available staging capacity depends on free space. Use USB if the package is too large or the signing key has changed. There is no automatic rollback.

**Keep the project secrets private.** Back up `.env` and `.keys/ota.pem` securely. The firmware, OTA package, flash backups and device storage can contain credentials. Signing authenticates updates without encrypting them. The dashboard uses local HTTP, so use a trusted network and keep it off the public internet. Anyone who can reach the Pico can view the live display, change settings, restart the device and submit an update. Only packages signed with the matching private key can be installed.

## Screens and controls

Open **[vfdash.local](http://vfdash.local/)** on the local network. The console opens directly to the controls and samples the actual 256×50 display buffer about every two seconds while visible. The Wi-Fi setup hotspot still uses its own one-time password and only shows the network form.

- **Live controls** let you step backward or forward, pause on the current screen and resume automatic rotation. The progress line counts down to the next change. **Standby** puts the VFD controller to sleep while the Pico, dashboard and MQTT stay online. **Wake** restores the display. Setup and OTA wake it for status messages. The brightness slider temporarily overrides the schedule. Choose **Auto** to restore scheduled brightness.
- **Screens** sets the rotation order and a duration of 3–180 seconds per screen. Switch apps off and choose **Save rotation** to remove them. Switch them back on to reuse their saved time and position. Keep at least one screen enabled. The Pico skips missing and expired data. **Show** previews a screen for 20 seconds. **Pin** keeps one screen selected until you resume, step to another screen or restart. Alerts can temporarily cover a pinned screen. The selection, standby state and manual brightness override reset on restart.
- **Themes** previews the clock, Wi-Fi, both weather pages and plan meters with sample data. **Try 20s** shows the chosen screen with live readings. **Apply** saves the theme across restarts.
- **Clock & display** controls animation and the brightness schedule. Day and night brightness range from 1 to 255. The default night schedule is 22:00 to 07:00. Equal hours disable dimming.
- **Sources** configures the broker and weather. Choose **Reconnect** to retry MQTT immediately or **Refresh now** to update an enabled automatic forecast. The Pico fetches weather for the configured location from [Open-Meteo](https://open-meteo.com/en/docs) over HTTPS after time sync, then every 15 minutes. Change both coordinates and the label to move the forecast. Disable automatic weather to supply your own readings.
- **Alerts** sets a minimum priority or silences notifications. Higher priority interrupts lower priority. The display can hold one active message and five waiting. Countdown starts at receipt. **Dismiss** clears the active alert. **Clear all alerts** also empties the waiting list.
- **Feeds** sends or clears a reading for Home, network, media, energy, server or weather. New readings from the source replace manual entries. To keep manual weather, disable automatic forecasts first.
- **System** manages NTP, time zone, signed updates and restart. Saved settings survive restarts and same-schema upgrades. MQTT overrides on the Pico take precedence over the compiled broker configuration until you choose **Use .env**. This button uses the values in the installed build.

## Rotation and built-in apps

All 64 screens, including the clock, have switches. Switching a screen off excludes it from automatic rotation and the next and previous buttons. Its sources, **Show** and **Pin** still work. A pinned screen stays visible until you resume. A small pushpin marks the hold for three seconds, fades over the next second and disappears. The dashboard continues to show Held. The pin is hidden for alerts and temporary theme previews. If every enabled screen is waiting for a reading, the display waits on an enabled screen. On upgrade, the original screens retain their order, durations and switches. Previous zero-second entries start switched off. New screens are appended and start enabled.

| Screen and ID | What it shows |
| --- | --- |
| Calendar (`calendar`) | The local month starting on Monday, with today highlighted and a year progress meter. Uses the Pico's NTP clock and configured time zone. |
| Daylight (`daylight`) | Sunrise, sunset, length of day and time to the next sunrise or sunset. The dot follows elapsed daylight. Uses the automatic weather location and its local time. |
| Focus timer (`focus`) | Start 1–180 minutes in **Screens**. Pause, resume or cancel there. The timer keeps running with the browser closed and joins rotation while active. Completion sends a priority 1 alert for ten seconds subject to alert settings. Restarting the Pico clears the session. |
| Pico health (`pico`) | Uptime, free heap, Wi-Fi signal, MQTT connection and time sync. |
| World clock (`world`) | Choose four locations under **Screens → World clock**. Search 420 built-in entries by city, country or time zone, or search online for other towns. Each shows local time and date. |
| Hourly weather (`hourly`) | The next six full hours at the configured weather location, with icons, temperature in °C and rain probability. Shares the automatic weather request. |
| Event countdown (`countdown`) | Defaults to the next New Year on the Pico. Set a named event in the browser's local time. The Pico displays it in its own time zone, then counts elapsed time after the event. **Use New Year** restores the annual default. |
| Stopwatch (`stopwatch`) | Start, stop, resume, record laps and reset under **Screens**. Shows elapsed time, latest lap, and a one-minute progress bar. A stopped reading stays available until reset. The stopwatch resets on reboot and stops at 999:59:59.9. |
| Aquarium (`aquarium`) | A 30-pixel local clock, smaller seconds and a reef scene with fish, plants and bubbles. Turn off animation under **Clock & display** for a still scene. |
| Vector Drive (`drive`) | A moving perspective highway, wireframe mountains and a striped sun beneath the local time and date. |
| Orbit UTC (`orbit`) | UTC time and date, day number and a seconds scale alongside an animated wireframe globe. The satellite is decorative. |
| Rain Matrix (`rain`) | The highest hourly rain probability in the next six full hours and a bar for each local forecast hour. A dash means no reading. Shares the hourly forecast and skips rotation if all six probabilities are missing. |
| Colony (`colony`) | Conway’s Game of Life on an 88 by 22 grid with wraparound edges. Shows living cells, generation and density. Animated colonies restart with a new seed every 25 seconds while pinned. |
| Year Grid (`year`) | Elapsed percentage of the local calendar year. Each column is a week starting on Monday. Filled cells mark completed days, a cross marks today and dots mark future days. |
| Reactor (`reactor`) | A four-stage breathing guide. Inhale, hold, exhale and hold for four seconds each. Pin it to repeat. The timer continues with decorative animation off. |
| Night Express (`express`) | A pixel train passes under the local clock against a scrolling skyline. |
| Thermal Range (`thermal`) | Daily high and low temperatures in °C from today through the next five days. Vertical intervals use a shared scale. |
| Office Hours (`office`) | Working hours for the four world clock cities over the next 24 hours. Each block samples one hour ahead from now. Open means 09:00–17:00 on weekdays, without holiday adjustments. |
| Tesseract (`tesseract`) | Rotating projection of a four-dimensional cube. The readouts show the rotation angles in two planes. |
| Air Desk (`air`) | Wind speed, humidity and apparent versus actual temperature from the automatic weather feed. |
| Maze Runner (`maze`) | A maze builds across 270 cells, then a dot traces the route to the exit. A new maze starts every 15 seconds when pinned. |
| Binary Clock (`binary`) | Each decimal digit has a matching column of binary weights 8, 4, 2, 1 from top to bottom. |
| Signal Lab (`scope`) | Two generated waveforms and their XY plot. The frequency ratio changes every six seconds. |
| Pico Pulse (`pulse`) | Online application loop calls per second, the longest gap in the most recent sample and up to 40 samples of history. Network requests can slow the loop. |
| Star Jump (`jump`) | Cockpit view through a moving star field, with the local time in the centre. |
| MQTT Traffic (`traffic`) | Messages delivered to the Pico's subscriptions and successful outgoing state publishes since boot, plus time since the latest of each. No payloads are retained by the counters. |
| Hourglass (`sand`) | Time to the next local clock hour and the fraction of this hour elapsed. |
| Desk Note (`note`) | Three lines of printable text, up to 40 characters each. |
| Checklist (`list`) | Three tasks, individual checkboxes and a completion count. |
| Tally (`tally`) | Increase or decrease a count by one or ten. |
| Scoreboard (`score`) | Home and away scores from 0 to 999. |
| Intervals (`rounds`) | Repeating work and rest periods, with an alert after the last work period. |
| Metronome (`beat`) | A silent four-beat pulse at 30–240 BPM. The guide uses elapsed time and may skip a visual beat during network activity. |
| Kitchen Timers (`kitchen`) | Three independent countdowns with on-screen completion alerts. |
| Unit Converter (`convert`) | Distance, speed, length, mass, temperature and volume conversions from the dashboard. |
| Meeting Planner (`meeting`) | Enter a local date and time in the browser and see it in the four configured world clock cities. |
| Dry Window (`dry`) | Chooses two consecutive hours with the lowest peak rain probability in the next six full hours. Uses [Open-Meteo hourly data](https://open-meteo.com/en/docs) and skips incomplete pairs. |
| Workday (`shift`) | Configurable daily start and finish time, supporting overnight shifts. Defaults to 09:00–17:00 on the device. |
| Week Planner (`week`) | ISO week number, dates from Monday to Sunday and today's highlight. |
| Unix Time (`epoch`) | Unix seconds in decimal, hexadecimal and binary alongside UTC. |
| Wi-Fi Stability (`link`) | Mean RSSI, range and a signal histogram for the previous minute, ignoring gaps. |

Open **Tools** to configure the desk apps. Applying a value pins the tool. Choose **Resume rotation** to leave it running in the background. Timers use the existing alert settings. Tools store session values only in RAM. Notes and lists are available to devices on the LAN, so keep sensitive data off the display. The first nine desk tools wait for input before joining rotation. Tool state is available through `GET /api/desk` and updated by `POST /api/desk`.

The final 14 slots contain animated art. Select them by name in **Screens** or send their IDs to `vfdash/show`. With animation disabled they remain still.

| Scene | ID | Scene | ID |
| --- | --- | --- | --- |
| Neon Skyline | `skyline` | Silk Waves | `ribbon` |
| Saturn Dunes | `dunes` | Prism Tunnel | `tunnel` |
| Fireworks | `sparks` | Orrery | `orrery` |
| Double Helix | `helix` | Snow Cabin | `snow` |
| Spiral Galaxy | `spiral` | Spirograph | `spiro` |
| Code Rain | `code` | Lava Lamp | `lava` |
| Flyway | `flock` | Night Sail | `sail` |

`GET /api/config` returns `order`, `seconds` and `disabled`. To replace the off list, post e.g. `{"disabled":["network","media"]}` to `/api/config`. An empty array enables all screens. Older clients can still send a zero duration to disable an app or a positive duration to enable it. When supplied, the disabled list takes precedence.

Send `{"action":"focusStart","value":25}` to `POST /api/control` to start a 25-minute timer. The actions `focusPause`, `focusResume` and `focusCancel` take no value. Remaining milliseconds and pause state are exposed as `focusMs` and `focusPaused` in `GET /api/apps`.

The stopwatch accepts `watchStart`, `watchLap`, `watchStop` and `watchReset` at the same control endpoint. The apps response includes `watchMs`, `watchRunning`, `laps` and `lapMs`. Send `event` (up to 28 printable ASCII characters) and `target` (Unix seconds during 2024–2037 or zero for automatic New Year) together to set the event.

### World clock locations

Open [World clock](http://vfdash.local/#world), select a slot and search locally. For example, **Vilnius** matches Lithuania and **Belgium** finds Brussels. Choose a result, edit the display label if needed, then choose **Use location** and **Save cities**. The four clocks also set the locations for Office Hours and Meeting Planner.

Only **Search online** sends your query to the [Open-Meteo geocoder](https://open-meteo.com/en/docs/geocoding-api) in your browser. Place data comes from [GeoNames](https://www.geonames.org/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). For offline setup, choose the applicable time zone and give the clock your own label. Once saved, time calculations run on the Pico.

`GET /api/config` includes `cities`, four `zones` indices and optional names in `zoneLabels`. `GET /api/locations` returns the matching array of IANA zone, country and ISO code triples. POST four indices to `/api/config` and optionally four labels of up to 12 printable ASCII characters each. Empty labels use the default city. Two locations can share a zone if their labels differ.

The firmware contains [IANA tzdb](https://www.iana.org/time-zones) 2026f transitions for 2024–2050. Future changes in local law require a firmware refresh. Run `python3 scripts/world_zones.py` on macOS with updated system zone data to regenerate `src/world_data.h`. Keep `scripts/world_ids.txt` in order to preserve existing selections.

The fish, cloud, train, sailboat and pin sprites in `art/` have editable text grids, native-size PNGs and enlarged previews. Their packed one-bit headers are `src/reef.h`, `src/fry.h`, `src/stratus.h`, `src/express.h`, `src/sloop.h` and `src/pin.h`.

## Weather pages

**Sources → Weather → Weather pages** lets you show both pages, today only or the next five days only. The default 12-second slot gives each page six seconds. Changing the rotation duration splits the new duration equally. Holding Weather or opening it manually alternates every six seconds when both pages are enabled. In **Themes** you can try each page individually for 20 seconds.

- **Today** shows local conditions, temperature, today's high and low in °C, rain chance, feels-like temperature, humidity and wind speed in km/h.
- **Next 5 days** starts tomorrow in the forecast location's time zone. Each column shows the day, a condition icon, high/low in °C and the maximum precipitation probability for that day. A dash means the probability is missing. A zero means the provider predicts 0%.

The automatic feed retries failed requests after three minutes and keeps the last complete reading for up to 90 minutes. Manual and MQTT readings use the original single-page format. For the API, post `{"weatherView":0}` to `/api/config` for both pages, `1` for today or `2` for the five-day forecast.

## Theme gallery

Open [Themes](http://vfdash.local/#themes). Choosing a sample screen affects the gallery only. Trying a theme overlays the normal rotation for 20 seconds without writing to flash. **Stop preview** ends it early. The underlying rotation keeps running and a pinned screen stays pinned. Alerts take priority. A live preview needs the panel awake and fresh data for the selected screen.

| ID | Theme | Clock | Meters |
| --- | --- | --- | --- |
| 0 | Classic | Large digits with date, IP and Wi-Fi | Continuous fill |
| 1 | Cassette | Seven-segment time, tape icon and elapsed seconds | Segmented strips |
| 2 | Station | Analog dial, digital time and seconds scale | Graduated ticks |
| 3 | Flip | Split-flap numerals and separate seconds | Outlined cells |
| 4 | Dot matrix | Wide dot lettering with a minute scale | Dot pairs |
| 5 | Alpine | Mountain ridgeline and pines, with sunshine from 06:00 to 18:00 local time and a crescent moon overnight | Sliding markers |

Alpine's clouds and stars follow the animation preference. The display remains monochrome. Critical boot, network setup and OTA screens retain their fixed layouts.

The API accepts `POST /api/config` with `{"face":5}` to save Alpine. Send `{"action":"tryTheme","app":"clock","value":5}` to `POST /api/control` for a temporary preview, or `{"action":"endTrial"}` to cancel. `GET /api/themes?app=clock` returns six consecutive 1,792-byte page-packed monochrome frames in ID order. The supported sample keys are `clock`, `network`, `weather`, `forecast` and `limits`. The samples contain fixed readings.

Run `python3 tests/display/preview.py` with a C/C++17 toolchain to verify the gallery, check rotation migration, timer behaviour and calendar layouts, confirm that rendering preserves the live frame and exercise every minute on each clock. Open `build/design/themes.html` for an offline preview.

## Claude Code, Fable and Codex

The Mac login helper reads local Claude Code and Codex session counters. Only aggregate token counts, provider percentages and weekly reset labels go to the broker. Messages are non-retained. They contain no prompts, source code, account identifiers or authentication tokens. Restrict access to the topics on the broker. The usage screens expire three minutes after updates stop.

| Screen | What it measures |
| --- | --- |
| Local tokens | Rolling five hours, since local midnight and rolling seven days on this Mac. Claude includes Fable. Cached input counts towards local activity. Missing or removed logs affect these totals. |
| Plan limits | Percent used of the provider's five-hour and weekly allowances, with the weekly reset in the Mac's local time. A dash means no current reading. The independently reported Fable percentage has its own allowance. |

The display uses 5×7 headers and 6×10 readings. **Today / 7D** is today's share of that row's rolling seven-day token total. **Used** shows actual provider percentages for five hours and the week. Empty bars represent zero. Dashes indicate unavailable measurements or a missing denominator.

Local activity refreshes every minute. With `--limits`, the helper requests account limits every 15 minutes using [Codex app-server](https://learn.chatgpt.com/docs/app-server) and the [Claude Code /usage command](https://code.claude.com/docs/en/commands). It opens the CLI in the project parent with tools, hooks and MCP disabled for that invocation. It reads the refreshed Claude usage snapshot and skips trust prompts. CLI changes, sign-outs or missing windows can leave fields blank. Readings expire after 30 minutes or at reset. [Claude's account windows](https://support.claude.com/en/articles/11647753-how-do-usage-and-length-limits-work) can differ from rolling local totals.

On macOS, use Python 3.11+ with the signed-in CLIs installed. Keep the project and virtual environment at their installed paths.

```sh
python3 -m venv .venv-vfdash
.venv-vfdash/bin/python -m pip install "paho-mqtt>=2.1,<3" "psutil>=5.9,<8"
.venv-vfdash/bin/python scripts/usage.py --dry-run
.venv-vfdash/bin/python scripts/usage_service.py install --limits
```

For manual use run `.venv-vfdash/bin/python scripts/usage.py --watch --limits`. Omit `--limits` to read only local token records. To stop the login item use `.venv-vfdash/bin/python scripts/usage_service.py remove`. The helper reads the MQTT fields in `.env` at each publish. After changing credentials, update the Pico separately via **Sources** or a signed OTA build.

### Keychron Q1 Max knob on macOS

Use the Q1 Max's **Mac** layer with its Vial encoder assigned to Hyper+Down, Hyper+Up and Hyper+M. Hyper means Command, Control, Option and Shift together. The helper registers just these three shortcuts globally, so another device sending the same shortcuts will also control the display. No key remapping or keyboard firmware change is required. A factory volume knob needs these bindings configured in Vial first.

Run `.venv-vfdash/bin/python scripts/usage_service.py install --limits --knob` to add knob controls to the same login helper. Usage continues over MQTT. The knob sends commands immediately through the Pico's local HTTP API. Set `KNOB_HOST` in `.env` to the display's IP if the default `OTA_HOST` or `vfdash.local` is slow to resolve.

| Gesture | Display action |
| --- | --- |
| Turn left or right | Previous or next available app. A pinned display stays pinned. |
| Press once | Pin the current screen or resume rotation. Dismiss a visible alert first. |
| Hold and turn | Adjust brightness in steps of 16. |
| Double press | Restore scheduled brightness. |
| Hold for one second and release | Enter standby. Any mapped gesture wakes the display. |

Check `.pio/knob-status` for shortcut registration and `.pio/knob-result` for the last command result when the build directory exists. To disable the shortcuts and keep usage reporting, reinstall with `.venv-vfdash/bin/python scripts/usage_service.py install --limits`.

## Home Assistant and MQTT

Set `MQTT_HOST`, `MQTT_PORT`, `MQTT_USER` and `MQTT_PASSWORD` in the private `.env`. The default port is 1883. Use a dedicated account on a trusted LAN. Both MQTT and the local dashboard use unencrypted transport. Never expose them directly to the internet.

Enable the [Home Assistant MQTT integration](https://www.home-assistant.io/integrations/mqtt/) on the same broker with discovery enabled. VFDash publishes discovery for Wi-Fi signal, uptime, current screen, next screen and dismiss alert. Discovery uses `homeassistant/+/vfdash_<board-id>/+/config`. Device topics are shared under `vfdash` for one display per broker. Availability and telemetry appear on `vfdash/availability` and `vfdash/state`.

[Screen automations](examples/vfdash-mqtt.yaml) map room temperature, lights, door, WAN, router clients, media and energy to VFDash. Replace the sample entity IDs, including the two state triggers, and merge the desired automations into Home Assistant. Values assume Celsius, watts and percent. The network screen always shows local signal and address. It uses router telemetry for client counts and WAN state. No subnet or port scan is performed.

### Spotify Now Playing

The [Spotify automation](examples/spotify-now-playing.yaml) feeds the existing **Now playing** screen. In Home Assistant, create an empty automation, choose **Edit in YAML**, paste the file and change both occurrences of `media_player.spotify` to your Spotify entity if needed. Save once. If using the multi-screen example above, omit its player trigger and media action so only one automation writes to `vfdash/in/media`.

The automation sends track, artist, playback state and timing on player changes, on Pico reconnect and every 30 seconds during playback or pause. The display advances progress locally during playback and freezes the progress bar on pause. Stopping playback clears the feed. If updates stop, it expires after 90 seconds. Use **Screens → Now playing** to preview or pin it. Other pinned screens stay in place until you resume rotation.

#### Now Playing visualisers

Open [Visualisers](http://vfdash.local/#visualisers) or select **Themes → Now playing**. The gallery renders sample tracks with the Pico’s display code. **Try 20s** previews the live feed and **Apply** saves the visualiser independently of the clock theme. Playback starts and stops the animation. The patterns are decorative because the MQTT feed contains metadata only. The global motion switch also controls these animations.

For automation, send `{"visualiser":0}` to `POST /api/config`. The values are Spectrum (0, default), Pulse (1), Scope (2), Halo (3), Ridgelines (4) and Text only (5). Use `{"action":"tryTheme","app":"media","value":3}` with `POST /api/control` for a temporary Halo preview.

### Feed format

Publish non-retained JSON to `vfdash/in/<app>`. Use numeric readings and JSON booleans. Override expiry with `ttl` from 5 to 86400 seconds. The default is 180 seconds, or 3600 for external weather. Use `{"clear":true}` to remove a feed. Send plain text `next`, `dismiss` or a screen ID to `vfdash/show`.

| App | Example payload |
| --- | --- |
| home | `{"title":"Office","value":"22 C","detail":"2 lights on"}` |
| network | `{"clients":23,"online":true,"traffic":"48 Mbps"}` |
| media | `{"title":"Live set","artist":"Studio","position":30,"duration":240,"playing":true}` |
| energy | `{"solar":4500,"load":2350,"battery":65}` |
| server | `{"name":"NAS","cpu":11,"ram":70,"disk":68,"temperature":41,"docker":"Docker 3/3"}` |
| weather | `{"place":"Melbourne","temperature":19.3,"rain":35,"condition":"Showers","code":80}` |
| notify | `{"title":"Front door","message":"Opened","priority":2,"duration":10}` |
| usage | `{"claude":650,"fable":400,"codex":900,"h5":{"claude":150,"fable":90,"codex":200},"d7":{"claude":5000,"fable":3000,"codex":7000}}` |
| limits | `{"claude":{"week":20,"reset":"Fri 03:00"},"fable":{"week":31,"reset":"Fri 03:00"},"codex":{"week":12,"h5":7,"reset":"Sun 09:23"}}` |

## HTTP feeds and server stats

Use `GET /api/apps` for active screen and data readiness. Send JSON to `POST /api/feed` with an extra `app` field, or `POST /api/notify` with the notification payload. For non-browser automation requests include `X-VFDash-Feed` with the dedicated `FEED_KEY` from `.env`. The dashboard can send these requests directly from its own origin. Priorities run from 0 to 3 and durations from 2 to 300 seconds. The LAN API accepts `GET /api/frame`, `GET` or `POST /api/config` and `POST /api/show` (for example `{"app":"usage"}`) without credentials. Browser requests to these endpoints must come from the dashboard origin.

For live device controls use a JSON `POST /api/control` with an `action` of `hold`, `resume`, `standby`, `wake`, `brightness`, `clearAlerts`, `refresh`, `sync` or `reconnect`. The optional `app` field selects the held screen. Brightness takes a `value` of 1–255 or 0 for Auto. `POST /api/show` also supports `previous`, `next` and `dismiss`. `POST /api/restart` restarts the device.

Run `.venv-vfdash/bin/python scripts/server.py --interval 30` on the machine to monitor. Omit the interval to send once. Add `--docker` for container counts and health. Temperature appears where supported. For a remote server, copy only the script, install psutil, set `VFDASH_FEED_KEY` in its environment and pass `--host` with the Pico address. Keep the signing key on the build machine.

## Optional Home Assistant REST sensors

[Read-only REST sensors](examples/home-assistant.yaml) expose Wi-Fi signal, uptime, free RAM and time sync from one status request. Adjust the hostname to suit the LAN and merge into Home Assistant's existing `rest` section.

## Source layout

- `src/main.cpp` manages Wi-Fi, setup, time sync and HTTP routes.
- `src/display.cpp` contains the vendor display driver and layouts.
- `src/apps.cpp` manages rotation, feeds and alerts. `src/api.cpp`, `src/broker.cpp` and `src/weather.cpp` implement the HTTP, MQTT and forecast clients.
- `src/log.cpp` holds the event ring. Use `logEvent()` for non-sensitive messages.
- `src/ota.cpp` manages staging and verification.
- `web/index.html` contains the dashboard and captive portal. No external resources are required.
- `scripts/upload.py` sends signed updates over Wi-Fi and checks the restarted board.
- `scripts/prepare.py` generates headers under the ignored build directory and creates the OTA package.

## Wiring

| Carrier (CN7) | Pico W | Notes                                      |
| ------------- | ------ | ------------------------------------------ |
| FILMENT_EN    | GP2    | Active-HIGH (10kΩ internal pull-down)      |
| CLOCK         | GP9    | Not a hardware SCK pin — software SPI only |
| CHIPSELECT    | GP8    | Active-LOW                                 |
| DATA          | GP7    |                                            |
| RESET         | GP6    | Active-LOW                                 |
| GND           | GND    | **Must** be bonded for signals to work     |

**Power the carrier separately**: USB-C or DC005 at 4.5–20 V, ≥ 2 A. The VFD can draw ~1.5 A at full brightness — far more than the Pico can source. Optionally feed the Pico's `VBUS` from the carrier's `+5V OUT` (CN6 pin 8) so one wall-wart powers both.

Warning: the carrier's on-board boost converter generates VHG = 60 V and VHP = 90 V to drive the VFD anode. Don't poke exposed pins while powered.

## Why this isn't a one-line u8g2 constructor

Three hardware/library gotchas combined:

1. **GP1287BI is not in upstream u8g2.** The custom fork in `lib/U8g2` adds a `GP1287AI` driver; the AI and BI share a command set, so the AI driver works for the BI.
2. **LSB-first 8-bit SPI.** The datasheet specifies "DATA: SPI data input, LSB First." u8g2's stock *software* SPI byte drivers are hardcoded MSB-first — only the *hardware* SPI path respects LSB-first via a repurposed `i2c_bus_clock_100kHz == 254` flag. So we supply our own tiny LSB-first byte callback.
3. **GP9 is not a valid RP2040 SCK pin.** Hardware SPI is off the table without rewiring, which is why software SPI is used throughout.

The custom byte callback (~15 lines) plus a direct call to `u8g2_Setup_futaba_vfd_gp1287ai_256x50_f` handles all three.

## Dimming

`setContrast(value)` where value is 0–255. The u8g2 driver internally scales this to the chip's native 10-bit (0–1023) brightness. Default in this template is `128`; raise toward 255 for brighter, drop toward 30 for night use.

## Common symptoms

| Symptom                                   | Likely cause                                                                            |
| ----------------------------------------- | --------------------------------------------------------------------------------------- |
| Totally blank, **no filament glow at all**| Carrier not powered, or GND not bonded to Pico                                          |
| Filament glows but screen stays dark      | Signal issue — check all 5 wires, verify bit order hasn't been changed to MSB           |
| Garbled / scrambled pixels                | Usually bit order wrong; this template is correct (LSB-first)                           |
| Display super faint                       | Normal — VFD filament is faint. Look in a darkened room to see it                       |

## Library

`lib/U8g2/` is the **custom fork from the carrier vendor**. Do not replace it with the PlatformIO registry version of u8g2 — the upstream release does not contain the GP1287 driver.

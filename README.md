# T-Beam D-Star Beacon

Firmware for the LilyGO T-Beam 433 MHz SX1278 board with AXP2101 power management. This project began as OK1CHP's D-Star Beacon and has grown into a PlatformIO-based, stand-alone T-Beam D-Star web gateway for RS-MS1 text, pictures, GPS/D-PRS, native DV text, repeater/simplex operation, and safe AXP2101 battery handling.

This is now a very large enhancement over the original beacon concept. The T-Beam can still behave like a D-Star text and picture radio for RS-MS1A / RS-MS1I over Bluetooth SPP, but it also hosts its own browser UI and REST API so it can be configured and operated directly from a desktop, phone, tablet, or any other decent browser.

Pretty much all of the major changes here were made by extensive, iterative manual testing and Codex. That means lots of bench captures, RF tests, web UI failures, checksum experiments, power-management checks, and practical hardware-in-the-loop debugging rather than a clean-room flash of inspiration.

Massive credit belongs to the original authors and projects listed below. Without OK1CHP's original D-Star Beacon, F4GOH's DSTAR work, DL9RDZ's RDZ_TTGO_SONDE inspiration, RadioLib, XPowersLib, and the wider D-Star reverse-engineering/documentation community, this project and its inspiration would not exist.

Current branch status: RS-MS1 text chat, RS-MS1 picture send/receive, received GPS/D-PRS lists, native DV text configuration, DPRS beaconing, AXP2101 power safety, IO38 manual beaconing, live battery telemetry, and the responsive web interface are working on the `T-BEAM-AXP2101-V1.2` test hardware.

## Default Access

Default local access point:

| Item | Value |
|---|---|
| WiFi SSID | `D-StarBeacon` |
| WiFi password | `D-StarBeacon` |
| Web address | `http://192.168.4.1/` |

There is no separate web username/password. The SSID/password above are the WiFi credentials for the T-Beam's built-in access point.

Changing the built-in AP/captive-portal SSID and password from these defaults is not currently supported. The `WiFi SSID` and `WiFi password` fields on the Config page are for client mode, where the T-Beam joins an existing network and falls back to the built-in AP if it cannot connect.

## Protocol Documentation

The non-voice D-Star and RS-MS1 protocol notes are the main reference for this project:

| Document | Contents |
|---|---|
| [D-Star non-voice data protocol](docs/d-star-nonvoice-data-protocol.md) | RF header fields used here, native DV text, DPRS/GPS strings, RS-MS1 text, RS-MS1 pictures, checksums, examples, and sources. Voice/AMBE is intentionally out of scope. |
| [RS-MS1 Bluetooth SPP protocol](docs/rs-ms1-bluetooth-spp-protocol.md) | Sanitized RS-MS1 text and picture frame grammar, escaping, text checksums, picture control bytes, and examples from bench captures. |
| [RS-MS1A picture format standard](docs/rs-ms1a-picture-format-standard.md) | Picture record bytes, tile checksums, JPEG quality/table selection, attached message/location behavior, and repair/retry semantics. |
| [RS-MS1 protocol handoff, 2026-07-06](docs/rs-ms1a-protocol-handoff-20260706.md) | Concise implementation reference imported from the reverse-engineering lab. |

Raw reverse-engineering captures are not included here because they may contain operator callsigns.

## Technical details and features
* Uses SX127x FSK continuous direct mode with PreambleDetect and SyncAddress on DIO0, DCLK on DIO1, and data on DIO2.
* RX stops after a D-Star ending frame or failed frame-sync receive.
* Decodes D-Star RF headers, native 20-character DV text, DPRS/GPS strings, RS-MS1 text, and RS-MS1 picture app-data.
* Sends DPRS position reports from local GPS or configured manual coordinates.
* Sends and receives RS-MS1 text from the web Messages tab without requiring RS-MS1A / RS-MS1I to be connected.
* Sends and receives RS-MS1 pictures from the web Pictures tab.
* Still bridges direct Bluetooth SPP app traffic for RS-MS1A / RS-MS1I compatibility.
* Browser-side picture TX performs image encoding on the host, uploads one staged binary stream to PSRAM, then the T-Beam keys once and transmits from RAM.
* GPS tab tracks received GPS/D-PRS coordinates and computes distance/bearing when local position is known.
* Config tab covers D-Star, RF, DPRS beaconing, WiFi, battery, and power settings.
* Starts its own hotspot by default. Optional client mode connects to a configured SSID and falls back to the hotspot if connection fails.
* AXP2101 power management is configured explicitly from `config.txt`, with charging disabled by default.
* Battery and power telemetry are visible in the Config page.
* IO38 user button queues a manual DPRS beacon.
* Large chat, picture, web response, and debug buffers use PSRAM when available.

## Credits and license
This repository descends from OK1CHP's D-Star Beacon work and remains heavily indebted to it. The original code, architecture, and proof that this class of board could do useful D-Star work are the foundation.

Additional major thanks:

* Anthony F4GOH for the DSTAR header/Viterbi work and code inspiration.
* DL9RDZ and [RDZ_TTGO_SONDE](https://github.com/dl9rdz/rdz_ttgo_sonde) for configuration and WiFi inspiration.
* Jan Gromes and [RadioLib](https://github.com/jgromes/RadioLib) contributors for the radio abstraction.
* Lewis He and XPowersLib contributors for AXP2101/PMU support.
* The D-Star documentation and reverse-engineering community, including [KB9MWR notes](https://www.qsl.net/kb9mwr/projects/dv/dstar/), [Slow data](https://www.qsl.net/kb9mwr/projects/dv/dstar/Slow%20Data.pdf), [MMDVMHost](https://github.com/g4klx/MMDVMHost), and JARL's D-Star standard.
* Icom/RS-MS1A/RS-MS1I behavior as observed through many manual bench tests, even when the public docs did not answer the question.

The repository includes code under multiple upstream licenses through libraries and inherited work. Project code is distributed under the repository license; see `LICENSE`. If any attribution or license detail is wrong or incomplete, please open an issue or contact the maintainer so it can be fixed.

## OLED screens
### Status screen
<img src="doc/status.png" alt="Standby screen" width="200">

* __RX/TX__ - shows current status 
* __f__ - current receive frequency
* __GPS/gps__ - whether the GPS has a valid fix
* __BT/bt__ - if there is a Bluetooth connection
* __CS__ - own callsign
* __CP__ - companion callsign, also the default target callsign
* __IP__ - current IP address to connect to (192.168.4.1 when in AP mode)
* __ssid__ - WiFi network SSID
* __LA&LO__ - active GPS/manual coordinates
* __beacon in__ - time to next DPRS beacon, or 0 when no usable position is available or beaconing is disabled
* __Batt__ - battery voltage  

### Received screen
<img src="doc/received.png" alt="Received screen" width="200">

* __Cs__ - heard station callsign
* __Cp__ - companion callsign (also target)
* __Rig__ - 4 characters used as RIG id
* __Ds__ - destination callsign
* __Msg__ - native 20-character D-Star DV message
* __f er__ - measured RF frequency error estimate from the received signal
* __to__ - timeout until the status screen returns

## Integrated web page usage
Connect to the IP address shown on the OLED with a browser. In default access-point mode, browse to `http://192.168.4.1/`. The same interface works from a desktop browser, phone, or tablet.

The integrated page has four tabs:

* `Messages` is the default tab. It sends RS-MS1 app-data text and shows a RAM/PSRAM-backed transcript of sent and received RF text. The visible `Destination call sign` field is used as the D-Star `YOUR` call and as the RS-MS1 app-level destination. The `Transmit Text` box is capped at 128 characters.
* `Pictures` receives RS-MS1 pictures tile-by-tile and sends browser-encoded RS-MS1 pictures. For transmit, the browser encodes all tiles in RAM, uploads one binary payload to the T-Beam, and the T-Beam streams it from PSRAM during one RF key-up. For receive, a valid new picture number starts a new image; retries with the same picture number repair missing or corrupt tiles without blanking already-good blocks.
* `GPS` shows local GPS status and a scrollable list of remote GPS/D-PRS coordinates heard on RF. Picture-related coordinate sidebands are de-duplicated by picture number so repeated sideband frames do not spam the list. This tab also saves manual coordinates for fixed-station operation.
* `Config` stores persistent D-Star, RF, DPRS Beacon, WiFi, and Battery and Power settings in `config.txt` on LittleFS.

### Messages tab
<img src="doc/web-messages.png" alt="Messages tab" width="720">

The Messages tab is the normal operator screen for RS-MS1 text. `Destination call sign` is eight visible characters and defaults to `CQCQCQ`. `Transmit Text` sends RS-MS1 app-data text, not the native 20-character DV text. `Fast data text TX` sends that web-originated text using D-Star DV Fast Data for that transmission; when unchecked, the same RS-MS1 payload goes over normal DV app data. The footer reports the actual `RX` and `TX` frequencies in use; when those differ, the UI reports `duplex`.

### Pictures tab
<img src="doc/web-pictures.png" alt="Pictures tab" width="720">

The Pictures tab has independent receive and transmit panes. For transmit, choose or paste an image, set `Destination call sign`, `Picture #`, `Quality`, and `Size`, optionally add an attached message or current GPS position, then press `Send Picture`.

### GPS tab
<img src="doc/web-gps.png" alt="GPS tab" width="720">

The GPS tab shows local GPS status, parser counters, and the remote GPS/D-PRS list. `Use manual coordinates` lets a fixed station beacon known coordinates when the onboard GPS has no usable fix.

### Config tab
<img src="doc/web-config.png" alt="Config tab" width="720">

The Config tab is where D-Star identity/routing, RF frequencies, DPRS beaconing, WiFi client mode, and battery/power settings are saved.

The page source lives at `src/web/index.html`. PlatformIO runs `tools/generate_web_header.py` before compile and emits a `PROGMEM` header so the page is still served from flash by the synchronous Arduino `WebServer` with fixed-size response buffers. This keeps the UI editable outside `main.cpp` without adding LittleFS runtime dependency or heap pressure.

The normal chat UI uses the compact `GET /api/chat` endpoint. Verbose RF/app-data diagnostics remain behind `GET /api/debug`. The Config tab loads `GET /api/config` only when opened. The GPS tab uses `GET /api/gps` for satellites, HDOP, UTC time, parser counters, active coordinates, and the remote coordinate log.

RS-MS1 text is sent as D-Star app data, not as the native 20-character DV message field. Web-composed RS-MS1 text can be transmitted over normal DV app data or D-Star DV Fast Data from the Messages tab. Normal data remains the default for compatibility unless `Web text fast data default` is enabled. The direct Bluetooth RS-MS1 bridge has its own `Bluetooth RS-MS1 fast data TX` setting. Native DV text is configured as `Native DV` on the Config tab and can be test-transmitted with the `Native TX` button.

### Config page field guide
The Config page uses operator-facing field labels. The descriptions below use the same labels shown in the browser.

#### D-Star section
| Web label | Use |
|---|---|
| `My call` | Your D-Star MYCALL, without APRS SSID. |
| `Rig ID` | Four-character MYCALL suffix/module field. |
| `YOUR call` | Default destination / D-Star YOUR field. `CQCQCQ` is typical for simplex/general calls. |
| `RPT1` | Repeater access field. For repeater work, use the local repeater/module call as appropriate for your D-Star routing plan. |
| `RPT2` | Repeater gateway/routing field as appropriate for your D-Star route. |

#### RF section
| Web label | Use |
|---|---|
| `RX MHz` | Receive frequency. In repeater language this is the repeater downlink/output frequency. |
| `TX MHz, 0=simplex` | Actual transmit frequency. In repeater language this is the repeater uplink/input frequency. Set `0.000` for simplex so TX follows RX. |
| `Trim kHz` | Local oscillator/RF trim in kHz. This is not the repeater offset. It is applied to both RX and TX to compensate for SX1278 crystal error. |
| `Power dBm` | SX1278 RF output power setting. |
| `Bluetooth RS-MS1 fast data TX` | Use D-Star DV Fast Data for app data bridged from a phone/tablet connected directly to the T-Beam over Bluetooth SPP. This does not control the web Messages tab. |
| `Web text fast data default` | Default the Messages tab `Fast data text TX` checkbox on for web-originated RS-MS1 text. The per-message checkbox can still be changed before sending. |

Repeater operation uses explicit split frequencies: put the repeater output/downlink in `RX MHz` and the actual repeater input/uplink frequency in `TX MHz, 0=simplex`. For example, a repeater listed as 445.855 MHz downlink with a -5.000 MHz split transmits from this device on 440.855 MHz, so enter `RX MHz=445.855` and `TX MHz, 0=simplex=440.855`. Do not enter `-5.000` anywhere. `TX MHz, 0=simplex` is the actual transmit frequency, not an uplink offset field, and `Trim kHz` is only for oscillator correction.

D-Star DV Fast Data does not raise the RF symbol rate and is separate from D-Star DD mode. It repurposes DV voice-frame capacity for app data, so it can be useful for text/picture data but should be used only when the receiving radio/app path supports it.

#### D-Star repeater and gateway quick settings
D-Star routing can be confusing because the radio header has both RF repeater fields and gateway/routing fields. For operator background, start with your Icom D-Star radio manual, Icom's D-Star information, D-STAR Info, your local repeater's web page, your local club, or an experienced local Elmer.

Common starting points:

| Use case | YOUR call | RPT1 | RPT2 | Notes |
|---|---|---|---|---|
| Direct/simplex | `CQCQCQ` or a station call | `DIRECT` or local convention | `DIRECT` or local convention | Set `TX MHz, 0=simplex` to `0.000` so TX follows `RX MHz`. |
| Local repeater RF access | `CQCQCQ` | Repeater call plus module, e.g. `KM6LVQ B` | Local convention | Use the repeater output in `RX MHz` and actual repeater input in `TX MHz, 0=simplex`. |
| Gateway/Internet routing | Usually `CQCQCQ`, a station call, or a routing command | Repeater call plus module, e.g. `KM6LVQ B` | Repeater gateway, often call plus `G`, e.g. `KM6LVQ G` | Gateway use depends on repeater registration, network, and local rules. |

D-Star callsign fields are eight characters. Many repeater examples show a space before the module or gateway suffix, such as `KM6LVQ B` or `KM6LVQ G`; that suffix is significant. If a repeater listing or club page gives exact RPT1/RPT2 values, use those values.

Useful operator references:

* [Icom D-Star information and radios](https://www.icomjapan.com/lineup/result/?class=4&genre=31)
* [D-STAR Info](http://www.dstarinfo.com/)

#### DPRS Beacon section
| Web label | Use |
|---|---|
| `DPRS` | DPRS/APRS comment text appended to position beacons. |
| `Native DV` | Native 20-character D-Star DV message. This is separate from RS-MS1 chat. |
| `Beacon s` | Automatic DPRS beacon interval in seconds. |
| `APRS SSID` | APRS SSID appended to `My call` for DPRS packets. |
| `APRS symbol` | Two-character APRS symbol table/symbol pair. |
| `Fast data GPS` | Use fast data for GPS/DPRS beacon frames. |

The IO38 user button queues one manual DPRS beacon using the current GPS/manual coordinates. It does not require `Beacon s` to be nonzero.

#### WiFi section
`WiFi mode` can be `Access point` or `Client with AP fallback`. WiFi mode and network changes take effect after reboot. Client mode uses the entered `WiFi SSID`, `WiFi password`, security mode, and DHCP/static TCP/IP settings; if it cannot connect, the firmware falls back to the local access point.

The built-in access point currently always uses `D-StarBeacon` / `D-StarBeacon`. Changing the AP/captive-portal SSID and password from those defaults is not currently supported. The `WiFi SSID` and `WiFi password` fields are for the outside network the T-Beam should join in client mode, not for changing the T-Beam's own fallback AP.

WiFi scanning is intentionally omitted because AP+STA scans caused stability problems during hardware testing.

#### Battery and Power section
This section configures the AXP2101 charger policy and shows live PMU telemetry. It includes `Battery`, `Enable LiPo charge`, `Charge mV`, `Charge mA`, `USB limit mA`, `Warn %`, and `Shutdown %`.

Internal config/API keys still exist for scripting and saved `config.txt` files. The main operator-facing names are the visible web labels above.

The RS-MS1 text payload is framed as `$$Msg,FROM,TO,0011XX` followed by text, a text checksum byte, CR, and NUL. Reserved text/checksum bytes are escaped with the RS-MS1 `EF xx` mechanism. `XX` is generated from the literal `FROM` and `TO` strings as `(0x1A + sum(FROM) + sum(TO)) & 0xFF`; the text checksum is `sum(unescaped_text_bytes) & 0xFF`. The firmware generates these fields automatically and unescapes received payloads before validating checksums. See `docs/rs-ms1-bluetooth-spp-protocol.md` for packet anatomy, examples, DPRS/GPS distinction, escaping edge cases, picture notes, and padding behavior.

The message diagnostics distinguish accepted text, ignored non-text app-data, and malformed RS-MS1 text. Ignored lines can be normal when RF carries unsupported app-data such as pictures or partial non-message data. Malformed text means a `$$Msg` frame failed validation, most often because RF errors changed the address/checksum/payload bytes. Web-composed RS-MS1 text normally sends without extra D-Star fill padding. If a receiver needs additional settling margin, `config.txt` supports advanced `AppDataTxLeadFillFrames` and `AppDataTxTrailFillFrames` settings; both default to `0` and are bounded to `0..64`.

### GPS configuration
The GPS tab reports live GPS health and can save fixed coordinates for situations where the onboard receiver has no position fix:

```
UseManualLocation=false
ManualLatitude=0.000000
ManualLongitude=0.000000
ManualAltitudeFeet=0
```

When manual coordinates are enabled, DPRS beacons use those coordinates. GPS UTC time is still shown when available.

## Message and picture API
The browser UI uses the same endpoints documented here.

`GET /api/chat` returns the compact chat transcript and RF/app-data counters used by the Messages tab. It accepts `after=<id>` to fetch only newer chat entries. Important response fields include `entries[]`, `DestinationCallsign`, `RXFrequency`, `TXFrequency`, `Duplex`, receive counters, `AppDataRxLastKind`, and `AppDataRxLastRaw`.

`POST /api/chat` queues and transmits one RS-MS1 text message. Form fields:

* `DestinationCallsign` - visible destination call sign, max 8 characters.
* `AppMessage` or `Message` - text body.
* `AppPayloadToMode` - optional advanced payload destination mode. The web UI uses `destination`.
* `AppPayloadTo` - optional advanced app-level destination override.
* `AppUseFastData` - optional boolean. If omitted, the saved `useFastWebText` default is used. The web UI sends this explicitly from the `Fast data text TX` checkbox.

The response is the compact chat JSON plus `queued` and optional `error`. `/api/messages` is a compatibility alias for the same compact message path.

`GET /api/picture` returns picture RX/TX state: source, destination, picture number, record byte, dimensions, quality, tile counts, attached message/GPS text, error counters, PSRAM availability, staged TX stream length, and stream limits.

`GET /api/picture/tiles?after=<updateId>&limit=<n>` returns incremental received picture tiles for browser canvas repair. Each tile includes position and JPEG scan payload in hex. The browser supplies the JPEG wrapper implied by the picture record and quality.

`POST /api/picture/tx/upload` uploads one browser-built binary stream of complete RS-MS1 picture frames into PSRAM. Query/form parameters:

* `DestinationCallsign` - destination call sign.
* `PictureNumber` - displayed RS-MS1 picture number, 0..255.
* `UseFastData` - boolean, usually `true` for picture sends.
* `TileCount` - expected tile count.
* `Message` - optional attached picture text.
* `Gps` - optional DPRS/GPS sideband text generated from current GPS.

The upload body is `multipart/form-data` with field `Stream`. `POST /api/picture/tx/start` keys the transmitter once and streams the staged PSRAM picture data. `POST /api/picture/tx/clear` clears the staged picture data. `POST /api/picture/tx` remains as the older per-tile/staging endpoint for compatibility and diagnostics, but the web UI prefers the upload/start path.

### REST API endpoint summary
| Endpoint | Method | Description |
|---|---|---|
| `/` or `/index.html` | GET | Text messaging and configuration web page |
| `/api/config` | GET | Current config plus live PMU/battery telemetry as JSON |
| `/api/config` | POST | Save new config (same as web form submit) |
| `/api/chat` | GET | Lightweight RAM transcript for the Messages tab, plus compact status counters |
| `/api/chat` | POST | Send one RS-MS1 app-data text message and return the updated chat transcript |
| `/api/messages` | GET | Compatibility alias for compact chat JSON |
| `/api/messages` | POST | Compatibility alias for sending one RS-MS1 app-data text message |
| `/api/picture` | GET | Current picture RX/TX state |
| `/api/picture/tiles` | GET | Incremental received picture tile fetch for the browser canvas |
| `/api/picture/tx` | POST | Legacy per-tile/staging picture TX endpoint |
| `/api/picture/tx/upload` | POST | Upload a browser-built picture frame stream into PSRAM |
| `/api/picture/tx/start` | POST | Key once and transmit the staged picture stream |
| `/api/picture/tx/clear` | POST | Clear staged picture TX data |
| `/api/debug` | GET | Verbose RS-MS1 text state, app-data capacity, RF counters, and escaped/hex diagnostics |
| `/api/debug` | POST | Send one RS-MS1 app-data text message and return verbose diagnostics |
| `/api/gps` | GET | Current GPS status, active coordinates, remote GPS list, and manual-coordinate settings |
| `/api/gps` | POST | Save manual-coordinate settings |
| `/api/testtx` | POST | Send one native D-Star DV text transmission with current runtime settings |
| `/api/heap` | GET | Heap diagnostics: `{"free":N,"largest":N,"minFree":N}` |

## Serial console commands
Connect at 115200 baud. The following commands are available:

| Command | Shortcut | Description |
|---|---|---|
| `status` | `s` | Print WiFi, heap/PSRAM, flash/LittleFS, RF, and PMU telemetry |
| `testtx` | `tx` | Send one D-Star text transmission with current runtime settings |
| `reboot` | `r` | Reboot the device |

## Power configuration
This fork targets the LilyGO `T-BEAM-AXP2101-V1.2` 433 MHz board. The AXP2101 charger is disabled by default until `config.txt` explicitly allows a supported LiPo/Li-ion profile:

```
BatteryProfile=no-charge
BatteryChargingEnabled=false
BatteryChargeVoltageMv=4200
BatteryChargeCurrentMa=0
VbusCurrentLimitMa=500
LowBatteryWarnPercent=10
LowBatteryShutdownPercent=5
```

Supported `BatteryProfile` values are:

| Value | Behavior |
|---|---|
| `no-charge` | Battery may be installed, but main-cell charging is disabled. |
| `none` | No battery installed; charging is disabled and the UI reports no battery. |
| `lifepo4` | Monitor-only. Charging is disabled because the AXP2101 exposed target voltages start at 4.0 V. |
| `lipo` | LiPo/Li-ion only. Charging requires `BatteryChargingEnabled=true`, detected battery presence, and a nonzero safe charge current. |

For `lipo`, `BatteryChargeVoltageMv` is limited to 4000, 4100, or 4200 mV, and `BatteryChargeCurrentMa` is rounded down to an AXP2101-supported current up to 1000 mA.

The Config page also reports live AXP2101 telemetry: battery present, battery percentage, battery voltage, USB/VBUS voltage, system voltage, charging/discharging state, charger target voltage, charger current setting, and USB/VBUS current-limit setting. XPowersLib does not expose true measured AXP2101 battery charge/discharge current through the API used here, so displayed current values are configured limits, not measured battery current.

The AXP2101 power key remains a PMU power key. Firmware configures a 4-second long press for shutdown and does not repurpose it as an application button. GPIO IO38 is the active-low user button; pressing it queues one manual DPRS beacon when a usable GPS/manual location is available and the transmitter is not already busy.

## Sending and receiving RS-MS1 data
The Messages tab sends RS-MS1 text. The Pictures tab sends and receives RS-MS1 tiled JPEG pictures. GPS/D-PRS app-data is classified separately from chat and shown in the GPS tab when coordinates are decoded.

## Installation
Use [PlatformIO](https://platformio.org/) for development:
```text
pio run
pio run -t upload
```

Before uploading, configure the callsign and safe power profile in `src/data/config.txt` or use the web Config tab after first boot. The firmware starts in local AP mode by default. Client WiFi mode can be configured later by entering SSID/password/TCP settings manually.

WiFi scanning is intentionally not included because AP+STA scans caused stability problems during hardware testing.

## Hardware requirements
This code is now configured for the LilyGO T-Beam 433MHz SX1278 version with the AXP2101 PMU. Older AXP192/AXP202 T-Beams need a separate PMU implementation. Other ESP32 SX1278 boards could be used too, but check pin assignments, PMU wiring, and charger behavior before connecting a battery.

### Warning
The SX1278 module crystal has random frequency error and drifts with temperature. Measure your board and set `Trim kHz` in the RF section of the web UI. In bench testing, GMSK at 4800 bit/s was generally tolerant of roughly +/- 600 Hz carrier error before AFC, and AFC can help over a wider range, but each module needs verification.

## Project layout
| Path | Purpose |
|---|---|
| `src/main.cpp` | Firmware application, radio control, web routes, PMU handling |
| `src/web/index.html` | Editable browser UI source |
| `tools/generate_web_header.py` | Pre-build HTML-to-PROGMEM generator |
| `include/web_index_generated.h` | Generated web UI header; do not edit by hand |
| `src/rsms1_frames.cpp` | RS-MS1 text frame build/parse logic |
| `src/rsms1_picture.cpp` | RS-MS1 picture frame/tile helpers |
| `src/chat_log.cpp` | RAM/PSRAM chat ring buffer |
| `src/web_json.cpp` | Allocation-conscious JSON output helpers |
| `docs/` | Protocol and release documentation |

## Development notes
* Keep RS-MS1 Bluetooth SPP app protocol separate from D-Star RF DV framing.
* Keep power-management changes conservative; battery safety is not a tuning knob.
* Keep large picture/chat/web buffers in PSRAM when possible.
* Keep raw reverse-engineering captures out of public commits unless operator callsigns and other private data have been scrubbed.
* Prefer browser-side image processing over doing JPEG work on the ESP32.
* Do not use flash as a picture cache.
* Preserve `/api/chat` as the normal UI path and keep verbose diagnostics behind `/api/debug`.

## Notes
* RS-MS1 text messages use `$$Msg,<from>,<to>,0011XX` where `XX` is `(0x1A + sum(from) + sum(to)) & 0xFF`. Text and checksum examples are documented in `docs/rs-ms1-bluetooth-spp-protocol.md`.
* RS-MS1 text payload checksums are `sum(unescaped_text_bytes) & 0xFF`; only observed reserved text/checksum bytes are escaped before `CR NUL`. Do not escape every byte below `0x20`.
* DPRS/GPS app data such as `$$CRC...` is not RS-MS1 text chat and should be classified separately.
* Web-originated RS-MS1 text defaults to no extra D-Star fill-frame padding. Hidden `config.txt` options exist only for receiver compatibility testing.
* RS-MS1 picture frames use `$$Pic,<from>,<to>,<picture_number_hex><check_hex>`, where `check = (0x58 + sum(from) + sum(to) + sum(ascii(picture_number_hex))) & 0xFF`.
* Picture payload records are tiled 16 x 16 JPEG scan payloads with an additive tile checksum: `sum(record + x + y + jpeg_scan_payload) & 0xFF`.
* Picture record bytes select both resolution and quality: `00/01/02` are 160 x 120 at 25/50/75%, `08/09/0A` are 320 x 240, and `10/11/12` are 640 x 480.
* A repeated picture number is treated as a repair/retry for the same image. A valid different picture number starts a new receive image.
* See `docs/d-star-nonvoice-data-protocol.md`, `docs/rs-ms1-bluetooth-spp-protocol.md`, and `docs/rs-ms1a-picture-format-standard.md` for packet examples and implementation details.

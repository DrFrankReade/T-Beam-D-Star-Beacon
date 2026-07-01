# T-Beam D-Star Beacon

V0.1 Text Only release for the LilyGO T-Beam 433 MHz SX1278 board with AXP2101 power management. This fork started from OK1CHP's D-Star Beacon and is built with PlatformIO.

This release is intended as a stable branch point for text-only D-Star app-data work: RS-MS1 text send/receive, native DV text configuration, DPRS/GPS beaconing, AXP2101 power safety, and the lightweight web interface. RS-MS1 picture protocol notes are documented for the next phase, but picture UI/RF transfer is not part of V0.1.

Protocol documentation:

* `docs/d-star-nonvoice-data-protocol.md` - D-Star non-voice data layers, native DV text, DPRS, RS-MS1 text, RS-MS1 picture notes, checksums, examples, and sources.
* `docs/rs-ms1-bluetooth-spp-protocol.md` - detailed RS-MS1 Bluetooth SPP text/picture frame notes from sanitized bench captures.

## Technical details and features
* It uses sx127x FSK Continuous direct Mode, PreambleDetect and SyncAddress on DIO0, Dclk(DIO1) and Data(DIO2)
* RX stop happens after D-Star ending frame or failed receiving frame sync packet.
* Decodes D-Star RF Header, the native 20-character DV message, and D-Star app-data payloads that can be decoded with RS-MS1, D-Rats, or another app.
* Could send DPRS possition report with coordinates from local GPS with configured timeout.
* Web interface is used to send/receive RS-MS1-style app-data text, send native DV text, and configure the transceiver.
* It starts its own hotspot by default. Optional client mode connects to a configured SSID and falls back to the hotspot if connection fails.
* AXP2101 power management is configured explicitly from `config.txt`, with charging disabled by default.

## Licences
My code is available under BSD2. In some parts I was heavily inspired (an euphemism for Ctrl+C&Ctrl+V) by code of others open source projects. Sometimes whole libraries are used which are using other licences (GPL).

For header viterbi&co code from Anthonys F4GOH [DSTAR](https://github.com/f4goh/DSTAR) great work is used with some modification. Anthony also gave me some of his private code for inspiration. Tnx!  The configuration and WiFi code was heavily inspired by DL9RDZ [RDZ_TTGO_SONDE](https://github.com/dl9rdz/rdz_ttgo_sonde) Radio handling is done with user friendly [RadioLib](https://github.com/jgromes/RadioLib)

If you feel your copyrights might be offended, please don't heasitate contacting me. It's shall be fun.

## Sources wisdom
Probably best D-Star info sources:
[kb9mwr](https://www.qsl.net/kb9mwr/projects/dv/dstar/)
[Slow data](https://www.qsl.net/kb9mwr/projects/dv/dstar/Slow%20Data.pdf)
[MMDVMHost](https://github.com/g4klx/MMDVMHost)

# Usage
## Screens
### Status screen
<img src="doc/status.png" alt="Standby screen" width="200">

* __RX/TX__ - shows current status 
* __f__ - current frequency
* __GPS/gps__ - if it has GPS fix
* __BT/bt__ - if there is a Bluetooth connection
* __CS__ - own callsign
* __CP__ - companion callsing (also target callsign)
* __IP__ - current IP address to connect to (192.168.4.1 when in AP mode)
* __ssid__ - used WifiNetwork ssid
* __LA&LO__ - GPS coordinates
* __beacon in__ - time to next beacon, or permanent 0 when there is no GPS or beacon is disabled
* __Batt__ - battery voltage  

### Received screen
<img src="doc/received.png" alt="Received screen" width="200">

* __Cs__ - heard station callsign
* __Cp__ - companion callsign (also target)
* __Rig__ - 4 characters used as RIG id
* __Ds__ - destination callsign
* __Msg__ - D-Star 20 characters message
* __f er__ - frequency offset from the transmitter
* __to__ -  timeout until the Received screen is shown

### Web interface
Connect to the IP address shown on the display with a browser. The default tab is `Messages`; it sends RS-MS1-style app-data text and shows a RAM-backed chat transcript of sent and received text captured from RF, including source/destination callsigns when available, while preserving the Bluetooth RS-MS1 data bridge. Native DV text is configured and test-transmitted from the Config tab.

The page is embedded in firmware and served from flash by the synchronous Arduino `WebServer` with fixed-size response buffers. This avoids the heap fragmentation and connection buildup seen with the previous async web server path. The Config tab stores persistent settings in `config.txt` on the LittleFS filesystem.

The web interface loads normal chat state via the compact `GET /api/chat` endpoint. The larger `GET /api/debug` endpoint remains available for RF/app-data diagnostics, including escaped and hex payload fields. The page only loads the larger config JSON when the Config tab is opened. The GPS tab uses `GET /api/gps` for satellites, HDOP, UTC time, parser counters, and active coordinates.

For repeater operation, set `QRT` to the receive/downlink frequency and `TxQRT` to the transmit/uplink frequency. Leave `TxQRT=0.000` for simplex. `Offset` remains a kHz oscillator/AFC trim and is applied to both RX and TX.

RS-MS1 text is sent as D-Star app data, not as the native 20-character DV message field. The web input is capped at 128 characters to match the app behavior. Web-composed RS-MS1 text is transmitted over normal DV slow app data for receiver compatibility; the direct Bluetooth RS-MS1 bridge still follows the configured fast-data setting. The Messages tab uses the visible destination call sign as both the RF `YOUR` callsign and the RS-MS1 app-level `TO` field.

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

#### REST API endpoints
| Endpoint | Method | Description |
|---|---|---|
| `/` or `/index.html` | GET | Text messaging and configuration web page |
| `/api/config` | GET | Current config as JSON |
| `/api/config` | POST | Save new config (same as web form submit) |
| `/api/chat` | GET | Lightweight RAM transcript for the Messages tab, plus compact status counters |
| `/api/chat` | POST | Send one RS-MS1 app-data text message and return the updated chat transcript |
| `/api/messages` | GET | Compatibility alias for compact chat JSON |
| `/api/messages` | POST | Compatibility alias for sending one RS-MS1 app-data text message |
| `/api/debug` | GET | Verbose RS-MS1 text state, app-data capacity, RF counters, and escaped/hex diagnostics |
| `/api/debug` | POST | Send one RS-MS1 app-data text message and return verbose diagnostics |
| `/api/gps` | GET | Current GPS status, active coordinates, and manual-coordinate settings |
| `/api/gps` | POST | Save manual-coordinate settings |
| `/api/testtx` | POST | Send one native D-Star DV text transmission with current runtime settings |
| `/api/heap` | GET | Heap diagnostics: `{"free":N,"largest":N,"minFree":N}` |

### Serial console commands
Connect at 115200 baud. The following commands are available:

| Command | Shortcut | Description |
|---|---|---|
| `status` | `s` | Print WiFi mode, SSID, IP address, RSSI and heap statistics |
| `testtx` | `tx` | Send one D-Star text transmission with current runtime settings |
| `reboot` | `r` | Reboot the device |

### Power configuration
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

### Sending and receiving text messages
V0.1 focuses on RS-MS1 text. Picture framing is documented for future work in `docs/d-star-nonvoice-data-protocol.md`.

# Installation
Use [PlatformIO](https://platformio.org/) for development:
```text
pio run
pio run -t upload
```

Before uploading, configure the callsign and safe power profile in `src/data/config.txt` or use the web Config tab after first boot. The firmware starts in local AP mode by default. Client WiFi mode can be configured later by entering SSID/password/TCP settings manually.

WiFi scanning is intentionally not included in V0.1 because it caused AP stability problems during hardware testing.

## HW requirement
This code is now configured for the LilyGO T-Beam 433MHz SX1278 version with the AXP2101 PMU. Older AXP192/AXP202 T-Beams need a separate PMU implementation. Other ESP32 SX1278 boards could be used too, but check pin assignments, PMU wiring, and charger behavior before connecting a battery.

### Warning
XTAL on board the SX1278 transceiver module has a random frequency offset which driffts with temperature! The offset could be measured by sending CW and tuning an SDR receiver into that frequency. (Note that CW mode at most radios has an tone offset like 600Hz) From my experience with SX1278 modules and IC-705 TRX
works GMSK at 4800bits/s fine at +/- 600Hz offset from the carrier frequency. With AFC (automatic frequency correction) enabled set to this works fine to +/- 12kHz! Don't forget setting our frequency offset in web gui.

**I have currenty 4 modules and they are up to 4kHz off frequency!**

## TODO and also features
* <del> Encode possition from on board GPS
* <del> Decode D-Star header
* <del> Decode GPS coord?
* <del> Send same data to serial and BT as IC-705 does (images, text messages)
* <del> Unite transmitter with receiver into transceiver
* <del> Use SX1278 AFC (automatic frequency correction) to correct XTAL offset and thermal drifft
* <del> Web interface for setting
    * <del>Callsign
    * <del>D-Star message
    * <del>DPRS - message
    * <del>DPRS - symbol
    * <del>beacon period
* <del> Use D-Star sync frame to get into receive stream (low prio)
   * <del> Using for sync in RX DV fast data
   * <del> Not possible to start RX without preamble and prefix (SX1278 allows just one prefix)   
* <del> Implement support for DV fast data - IC-705 sometimes switches to them even when turned off (SW Bug?)
   * <del> RX
   * <del> TX
     * <del> Configuration  enable fast data, enable fast GPS
     * <del> encode and send
* <del>Implement setting RF offset with suggestion from the last AGC run
* <del>Show when the beacon is running with time to next TX
* <del>Show GPS coordinates in web and maybe display

## Notes
* RS-MS1 text messages use `$$Msg,<from>,<to>,0011XX` where `XX` is `(0x1A + sum(from) + sum(to)) & 0xFF`. Text and checksum examples are documented in `docs/rs-ms1-bluetooth-spp-protocol.md`.
* RS-MS1 text payload checksums are `sum(unescaped_text_bytes) & 0xFF`; only observed reserved text/checksum bytes are escaped before `CR NUL`. Do not escape every byte below `0x20`.
* DPRS/GPS app data such as `$$CRC...` is not RS-MS1 text chat and should be classified separately.
* Web-originated RS-MS1 text defaults to no extra D-Star fill-frame padding. Hidden `config.txt` options exist only for receiver compatibility testing.
* RS-MS1 picture frames use `$$Pic,<from>,<to>,<sequence><check>` where `check = sequence + 0x7C + sum(from) + sum(to)`.
* Picture payload records are tiled 16 x 16 JPEG scan payloads with an additive tile checksum. See `docs/rs-ms1-bluetooth-spp-protocol.md`.
 
* There are probably two types of image sending. 
 * When is the image sent from RS-MS1 -> IC705 -> ESP32 -> RS-MS1 then it works.
 * Sending from IC-705 when PTT is pressed (together with voice) works fine as well.
 * Sending whole image from IC-705 does not work. It sens for me unknown data (is that maybe DV Fast):
```U0x85, 0x24, 0x24, u0x83, 0x43, 0x52, 
U0x85, 0x31, 0x46, u0x83, 0x34, 0x44, 
U0x85, 0x4F, 0x4B, u0x83, 0x31, 0x43, 
U0x85, 0x50, 0x2D, u0x83, 0x31, 0x3E, 
U0x85, 0x50, 0x49, u0x83, 0x37, 0x30, 
U0x85, 0x2C, 0x44, u0x83, 0x53, 0x54, 
U0x94, 0x52, 0x2A, u0x83, 0x3A, 0x21, 
U0x94, 0x33, 0x45, u0x83, 0x2D, 0x2F,
U0x94, 0x77, 0x69, u0x83, 0x74, 0x68, 
U0x94, 0x31, 0x43, u0x83, 0x48, 0x50, 
U0x8C, 0x83, 0x39, u0x83, 0xE2, 0x9A, 
```

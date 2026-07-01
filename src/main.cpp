#include <Arduino.h>
#include <SSD1306Wire.h>
#include <RadioLib.h>
#include <TinyGPS++.h>
#include <BluetoothSerial.h>
#include <pins_arduino.h>
#include <Streaming.h>
#include <XPowersLib.h>
#include <SPI.h>
#include <DSTAR.h>
#include <DStarDV.h>
#include <Scrambler.h>
#include <BitSlicer.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Wire.h>
#include <NoOut.h>
#include <math.h>
#include "esp_bt.h"  // for esp_bt_mem_release
#include "esp_heap_caps.h"
#include "chat_log.h"
#include "rsms1_frames.h"
#include "web_json.h"

#ifndef LORA_IO1
#define LORA_IO1 LORA_D1 //With board = ttgo-lora32-v21 is the port id different!
#endif
#ifndef LORA_IO2
#define LORA_IO2 LORA_D2
#endif

#if 0
//Old T-Beam with switch
#define GPS_TX 12
#define GPS_RX 15
#else
//T-Beam with PMU soft switch
#define GPS_TX 34
#define GPS_RX 12
#endif
SX1278 radio = new Module(LORA_CS, LORA_IRQ, LORA_RST, LORA_IO1);
MorseClient morse(&radio);
SSD1306Wire display(0x3c, SDA, SCL, GEOMETRY_128_64);
TinyGPSPlus gps;
auto gpsSerial = Serial1;
BluetoothSerial serialBT;
XPowersAXP2101 axp2101;
XPowersLibInterface* power = &axp2101;
bool isPmuReady{false};
bool isRadioReady{false};
WebServer server(80);

static const char HTML_INDEX[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8><title>T-Beam D-Star Beacon</title><style>
body{font:15px Arial;margin:10px;max-width:820px;color:#111}button,input,select,textarea{font:inherit}button{margin:4px 4px 4px 0}label{display:block}input,select,textarea{width:100%;box-sizing:border-box;margin:2px 0 7px;padding:5px}input[type=checkbox]{width:auto}textarea{height:7em}fieldset{border:1px solid #bbb;margin:10px 0;padding:8px}legend{font-weight:bold}.p{display:none}.on{display:block}.g{display:grid;grid-template-columns:1fr 1fr;gap:6px 10px}.s,.note{color:#333;white-space:pre-line}.note{font-size:13px;margin:2px 0 7px}.chat{height:48vh;min-height:260px;overflow:auto;border:1px solid #bbb;background:#fafafa;padding:7px}.b{max-width:78%;margin:5px 0;padding:6px 8px;border-radius:6px;white-space:pre-wrap;overflow-wrap:anywhere}.rxm{background:#e9eef5;margin-right:auto}.txm{background:#e7f3e7;margin-left:auto}.meta{font-size:12px;color:#555;margin-bottom:2px}.empty{color:#666;padding:8px}.dest,.sendrow{display:flex;gap:8px;align-items:center}.dest{margin-top:7px}.dest label{margin:0}.dest input{width:8.5em;margin:0}.sendrow{align-items:stretch}.sendrow label{flex:1}.sendrow button{width:auto;min-width:76px;padding:6px 12px}.msg{height:4.2em}.foot{margin-top:4px}@media(max-width:620px){.g{display:block}.sendrow{display:flex}.dest{flex-wrap:wrap}.b{max-width:92%}}
</style></head><body><h2>T-Beam D-Star Beacon</h2><button id=mb onclick="tab('m')">Messages</button><button id=gb onclick="tab('g')">GPS</button><button id=cb onclick="tab('c')">Config</button>
<section id=m class=p><form id=mf><input type=hidden name=AppPayloadToMode value=destination><div id=cl class=chat></div><div class=dest><label for=dc>Destination call sign</label><input id=dc name=DestinationCallsign maxlength=8 autocomplete=off autocapitalize=characters></div><div class=sendrow><label>Transmit Text<textarea class=msg name=AppMessage maxlength=128></textarea></label><button id=sb>Send</button></div><div><span id=cc class=s>0/128</span> <span id=ms class=s></span></div><div id=rt class="s foot"></div></form></section>
<section id=g class=p><form id=gf><div id=gs class=s></div><div class=g><label><input name=UseManualLocation type=checkbox> Use manual coordinates</label><span></span><label>Latitude<input name=ManualLatitude type=number step=.000001 min=-90 max=90></label><label>Longitude<input name=ManualLongitude type=number step=.000001 min=-180 max=180></label><label>Altitude ft<input name=ManualAltitudeFeet type=number step=1></label></div><button>Save GPS</button><span id=gpss class=s></span></form></section>
<section id=c class=p><form id=cf><input type=hidden name=_form value=1>
<fieldset><legend>D-Star</legend><div class=g><label>My call<input name=Callsign maxlength=8></label><label>Rig ID<input name=RigId maxlength=4></label><label>YOUR call<input name=Companion maxlength=8></label><label>RPT1<input name=Repeater maxlength=8></label><label>RPT2<input name=Destination maxlength=8></label></div></fieldset>
<fieldset><legend>RF</legend><div class=g><label>RX MHz<input name=QRT></label><label>TX MHz, 0=simplex<input name=TxQRT></label><label>Trim kHz<input name=Offset type=number step=.001></label><label>Power dBm<input name=PWR type=number min=2 max=17></label><label><input name=useFastData type=checkbox> Fast data TX</label></div></fieldset>
<fieldset><legend>DPRS Beacon</legend><div class=g><label>DPRS<input name=dprsMsg maxlength=67></label><label>Native DV<input name=dStarMsg maxlength=20></label><label>Beacon s<input name=BeaconInterval type=number></label><label>APRS SSID<input name=Suffix type=number min=0 max=15></label><label>APRS symbol<input name=aprsSymbol maxlength=2></label><label><input name=useFastGPS type=checkbox> Fast data GPS</label></div></fieldset>
<fieldset><legend>WiFi</legend><div class=note>WiFi mode and network changes take effect after reboot. Client mode uses the SSID entered here and falls back to the local access point if it cannot connect.</div><div class=g><label>WiFi mode<select name=WifiMode><option value=ap>Access point</option><option value=client>Client with AP fallback</option></select></label><label>WiFi SSID<input name=WifiSsid maxlength=32></label><label>WiFi password<input name=WifiPassword type=password maxlength=64 placeholder="leave blank to keep current"></label><label>WiFi security<select name=WifiSecurity><option value=wpa2>WPA/WPA2 Personal</option><option value=open>Open</option></select></label><label><input name=WifiDhcp type=checkbox> Use DHCP</label><label>Static IP<input name=WifiStaticIp placeholder="192.168.1.50"></label><label>Gateway<input name=WifiGateway placeholder="192.168.1.1"></label><label>Subnet<input name=WifiSubnet placeholder="255.255.255.0"></label><label>DNS<input name=WifiDns placeholder="192.168.1.1"></label></div></fieldset>
<fieldset><legend>Battery and Power</legend><div class=g><label>Battery<select name=BatteryProfile><option value=no-charge>No charging</option><option value=none>No battery</option><option value=lifepo4>LiFePO4 monitor</option><option value=lipo>LiPo/Li-ion</option></select></label><label><input name=BatteryChargingEnabled type=checkbox> Enable LiPo charge</label><label>Charge mV<select name=BatteryChargeVoltageMv><option>4000</option><option>4100</option><option>4200</option></select></label><label>Charge mA<input name=BatteryChargeCurrentMa type=number min=0 max=1000 step=25></label><label>USB limit mA<input name=VbusCurrentLimitMa type=number min=100 max=2000 step=100></label><label>Warn %<input name=LowBatteryWarnPercent type=number min=5 max=20></label><label>Shutdown %<input name=LowBatteryShutdownPercent type=number min=0 max=15></label></div><div id=ps class=s></div></fieldset>
<button>Save</button><button type=button onclick=tt()>Native TX</button><span id=cs class=s></span></form></section><script>
let D=document,T=0,L=0,G=0,W0={},B=[],MI=0,LP=0,F=x=>D.getElementById(x),N=x=>D.getElementsByName(x)[0];function tab(x){['m','g','c'].forEach(y=>F(y).className='p '+(x==y?'on':''));F('mb').disabled=x=='m';F('gb').disabled=x=='g';F('cb').disabled=x=='c';if(x=='c')lc();if(x=='g')lg()}function v(n,x){let e=N(n);if(e)e.value=x==null?'':x}function ch(n,x){let e=N(n);if(e)e.checked=!!x}
function E(s){return String(s==null?'':s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}function cc(){F('cc').textContent=(N('AppMessage').value.length||0)+'/128'}
function wifiChanged(){return ['WifiMode','WifiSsid','WifiSecurity','WifiStaticIp','WifiGateway','WifiSubnet','WifiDns'].some(k=>(N(k).value||'')!=(W0[k]||''))||N('WifiDhcp').checked!=!!W0.WifiDhcp}
function fill(c){['Callsign','RigId','Companion','Repeater','Destination','QRT','TxQRT','Offset','PWR','dStarMsg','dprsMsg','BeaconInterval','Suffix','aprsSymbol','WifiMode','WifiSsid','WifiSecurity','WifiStaticIp','WifiGateway','WifiSubnet','WifiDns','BatteryChargeCurrentMa','VbusCurrentLimitMa','LowBatteryWarnPercent','LowBatteryShutdownPercent'].forEach(k=>v(k,c[k]));v('WifiPassword','');N('WifiPassword').placeholder=c.WifiPasswordSet?'leave blank to keep current':'not set';v('BatteryProfile',c.BatteryProfile||'no-charge');v('BatteryChargeVoltageMv',c.BatteryChargeVoltageMv||4200);ch('useFastData',c.useFastData);ch('useFastGPS',c.useFastGPS);ch('WifiDhcp',c.WifiDhcp!==false);ch('BatteryChargingEnabled',c.BatteryChargingEnabled);F('ps').textContent=(c.PowerStatus||'')+(c.PowerChargerEnabled?' charger enabled':(c.PowerDisableReason?' charger off: '+c.PowerDisableReason:''));W0={WifiMode:c.WifiMode||'ap',WifiSsid:c.WifiSsid||'',WifiSecurity:c.WifiSecurity||'wpa2',WifiDhcp:c.WifiDhcp!==false,WifiStaticIp:c.WifiStaticIp||'',WifiGateway:c.WifiGateway||'',WifiSubnet:c.WifiSubnet||'255.255.255.0',WifiDns:c.WifiDns||''};if(!T){v('DestinationCallsign',c.Companion||'CQCQCQ')}}async function lc(){let r=await fetch('/api/config');fill(await r.json());L=1}
function fg(g){ch('UseManualLocation',g.UseManualLocation);v('ManualLatitude',g.ManualLatitude);v('ManualLongitude',g.ManualLongitude);v('ManualAltitudeFeet',g.ManualAltitudeFeet);F('gs').textContent='Active '+(g.ActiveLocationSource||'none')+': '+(g.ActiveLatitude||'0')+', '+(g.ActiveLongitude||'0')+' alt '+(g.ActiveAltitudeFeet||0)+' ft\nGPS sats '+(g.Satellites||0)+' HDOP '+(g.HDOP||'?')+' fix '+(g.GpsLocationValid?'yes':'no')+' age '+(g.GpsLocationAgeMs||-1)+' ms\nUTC '+((g.UtcDate||'')+' '+(g.UtcTime||'')).trim()+'\nNMEA chars '+(g.CharsProcessed||0)+' sentences '+(g.SentencesWithFix||0)+' bad '+(g.FailedChecksum||0)}
async function lg(){let r=await fetch('/api/gps');fg(await r.json());G=1}
function cu(){return '/api/chat?after='+MI}function mt(e){let t=e.t?e.t+' - ':'';let s=e.status&&e.status!='queued'?' '+e.status:'';return t+(e.dir=='tx'?'To: ':'From: ')+(e.call||'')+s}
function rc(m){if((m.NewestChatId||0)<MI){MI=0;B=[];return}let b=F('cl'),stick=b.scrollHeight-b.scrollTop-b.clientHeight<28,a=m.LastAppReceivedMillis?Math.max(0,Math.round(((m.NowMillis||0)-m.LastAppReceivedMillis)/1000))+'s ago':'none',rows=m.entries||[];if((m.AfterId||0)==0)B=[];rows.forEach(e=>{if(e.id>MI)MI=e.id;B.push(e)});let max=m.ChatCapacity||256;if(B.length>max)B=B.slice(B.length-max);b.innerHTML=B.length?B.map(e=>'<div class="b '+(e.dir=='tx'?'txm':'rxm')+'"><div class=meta>'+E(mt(e))+'</div><div>'+E(e.text||'')+'</div></div>').join(''):'<div class=empty>No messages</div>';if(stick)b.scrollTop=b.scrollHeight;let raw=m.AppDataRxLastRaw?('\nlast raw '+(m.AppDataRxLastKind||'?')+': '+m.AppDataRxLastRaw):'';F('rt').textContent='RX '+(m.RXFrequency||'?')+' / TX '+(m.TXFrequency||'?')+' MHz '+(m.Duplex?'duplex':'simplex')+', max '+(m.MaxChars||128)+' chars\nlast text '+a+', msg '+(m.AppReceivedCount||0)+', raw '+(m.AppDataRxLineCount||0)+', other '+(m.AppDataRxNonTextLineCount||0)+', bad '+(m.AppDataRxRejectedLineCount||0)+', ignored '+(m.AppDataRxIgnoredLineCount||0)+', pending '+(m.AppDataRxPendingLen||0)+raw;if(!T)v('DestinationCallsign',m.DestinationCallsign||'CQCQCQ');cc()}
async function lm(){if(LP)return;LP=1;try{let r=await fetch(cu());rc(await r.json())}catch(e){}LP=0}
async function post(f,u,s){F(s).textContent='working';let r=await fetch(u,{method:'POST',body:new URLSearchParams(new FormData(F(f)))}),j={};try{j=await r.json()}catch(e){}F(s).textContent=r.ok?(j.queued===false?'not queued':'ok'):'failed';return j}F('mf').onsubmit=async e=>{e.preventDefault();let ta=N('AppMessage'),st=F('ms'),btn=F('sb');if(!ta.value.trim()){st.textContent='empty';return}btn.disabled=true;st.textContent='sending';try{let r=await fetch(cu(),{method:'POST',body:new URLSearchParams(new FormData(F('mf')))}),j={};try{j=await r.json()}catch(x){}if(r.ok&&j.queued){ta.value='';T=0;st.textContent=''}else st.textContent=j.error||'not sent';if(j.entries)rc(j);else lm()}catch(x){st.textContent='failed'}btn.disabled=false;cc()};F('cf').onsubmit=async e=>{e.preventDefault();if(!L)await lc();let wc=wifiChanged(),j=await post('cf','/api/config','cs');if(j.Callsign)fill(j);if(wc)F('cs').textContent='saved; reboot to apply WiFi'};F('gf').onsubmit=async e=>{e.preventDefault();let fd=new FormData(F('gf'));fd.set('UseManualLocation',N('UseManualLocation').checked?'true':'false');F('gpss').textContent='saving';let r=await fetch('/api/gps',{method:'POST',body:new URLSearchParams(fd)});F('gpss').textContent=r.ok?'saved':'save failed';fg(await r.json())};F('mf').oninput=()=>{T=1;cc()};N('AppMessage').onkeydown=e=>{if(e.key=='Enter'){e.preventDefault();F('mf').requestSubmit()}};async function tt(){await fetch('/api/testtx',{method:'POST'});F('cs').textContent='TX requested'}tab('m');lm();setInterval(lm,1000);setInterval(()=>{if(F('g').className.indexOf('on')>0)lg()},5000);
</script></body></html>)HTML";

static constexpr uint16_t RX_SCREEN_TIMEOUT_SECONDS{10};
uint16_t m_RXDataShownSeconds{0};
bool m_isRxOrTxActive{false};

static constexpr uint QUEUE_SIZE{160};
QueueHandle_t txQueue;
static constexpr uint16_t RSMS1A_WEB_TEXT_MAX{128};
static constexpr uint16_t RSMS1A_RX_BUFFER_SIZE{512};
static constexpr uint8_t RSMS1A_RX_HISTORY_COUNT{12};
static constexpr uint16_t RSMS1A_RX_HISTORY_LINE_SIZE{176};
static constexpr uint16_t RSMS1A_CHAT_HISTORY_FALLBACK_COUNT{8};
static constexpr uint16_t RSMS1A_CHAT_HISTORY_PSRAM_COUNT{256};
static constexpr uint16_t RSMS1A_DEBUG_ESCAPED_SIZE{1024};
static constexpr uint16_t RSMS1A_DEBUG_HEX_SIZE{1536};
static constexpr uint16_t RSMS1A_DEBUG_ESCAPED_FALLBACK_SIZE{160};
static constexpr uint16_t RSMS1A_DEBUG_HEX_FALLBACK_SIZE{240};
static constexpr uint8_t RSMS1A_WEB_TX_DEFAULT_LEAD_FILL_FRAMES{0};
static constexpr uint8_t RSMS1A_WEB_TX_DEFAULT_TRAIL_FILL_FRAMES{0};
static constexpr uint8_t RSMS1A_WEB_TX_MAX_FILL_FRAMES{64};
static constexpr uint16_t RSMS1A_RX_LINE_IDLE_TIMEOUT_MS{750};
// Conservative firmware lockout: do not use the T-Beam as a recovery charger
// for a deeply discharged LiPo/Li-ion cell.
static constexpr uint16_t LIPO_CHARGE_MIN_MV{3000};
static constexpr uint16_t LIPO_CHARGE_MAX_MV{4250};
char m_rsMs1aRxRaw[RSMS1A_RX_BUFFER_SIZE]{0};
char m_rsMs1aRxText[RSMS1A_RX_BUFFER_SIZE]{0};
char m_rsMs1aRxLine[RSMS1A_RX_BUFFER_SIZE]{0};
char m_rsMs1aRxSource[9]{0};
char m_rsMs1aRxControl[7]{"001100"};
char m_lastRxCallsign[9]{0};
char m_rsMs1aRxHistory[RSMS1A_RX_HISTORY_COUNT][RSMS1A_RX_HISTORY_LINE_SIZE]{};
char m_rsMs1aTxText[RSMS1A_WEB_TEXT_MAX + 1]{0};
uint8_t m_rsMs1aTxBuffer[RSMS1A_WEB_TEXT_MAX * 2 + 96]{0};
char m_appDataRxLastEscapedFallback[RSMS1A_DEBUG_ESCAPED_FALLBACK_SIZE]{0};
char m_appDataRxLastHexFallback[RSMS1A_DEBUG_HEX_FALLBACK_SIZE]{0};
char m_appDataRxLastKind[18]{0};
char m_appDataRxLastIgnoredReason[40]{0};
char m_appDataRxLastMalformedReason[40]{0};
char m_appDataTxEscapedFallback[RSMS1A_DEBUG_ESCAPED_FALLBACK_SIZE]{0};
char m_appDataTxHexFallback[RSMS1A_DEBUG_HEX_FALLBACK_SIZE]{0};
char* m_appDataRxLastEscaped{m_appDataRxLastEscapedFallback};
char* m_appDataRxLastHex{m_appDataRxLastHexFallback};
char* m_appDataTxEscaped{m_appDataTxEscapedFallback};
char* m_appDataTxHex{m_appDataTxHexFallback};
size_t m_appDataRxLastEscapedSize{sizeof(m_appDataRxLastEscapedFallback)};
size_t m_appDataRxLastHexSize{sizeof(m_appDataRxLastHexFallback)};
size_t m_appDataTxEscapedSize{sizeof(m_appDataTxEscapedFallback)};
size_t m_appDataTxHexSize{sizeof(m_appDataTxHexFallback)};
char m_appDataTxPayloadTo[9]{0};
char m_appDataTxPayloadToMode[13]{"default"};
char m_lastPowerDisableReason[40]{"not-applied"};
bool m_appDataTxFast{false};
bool m_effectiveBatteryChargingAllowed{false};
uint16_t m_rsMs1aRxLinePos{0};
uint16_t m_appDataRxLastLen{0};
uint16_t m_appDataRxLastIgnoredLen{0};
uint16_t m_appDataRxLastMalformedLen{0};
uint16_t m_appDataTxLen{0};
uint8_t m_rsMs1aRxHistorySize{0};
uint32_t m_lastRsMs1aRxMillis{0};
uint32_t m_rsMs1aRxCount{0};
uint32_t m_appDataRxByteCount{0};
uint32_t m_appDataRxLineCount{0};
uint32_t m_appDataRxRejectedLineCount{0};
uint32_t m_appDataRxIgnoredLineCount{0};
uint32_t m_appDataRxNonTextLineCount{0};
uint32_t m_lastAppDataRxByteMillis{0};
uint32_t m_lastAnyAppDataRxMillis{0};

ChatLogEntry* m_rsMs1aChatHistoryFallback{nullptr};
ChatLog m_rsMs1aChatLog;

void captureRsMs1aByte(uint8_t ch);

class BluetoothTeeStream : public Stream
{
public:
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override { serialBT.flush(); }
    size_t write(uint8_t ch) override
    {
        captureRsMs1aByte(ch);
        if(serialBT.connected())
        {
            return serialBT.write(ch);
        }
        return 1;
    }
    size_t write(const uint8_t* buffer, size_t size) override
    {
        for(size_t i = 0; i < size; i++)
        {
            captureRsMs1aByte(buffer[i]);
        }
        if(serialBT.connected())
        {
            return serialBT.write(buffer, size);
        }
        return size;
    }
};

BluetoothTeeStream appDataOutput;

bool checkLoraState(int state)
{
    if(state != RADIOLIB_ERR_NONE)
    {
        Serial.print(F("failed, code "));
        Serial.println(state);
        isRadioReady = false;
        return false;
    }
    return true;
}

struct BeaconConfig
{
    String ipaddr{"0.0.0.0"};
    String callsign{"MY0CALL"};
    String rigId{"ID52"};
    String destination{"DIRECT"};
    String repeater{"DIRECT"};
    String companion{"CQCQCQ"};
    String callsignSuffix{"1"};
    String dStarMsg{"D-Star Beacon"};
    String dprsMsg{"ESP32 D-Star Beacon"};
    float qrt{434.800f};
    float txQrt{0.0f};
    float offset{0.0f};
    uint beaconInterval{0};
    uint8_t txPower{5};
    String aprsSymbol{"/["};
    bool isFastDataEnabled{false};
    bool isFastGPSEnabled{false};
    bool useManualLocation{false};
    double manualLatitude{0.0};
    double manualLongitude{0.0};
    int manualAltitudeFeet{0};
    String wifiMode{"ap"};
    String wifiSsid{""};
    String wifiPassword{""};
    String wifiSecurity{"wpa2"};
    bool wifiDhcp{true};
    String wifiStaticIp{""};
    String wifiGateway{""};
    String wifiSubnet{"255.255.255.0"};
    String wifiDns{""};
    uint8_t appDataTxLeadFillFrames{RSMS1A_WEB_TX_DEFAULT_LEAD_FILL_FRAMES};
    uint8_t appDataTxTrailFillFrames{RSMS1A_WEB_TX_DEFAULT_TRAIL_FILL_FRAMES};
    String batteryProfile{"no-charge"};
    bool batteryChargingEnabled{false};
    uint16_t batteryChargeVoltageMv{4200};
    uint16_t batteryChargeCurrentMa{0};
    uint16_t vbusCurrentLimitMa{500};
    uint8_t lowBatteryWarnPercent{10};
    uint8_t lowBatteryShutdownPercent{5};
};

BeaconConfig config;

static constexpr float MIN_433_FREQ_MHZ{420.0f};
static constexpr float MAX_433_FREQ_MHZ{450.0f};
static constexpr float MAX_FREQ_OFFSET_KHZ{25.0f};
static constexpr double MIN_LATITUDE{-90.0};
static constexpr double MAX_LATITUDE{90.0};
static constexpr double MIN_LONGITUDE{-180.0};
static constexpr double MAX_LONGITUDE{180.0};

bool isValidRadioFrequencyMHz(float frequency)
{
    return frequency >= MIN_433_FREQ_MHZ && frequency <= MAX_433_FREQ_MHZ;
}

float receiveFrequencyMHz(const BeaconConfig& cfg = config)
{
    return cfg.qrt + cfg.offset / 1000.0f;
}

float transmitBaseFrequencyMHz(const BeaconConfig& cfg = config)
{
    return cfg.txQrt > 0.0f ? cfg.txQrt : cfg.qrt;
}

float transmitFrequencyMHz(const BeaconConfig& cfg = config)
{
    return transmitBaseFrequencyMHz(cfg) + cfg.offset / 1000.0f;
}

bool isDuplexEnabled(const BeaconConfig& cfg = config)
{
    return cfg.txQrt > 0.0f && fabs(cfg.txQrt - cfg.qrt) >= 0.001f;
}

bool hasManualLocation(const BeaconConfig& cfg = config)
{
    return cfg.useManualLocation &&
           cfg.manualLatitude >= MIN_LATITUDE &&
           cfg.manualLatitude <= MAX_LATITUDE &&
           cfg.manualLongitude >= MIN_LONGITUDE &&
           cfg.manualLongitude <= MAX_LONGITUDE;
}

bool hasUsableLocation()
{
    return hasManualLocation() || gps.location.isValid();
}

double activeLatitude()
{
    return hasManualLocation() ? config.manualLatitude : gps.location.lat();
}

double activeLongitude()
{
    return hasManualLocation() ? config.manualLongitude : gps.location.lng();
}

int activeAltitudeFeet()
{
    return hasManualLocation() ? config.manualAltitudeFeet : static_cast<int>(gps.altitude.feet());
}

String activeLocationSource()
{
    if(hasManualLocation())
    {
        return "manual";
    }
    return gps.location.isValid() ? "gps" : "none";
}

String normalizeBatteryProfile(String profile)
{
    profile.trim();
    profile.toLowerCase();
    profile.replace("_", "-");
    profile.replace(" ", "");

    if(profile == "none" || profile == "absent" || profile == "no-battery")
    {
        return "none";
    }
    if(profile == "off" || profile == "disabled" || profile == "nocharge" || profile == "no-charge")
    {
        return "no-charge";
    }
    if(profile == "lifepo4" || profile == "life" || profile == "lfp")
    {
        return "lifepo4";
    }
    if(profile == "lipo" || profile == "li-po" || profile == "liion" || profile == "li-ion" || profile == "lion")
    {
        return "lipo";
    }
    Serial << "Unsupported BatteryProfile '" << profile << "', forcing no-charge" << endl;
    return "no-charge";
}

bool parseBoolValue(String value, bool fallback)
{
    value.trim();
    value.toLowerCase();
    if(value == "1" || value == "true" || value == "yes" || value == "on")
    {
        return true;
    }
    if(value == "0" || value == "false" || value == "no" || value == "off")
    {
        return false;
    }
    return fallback;
}

uint16_t safeChargeVoltageMv(uint16_t requestedMv)
{
    if(requestedMv < 4000)
    {
        return 0;
    }
    if(requestedMv < 4100)
    {
        return 4000;
    }
    if(requestedMv < 4200)
    {
        return 4100;
    }
    return 4200;
}

uint8_t chargeVoltageToAxp2101(uint16_t voltageMv)
{
    switch(voltageMv)
    {
    case 4000:
        return XPOWERS_AXP2101_CHG_VOL_4V;
    case 4100:
        return XPOWERS_AXP2101_CHG_VOL_4V1;
    case 4200:
    default:
        return XPOWERS_AXP2101_CHG_VOL_4V2;
    }
}

uint16_t safeChargeCurrentMa(uint16_t requestedMa)
{
    static const uint16_t allowed[] = {0, 100, 125, 150, 175, 200, 300, 400, 500, 600, 700, 800, 900, 1000};
    uint16_t selected{0};
    for(uint8_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++)
    {
        if(requestedMa >= allowed[i])
        {
            selected = allowed[i];
        }
    }
    return selected;
}

uint8_t chargeCurrentToAxp2101(uint16_t currentMa)
{
    switch(currentMa)
    {
    case 100:
        return XPOWERS_AXP2101_CHG_CUR_100MA;
    case 125:
        return XPOWERS_AXP2101_CHG_CUR_125MA;
    case 150:
        return XPOWERS_AXP2101_CHG_CUR_150MA;
    case 175:
        return XPOWERS_AXP2101_CHG_CUR_175MA;
    case 200:
        return XPOWERS_AXP2101_CHG_CUR_200MA;
    case 300:
        return XPOWERS_AXP2101_CHG_CUR_300MA;
    case 400:
        return XPOWERS_AXP2101_CHG_CUR_400MA;
    case 500:
        return XPOWERS_AXP2101_CHG_CUR_500MA;
    case 600:
        return XPOWERS_AXP2101_CHG_CUR_600MA;
    case 700:
        return XPOWERS_AXP2101_CHG_CUR_700MA;
    case 800:
        return XPOWERS_AXP2101_CHG_CUR_800MA;
    case 900:
        return XPOWERS_AXP2101_CHG_CUR_900MA;
    case 1000:
        return XPOWERS_AXP2101_CHG_CUR_1000MA;
    case 0:
    default:
        return XPOWERS_AXP2101_CHG_CUR_0MA;
    }
}

uint16_t safeVbusCurrentLimitMa(uint16_t requestedMa)
{
    static const uint16_t allowed[] = {100, 500, 900, 1000, 1500, 2000};
    uint16_t selected{900};
    for(uint8_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++)
    {
        if(requestedMa >= allowed[i])
        {
            selected = allowed[i];
        }
    }
    return selected;
}

uint8_t vbusCurrentLimitToAxp2101(uint16_t limitMa)
{
    switch(limitMa)
    {
    case 100:
        return XPOWERS_AXP2101_VBUS_CUR_LIM_100MA;
    case 900:
        return XPOWERS_AXP2101_VBUS_CUR_LIM_900MA;
    case 1000:
        return XPOWERS_AXP2101_VBUS_CUR_LIM_1000MA;
    case 1500:
        return XPOWERS_AXP2101_VBUS_CUR_LIM_1500MA;
    case 2000:
        return XPOWERS_AXP2101_VBUS_CUR_LIM_2000MA;
    case 500:
    default:
        return XPOWERS_AXP2101_VBUS_CUR_LIM_500MA;
    }
}

void setPowerDisableReason(const char* reason)
{
    snprintf(m_lastPowerDisableReason, sizeof(m_lastPowerDisableReason), "%s",
             reason == nullptr ? "unknown" : reason);
}

void normalizePowerConfig(BeaconConfig& cfg)
{
    cfg.batteryProfile = normalizeBatteryProfile(cfg.batteryProfile);
    cfg.vbusCurrentLimitMa = safeVbusCurrentLimitMa(cfg.vbusCurrentLimitMa);
    if(cfg.batteryProfile == "none" && cfg.vbusCurrentLimitMa < 900)
    {
        cfg.vbusCurrentLimitMa = 900;
    }
    cfg.lowBatteryWarnPercent = constrain(cfg.lowBatteryWarnPercent, uint8_t(5), uint8_t(20));
    cfg.lowBatteryShutdownPercent = constrain(cfg.lowBatteryShutdownPercent, uint8_t(0), uint8_t(15));

    if(cfg.batteryProfile == "lipo")
    {
        cfg.batteryChargeVoltageMv = safeChargeVoltageMv(cfg.batteryChargeVoltageMv);
        cfg.batteryChargeCurrentMa = safeChargeCurrentMa(cfg.batteryChargeCurrentMa);
        if(cfg.batteryChargingEnabled && cfg.batteryChargeCurrentMa == 0)
        {
            cfg.batteryChargeCurrentMa = 500;
        }
        if(cfg.batteryChargeVoltageMv == 0)
        {
            cfg.batteryChargingEnabled = false;
        }
        return;
    }

    cfg.batteryChargingEnabled = false;
    cfg.batteryChargeCurrentMa = 0;
    if(cfg.batteryProfile == "lifepo4")
    {
        Serial.println("[pmu] LiFePO4 selected: charger disabled; AXP2101 charge targets start at 4.0V.");
    }
}

uint8_t preambleAndBitSync[] = {0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x76, 0x50};
static constexpr uint16_t PREAMBLE_BITSIZE{sizeof(preambleAndBitSync) * 8};
volatile uint preambleBitPos{0};
uint8_t syncWord[] = {0x55, 0x55, 0x55, 0x55, 0x55, 0x76, 0x50};
uint8_t stoppingFrame[] = {0xaa, 0xaa, 0xaa, 0xaa, 0x13, 0x5e};
static constexpr uint16_t STOPPING_FRAME_BITSIZE{sizeof(stoppingFrame) * 8};
volatile uint stoppingFramePos{0};
/*
 * DV fast data could have 28 bytes when sync frame (every 21st) is used too.
 * Without sync frame one packet has 20 bytes.
 * DV slow data has 5 bytes per packet, also 4 slow packets.
 * (One packet is sent with 2 frames)
*/
uint8_t plainDataBTRXBuff[DStarDV::BYTES_PER_PACKET_FAST];
uint8_t m_dStarMsg[DStarDV::DSTAR_MSG_SIZE + 1];
uint32_t m_lastRxMessageMillis{0};

uint8_t dStarTxHeaderData[DSTAR::RF_HEADER_SIZE] = {0x0, 0x0, 0x0, //flag 1,2,3
                                                    0x44, 0x49, 0x52, 0x45, 0x43, 0x54, 0x20, 0x20, //destination callsign
                                                    0x44, 0x49, 0x52, 0x45, 0x43, 0x54, 0x20, 0x20, //repeater callsign
                                                    0x43, 0x51, 0x43, 0x51, 0x43, 0x51, 0x20, 0x20, //companion callsign
                                                    'O', 'K', '1', 'C', 'H', 'P', 0x20, 0x20, //own callsign
                                                    'E', 'S', '3', '2', //rig ID
                                                    0x00, 0x00, //place for CRC
                                                    0x0 //padding
                                                   };
uint8_t dStarRxHeaderData[DSTAR::RF_HEADER_SIZE];

uint8_t headerRXTXBuffer[DSTAR::RF_HEADER_SIZE * 2];
volatile uint headerBitPos{0};
uint8_t history[DSTAR::RF_HEADER_SIZE * 8];  //buffer for viterbi decoding (large buffer need)

uint8_t payloadData[DStarDV::DSTAR_FRAME_SIZE];

DStarDV m_DStarData{txQueue};
DSTAR m_dStarHeaderCoder;
BitSlicer m_bitSlicer;

volatile uint frameDataBitPos{0};
bool isFirstFrame{true};
volatile bool isPTTPressed{false};
volatile bool stopTx{false};
bool bluetoothXOFF{false};
volatile bool receivedPacket{false};

bool receivedValidRFHeader{false};
bool m_isAp{false};
uint32_t m_wifiWatchdogRestarts{0};
uint32_t m_lastWebRequestMillis{0};
uint32_t m_lastApStartMillis{0};
float m_afc{0.0f};
uint m_timeToBeacon{0};

// Read line from file, independent of line termination (LF or CR LF)
String readLine(Stream& stream)
{
    String s = stream.readStringUntil('\n');
    int len = s.length();
    if(len == 0)
    {
        return s;
    }
    if(s.charAt(len - 1) == '\r')
    {
        s.remove(len - 1);
    }
    return s;
}

void copyStringToBuffer(char* dest, size_t destSize, const String& value)
{
    if(destSize == 0)
    {
        return;
    }
    size_t n = min(destSize - 1, static_cast<size_t>(value.length()));
    memcpy(dest, value.c_str(), n);
    dest[n] = '\0';
}

String printableAppData(const char* raw)
{
    String out;
    for(size_t i = 0; raw[i] != '\0' && out.length() < RSMS1A_RX_BUFFER_SIZE - 1; i++)
    {
        uint8_t ch = static_cast<uint8_t>(raw[i]);
        if(ch >= 0x20 && ch <= 0x7E)
        {
            out += static_cast<char>(ch);
        }
        else if(ch == '\r' || ch == '\n')
        {
            out += '\n';
        }
    }
    out.trim();
    return out;
}

char hexNibble(uint8_t value)
{
    value &= 0x0F;
    return value < 10 ? static_cast<char>('0' + value) : static_cast<char>('A' + value - 10);
}

void putDebugChar(char* output, size_t capacity, size_t& pos, char ch)
{
    if(pos + 1 >= capacity)
    {
        return;
    }
    output[pos++] = ch;
    output[pos] = '\0';
}

void bytesToEscapedBuffer(char* output, size_t capacity, const uint8_t* data, uint16_t length)
{
    size_t pos = 0;
    if(capacity > 0)
    {
        output[0] = '\0';
    }
    for(uint16_t i = 0; i < length && pos + 1 < capacity; i++)
    {
        uint8_t ch = data[i];
        if(ch >= 0x20 && ch <= 0x7E && ch != '\\')
        {
            putDebugChar(output, capacity, pos, static_cast<char>(ch));
        }
        else if(ch == '\\')
        {
            putDebugChar(output, capacity, pos, '\\');
            putDebugChar(output, capacity, pos, '\\');
        }
        else
        {
            putDebugChar(output, capacity, pos, '\\');
            putDebugChar(output, capacity, pos, 'x');
            putDebugChar(output, capacity, pos, hexNibble(ch >> 4));
            putDebugChar(output, capacity, pos, hexNibble(ch));
        }
    }
}

void bytesToHexBuffer(char* output, size_t capacity, const uint8_t* data, uint16_t length)
{
    size_t pos = 0;
    if(capacity > 0)
    {
        output[0] = '\0';
    }
    for(uint16_t i = 0; i < length && pos + 2 < capacity; i++)
    {
        if(i > 0)
        {
            putDebugChar(output, capacity, pos, ' ');
        }
        putDebugChar(output, capacity, pos, hexNibble(data[i] >> 4));
        putDebugChar(output, capacity, pos, hexNibble(data[i]));
    }
}

bool isHexDigitChar(char ch)
{
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'A' && ch <= 'F') ||
           (ch >= 'a' && ch <= 'f');
}

String gpsUtcTimestamp()
{
    if(!gps.time.isValid() || gps.time.age() > 60000)
    {
        return "";
    }
    if(!gps.date.isValid() && gps.time.hour() == 0 && gps.time.minute() == 0 && gps.time.second() == 0)
    {
        return "";
    }
    char timestamp[10];
    snprintf(timestamp, sizeof(timestamp), "%02d:%02d:%02dZ",
             gps.time.hour(), gps.time.minute(), gps.time.second());
    return String(timestamp);
}

void appendRsMs1aChatEntry(const char* direction, const String& callsign, const String& text, const char* status)
{
    m_rsMs1aChatLog.append(direction, callsign, text, status, gpsUtcTimestamp(), millis());
}

void appendRsMs1aHistoryLine(const String& source, const String& text)
{
    if(text.isEmpty())
    {
        return;
    }
    String line = gpsUtcTimestamp();
    if(!line.isEmpty())
    {
        line += ' ';
    }
    if(!source.isEmpty())
    {
        line += source;
        line += ": ";
    }
    line += text;

    for(uint8_t i = RSMS1A_RX_HISTORY_COUNT - 1; i > 0; i--)
    {
        memcpy(m_rsMs1aRxHistory[i], m_rsMs1aRxHistory[i - 1], RSMS1A_RX_HISTORY_LINE_SIZE);
    }
    copyStringToBuffer(m_rsMs1aRxHistory[0], RSMS1A_RX_HISTORY_LINE_SIZE, line);
    if(m_rsMs1aRxHistorySize < RSMS1A_RX_HISTORY_COUNT)
    {
        m_rsMs1aRxHistorySize++;
    }
}

String rsMs1aHistoryText()
{
    String history;
    for(int i = m_rsMs1aRxHistorySize - 1; i >= 0; i--)
    {
        if(m_rsMs1aRxHistory[i][0] == '\0')
        {
            continue;
        }
        if(!history.isEmpty())
        {
            history += '\n';
        }
        history += m_rsMs1aRxHistory[i];
    }
    return history;
}

uint8_t callsignBitDistance(String left, String right)
{
    left.trim();
    left.toUpperCase();
    right.trim();
    right.toUpperCase();
    left = left.substring(0, 8);
    right = right.substring(0, 8);
    while(left.length() < 8)
    {
        left += ' ';
    }
    while(right.length() < 8)
    {
        right += ' ';
    }

    uint8_t distance{0};
    for(uint8_t i = 0; i < 8; i++)
    {
        distance += rsms1::asciiBitDistance(left[i], right[i]);
    }
    return distance;
}

void printRsMs1aRxDebugLine(const char* line, uint16_t length, const String& source, const String& control, const String& text)
{
    Serial.printf("[rsms1-rx] len=%u source=\"%s\" control=\"%s\" text=\"%s\"\n",
                  length, source.c_str(), control.c_str(), text.c_str());
    Serial.print("[rsms1-rx] ascii=\"");
    for(uint16_t i = 0; i < length; i++)
    {
        uint8_t ch = static_cast<uint8_t>(line[i]);
        if(ch >= 0x20 && ch <= 0x7E)
        {
            Serial.write(ch);
        }
        else
        {
            Serial.printf("\\x%02X", ch);
        }
    }
    Serial.println("\"");
    Serial.print("[rsms1-rx] hex=");
    for(uint16_t i = 0; i < length; i++)
    {
        Serial.printf("%s%02X", i == 0 ? "" : " ", static_cast<uint8_t>(line[i]));
    }
    Serial.println();
}

String callsignFromHeader(const uint8_t* field)
{
    char callsign[9];
    memcpy(callsign, field, 8);
    callsign[8] = '\0';
    String value(callsign);
    value.trim();
    value.toUpperCase();
    return value;
}

void finalizeRsMs1aRxLine()
{
    if(m_rsMs1aRxLinePos == 0)
    {
        return;
    }
    m_appDataRxLineCount++;
    m_lastAnyAppDataRxMillis = millis();
    m_appDataRxLastLen = m_rsMs1aRxLinePos;
    bytesToEscapedBuffer(m_appDataRxLastEscaped, m_appDataRxLastEscapedSize,
                         reinterpret_cast<const uint8_t*>(m_rsMs1aRxLine), m_rsMs1aRxLinePos);
    bytesToHexBuffer(m_appDataRxLastHex, m_appDataRxLastHexSize,
                     reinterpret_cast<const uint8_t*>(m_rsMs1aRxLine), m_rsMs1aRxLinePos);

    m_rsMs1aRxLine[m_rsMs1aRxLinePos] = '\0';
    String raw = printableAppData(m_rsMs1aRxLine);
    copyStringToBuffer(m_rsMs1aRxRaw, sizeof(m_rsMs1aRxRaw), raw);
    rsms1::TextFrame frame;
    if(!rsms1::parseTextFrame(m_rsMs1aRxLine, m_rsMs1aRxLinePos, frame))
    {
        if(!frame.isMessage)
        {
            String reason = frame.error;
            bool nonTextAppData = false;
            if(raw.startsWith("$$CRC") || raw.indexOf(">API") >= 0)
            {
                reason = "dprs";
                nonTextAppData = true;
            }
            else if(raw.startsWith("$$Pic,"))
            {
                reason = "picture-frame";
                nonTextAppData = true;
            }
            else if(raw.startsWith("$$"))
            {
                reason = "app-data";
                nonTextAppData = true;
            }

            if(nonTextAppData)
            {
                m_appDataRxNonTextLineCount++;
                copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), reason);
                Serial.printf("[appdata-rx-raw] non-text len=%u kind=%s escaped=\"%s\"\n",
                              m_appDataRxLastLen, reason.c_str(), m_appDataRxLastEscaped);
            }
            else
            {
                m_appDataRxIgnoredLineCount++;
                copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "ignored");
                copyStringToBuffer(m_appDataRxLastIgnoredReason, sizeof(m_appDataRxLastIgnoredReason), reason);
                m_appDataRxLastIgnoredLen = m_appDataRxLastLen;
                Serial.printf("[appdata-rx-raw] ignored len=%u reason=%s escaped=\"%s\"\n",
                              m_appDataRxLastLen, reason.c_str(), m_appDataRxLastEscaped);
            }
        }
        else
        {
            m_appDataRxRejectedLineCount++;
            copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "bad-text");
            copyStringToBuffer(m_appDataRxLastMalformedReason, sizeof(m_appDataRxLastMalformedReason), frame.error);
            m_appDataRxLastMalformedLen = m_appDataRxLastLen;
            Serial.printf("[appdata-rx-raw] malformed-text len=%u reason=%s escaped=\"%s\"\n",
                          m_appDataRxLastLen, frame.error.c_str(), m_appDataRxLastEscaped);
            Serial.printf("[appdata-rx-raw] hex=%s\n", m_appDataRxLastHex);
        }
        m_rsMs1aRxLinePos = 0;
        return;
    }
    String text = frame.text;
    String source = frame.source;
    String control = frame.control;
    String headerSource(m_lastRxCallsign);
    headerSource.trim();
    if(source.isEmpty())
    {
        source = headerSource;
    }
    else if(!headerSource.isEmpty() && callsignBitDistance(source, headerSource) <= 2)
    {
        source = headerSource;
    }
    if(!control.isEmpty())
    {
        control.toUpperCase();
        copyStringToBuffer(m_rsMs1aRxControl, sizeof(m_rsMs1aRxControl), control);
    }
    printRsMs1aRxDebugLine(m_rsMs1aRxLine, m_rsMs1aRxLinePos, source, control, text);
    copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "rs-ms1-text");
    copyStringToBuffer(m_rsMs1aRxText, sizeof(m_rsMs1aRxText), text);
    copyStringToBuffer(m_rsMs1aRxSource, sizeof(m_rsMs1aRxSource), source);
    appendRsMs1aHistoryLine(source, text);
    appendRsMs1aChatEntry("rx", source, text, "");
    m_lastRsMs1aRxMillis = millis();
    m_rsMs1aRxCount++;
    m_rsMs1aRxLinePos = 0;
}

void captureRsMs1aByte(uint8_t ch)
{
    m_appDataRxByteCount++;
    m_lastAppDataRxByteMillis = millis();
    if(ch == '\0' || ch == '\r' || ch == '\n')
    {
        finalizeRsMs1aRxLine();
        return;
    }
    if(m_rsMs1aRxLinePos + 1 >= sizeof(m_rsMs1aRxLine))
    {
        finalizeRsMs1aRxLine();
    }
    m_rsMs1aRxLine[m_rsMs1aRxLinePos++] = static_cast<char>(ch);
}

void flushStaleRsMs1aRxLine()
{
    if(m_rsMs1aRxLinePos == 0 || m_lastAppDataRxByteMillis == 0)
    {
        return;
    }
    if(millis() - m_lastAppDataRxByteMillis < RSMS1A_RX_LINE_IDLE_TIMEOUT_MS)
    {
        return;
    }
    Serial.printf("[appdata-rx-raw] idle timeout with pending len=%u\n", m_rsMs1aRxLinePos);
    finalizeRsMs1aRxLine();
}

void applyConfigValue(const String& key, String value, BeaconConfig& cfg)
{
    value.trim();
    LOGWEB << "configuration option '" << key << "="
           << (key == "WifiPassword" ? String("<redacted>") : value) << "'" << endl;
    if(key == "Callsign")
    {
        value.toUpperCase();
        cfg.callsign = value.substring(0, 8);
        return;
    }
    if(key == "RigId")
    {
        value.toUpperCase();
        cfg.rigId = value.substring(0, 4);
        return;
    }
    if(key == "dStarMsg")
    {
        cfg.dStarMsg = value.substring(0, DStarDV::DSTAR_MSG_SIZE);
        return;
    }
    if(key == "dprsMsg")
    {
        cfg.dprsMsg = value.substring(0, 67);
        return;
    }
    if(key == "QRT")
    {
        auto freq = value.toFloat();
        if(!isValidRadioFrequencyMHz(freq))
        {
            Serial << "Invalid 433 MHz board frequency: " << value << endl;
        }
        else
        {
            cfg.qrt = freq;
        }
        return;
    }
    if(key == "TxQRT" || key == "TXQRT" || key == "TxFrequency")
    {
        if(value.isEmpty())
        {
            cfg.txQrt = 0.0f;
            return;
        }
        auto freq = value.toFloat();
        if(freq <= 0.0f)
        {
            cfg.txQrt = 0.0f;
            return;
        }
        if(!isValidRadioFrequencyMHz(freq))
        {
            Serial << "Invalid 433 MHz board TX frequency: " << value << endl;
        }
        else
        {
            cfg.txQrt = freq;
        }
        return;
    }
    if(key == "Offset")
    {
        cfg.offset = constrain(value.toFloat(), -MAX_FREQ_OFFSET_KHZ, MAX_FREQ_OFFSET_KHZ);
        return;
    }
    if(key == "BeaconInterval")
    {
        long interval = value.toInt();
        cfg.beaconInterval = interval > 0 ? interval : 0;
        return;
    }
    if(key == "Suffix")
    {
        int suffix = constrain(value.toInt(), 0, 15);
        cfg.callsignSuffix = suffix == 0 ? "" : String(suffix);
        return;
    }
    if(key == "PWR")
    {
        cfg.txPower = min(max(int(value.toInt()), 2), 17);//min,max values from RadioLib
        return;
    }
    if(key == "Companion")
    {
        value.toUpperCase();
        cfg.companion = value.substring(0, 8);
        return;
    }
    if(key == "Destination")
    {
        value.toUpperCase();
        cfg.destination = value.substring(0, 8);
        return;
    }
    if(key == "Repeater")
    {
        value.toUpperCase();
        cfg.repeater = value.substring(0, 8);
        return;
    }
    if(key == "aprsSymbol")
    {
        cfg.aprsSymbol = value.substring(0, 2);
        return;
    }
    if(key == "useFastData")
    {
        cfg.isFastDataEnabled = parseBoolValue(value, cfg.isFastDataEnabled);
        return;
    }
    if(key == "useFastGPS")
    {
        cfg.isFastGPSEnabled = parseBoolValue(value, cfg.isFastGPSEnabled);
        return;
    }
    if(key == "UseManualLocation")
    {
        cfg.useManualLocation = parseBoolValue(value, cfg.useManualLocation);
        return;
    }
    if(key == "ManualLatitude")
    {
        double latitude = value.toFloat();
        if(latitude < MIN_LATITUDE || latitude > MAX_LATITUDE)
        {
            Serial << "Invalid manual latitude: " << value << endl;
        }
        else
        {
            cfg.manualLatitude = latitude;
        }
        return;
    }
    if(key == "ManualLongitude")
    {
        double longitude = value.toFloat();
        if(longitude < MIN_LONGITUDE || longitude > MAX_LONGITUDE)
        {
            Serial << "Invalid manual longitude: " << value << endl;
        }
        else
        {
            cfg.manualLongitude = longitude;
        }
        return;
    }
    if(key == "ManualAltitudeFeet")
    {
        cfg.manualAltitudeFeet = constrain(value.toInt(), -1500, 60000);
        return;
    }
    if(key == "WifiMode")
    {
        value.toLowerCase();
        cfg.wifiMode = value == "client" ? "client" : "ap";
        return;
    }
    if(key == "WifiSsid")
    {
        cfg.wifiSsid = value.substring(0, 32);
        return;
    }
    if(key == "WifiPassword")
    {
        cfg.wifiPassword = value.substring(0, 64);
        return;
    }
    if(key == "WifiSecurity")
    {
        value.toLowerCase();
        cfg.wifiSecurity = value == "open" ? "open" : "wpa2";
        return;
    }
    if(key == "WifiDhcp")
    {
        cfg.wifiDhcp = parseBoolValue(value, cfg.wifiDhcp);
        return;
    }
    if(key == "WifiStaticIp")
    {
        cfg.wifiStaticIp = value.substring(0, 15);
        return;
    }
    if(key == "WifiGateway")
    {
        cfg.wifiGateway = value.substring(0, 15);
        return;
    }
    if(key == "WifiSubnet")
    {
        cfg.wifiSubnet = value.substring(0, 15);
        return;
    }
    if(key == "WifiDns")
    {
        cfg.wifiDns = value.substring(0, 15);
        return;
    }
    if(key == "AppDataTxLeadFillFrames")
    {
        cfg.appDataTxLeadFillFrames = constrain(value.toInt(), 0, RSMS1A_WEB_TX_MAX_FILL_FRAMES);
        return;
    }
    if(key == "AppDataTxTrailFillFrames")
    {
        cfg.appDataTxTrailFillFrames = constrain(value.toInt(), 0, RSMS1A_WEB_TX_MAX_FILL_FRAMES);
        return;
    }
    if(key == "BatteryProfile")
    {
        cfg.batteryProfile = normalizeBatteryProfile(value);
        return;
    }
    if(key == "BatteryChargingEnabled")
    {
        cfg.batteryChargingEnabled = parseBoolValue(value, cfg.batteryChargingEnabled);
        return;
    }
    if(key == "BatteryChargeVoltageMv")
    {
        cfg.batteryChargeVoltageMv = safeChargeVoltageMv(value.toInt());
        return;
    }
    if(key == "BatteryChargeCurrentMa")
    {
        cfg.batteryChargeCurrentMa = safeChargeCurrentMa(value.toInt());
        return;
    }
    if(key == "VbusCurrentLimitMa")
    {
        cfg.vbusCurrentLimitMa = safeVbusCurrentLimitMa(value.toInt());
        return;
    }
    if(key == "LowBatteryWarnPercent")
    {
        cfg.lowBatteryWarnPercent = constrain(value.toInt(), 5, 20);
        return;
    }
    if(key == "LowBatteryShutdownPercent")
    {
        cfg.lowBatteryShutdownPercent = constrain(value.toInt(), 0, 15);
        return;
    }
    LOGWEB << "Invalid config option '" << key << "'=" << value << endl;
}

void setConfig(const String& line)
{
    String cfg = line;
    cfg.trim();
    if(cfg.isEmpty() || cfg[0] == '#')
    {
        return;
    }
    int separator = cfg.indexOf('=');
    if(separator <= 0)
    {
        return;
    }
    String key = cfg.substring(0, separator);
    String value = cfg.substring(separator + 1);
    key.trim();
    applyConfigValue(key, value, config);
}
void readConfig()
{
    File file = LittleFS.open("/config.txt", "r");
    if(!file)
    {
        Serial << "Error opening the file '/config.txt' for reading" << endl;
        return;
    }
    LOGWEB << "Reading channel config:" << endl;
    while(file.available())
    {
        String line = readLine(file);
        setConfig(line);
    }
    normalizePowerConfig(config);
}

void disablePowerOutputIfAvailable(uint8_t channel)
{
    if(power->isChannelAvailable(channel) && power->isPowerChannelEnable(channel))
    {
        power->disablePowerOutput(channel);
    }
}

bool enablePowerOutputMv(uint8_t channel, uint16_t millivolt, const char* name)
{
    if(!power->isChannelAvailable(channel))
    {
        Serial.printf("[pmu] %s channel is not available\n", name);
        return false;
    }
    if(!power->setPowerChannelVoltage(channel, millivolt))
    {
        Serial.printf("[pmu] Failed to set %s to %u mV\n", name, millivolt);
        return false;
    }
    if(!power->enablePowerOutput(channel))
    {
        Serial.printf("[pmu] Failed to enable %s\n", name);
        return false;
    }
    Serial.printf("[pmu] %s enabled at %u mV\n", name, millivolt);
    return true;
}

void applyPowerConfig()
{
    normalizePowerConfig(config);
    m_effectiveBatteryChargingAllowed = false;
    if(!isPmuReady)
    {
        setPowerDisableReason("pmu-missing");
        Serial.println("[pmu] AXP2101 not ready; charger cannot be controlled.");
        return;
    }

    power->setVbusCurrentLimit(vbusCurrentLimitToAxp2101(config.vbusCurrentLimitMa));
    axp2101.setLowBatWarnThreshold(config.lowBatteryWarnPercent);
    axp2101.setLowBatShutdownThreshold(config.lowBatteryShutdownPercent);
    power->enableBattDetection();
    power->enableBattVoltageMeasure();

    bool batteryConnected = power->isBatteryConnect();
    uint16_t batteryVoltageMv = power->getBattVoltage();
    bool batteryVoltagePlausibleForCharge = batteryVoltageMv >= LIPO_CHARGE_MIN_MV &&
                                            batteryVoltageMv <= LIPO_CHARGE_MAX_MV;
    bool canCharge = config.batteryProfile == "lipo" &&
                     config.batteryChargingEnabled &&
                     batteryConnected &&
                     batteryVoltagePlausibleForCharge &&
                     config.batteryChargeVoltageMv >= 4000 &&
                     config.batteryChargeCurrentMa > 0;

    if(!canCharge)
    {
        if(config.batteryProfile != "lipo")
        {
            setPowerDisableReason("profile-not-lipo");
        }
        else if(!config.batteryChargingEnabled)
        {
            setPowerDisableReason("charge-disabled-config");
        }
        else if(!batteryConnected)
        {
            setPowerDisableReason("battery-not-present");
        }
        else if(batteryVoltageMv < LIPO_CHARGE_MIN_MV)
        {
            setPowerDisableReason("battery-low-charge-lockout");
        }
        else if(batteryVoltageMv > LIPO_CHARGE_MAX_MV)
        {
            setPowerDisableReason("battery-voltage-high");
        }
        else
        {
            setPowerDisableReason("invalid-charge-settings");
        }
        axp2101.disableCellbatteryCharge();
        power->setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_0MA);
        power->setChargingLedMode(XPOWERS_CHG_LED_OFF);
        Serial.printf("[pmu] Main-cell charging disabled. profile=%s requested=%s battery=%s batt=%u mV plausible=%s reason=%s\n",
                      config.batteryProfile.c_str(),
                      config.batteryChargingEnabled ? "true" : "false",
                      batteryConnected ? "present" : "not-present",
                      batteryVoltageMv,
                      batteryVoltagePlausibleForCharge ? "true" : "false",
                      m_lastPowerDisableReason);
        return;
    }

    uint16_t safeVoltageMv = safeChargeVoltageMv(config.batteryChargeVoltageMv);
    uint16_t safeCurrentMa = safeChargeCurrentMa(config.batteryChargeCurrentMa);
    if(safeVoltageMv == 0 || safeCurrentMa == 0)
    {
        setPowerDisableReason("invalid-safe-target");
        axp2101.disableCellbatteryCharge();
        power->setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_0MA);
        power->setChargingLedMode(XPOWERS_CHG_LED_OFF);
        Serial.println("[pmu] Main-cell charging disabled by invalid safe voltage/current.");
        return;
    }

    power->setChargeTargetVoltage(chargeVoltageToAxp2101(safeVoltageMv));
    power->setChargerConstantCurr(chargeCurrentToAxp2101(safeCurrentMa));
    axp2101.enableCellbatteryCharge();
    power->setChargingLedMode(XPOWERS_CHG_LED_CTRL_CHG);
    m_effectiveBatteryChargingAllowed = true;
    setPowerDisableReason("charging-enabled");
    Serial.printf("[pmu] Main-cell LiPo charging enabled: %u mV, %u mA\n", safeVoltageMv, safeCurrentMa);
}

bool setupPowerManagement()
{
    Serial.println("[pmu] Initializing AXP2101");
    if(!axp2101.init(Wire, SDA, SCL, AXP2101_SLAVE_ADDRESS))
    {
        Serial.println("[pmu] AXP2101 init failed. Do not connect a chargeable battery until this is fixed.");
        isPmuReady = false;
        return false;
    }
    if(power->getChipModel() != XPOWERS_AXP2101)
    {
        Serial.printf("[pmu] Unexpected PMU model id %u. Refusing charger setup.\n", power->getChipModel());
        isPmuReady = false;
        return false;
    }

    isPmuReady = true;

    power->disableIRQ(XPOWERS_AXP2101_ALL_IRQ);
    power->clearIrqStatus();
    axp2101.disableCellbatteryCharge();
    power->setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_0MA);
    power->setChargingLedMode(XPOWERS_CHG_LED_OFF);

    power->setProtectedChannel(XPOWERS_DCDC1); // ESP32 core rail; never disable in firmware.
    disablePowerOutputIfAvailable(XPOWERS_DCDC2);
    disablePowerOutputIfAvailable(XPOWERS_DCDC3);
    disablePowerOutputIfAvailable(XPOWERS_DCDC4);
    disablePowerOutputIfAvailable(XPOWERS_DCDC5);
    disablePowerOutputIfAvailable(XPOWERS_ALDO1);
    disablePowerOutputIfAvailable(XPOWERS_ALDO4);
    disablePowerOutputIfAvailable(XPOWERS_BLDO1);
    disablePowerOutputIfAvailable(XPOWERS_BLDO2);
    disablePowerOutputIfAvailable(XPOWERS_DLDO1);
    disablePowerOutputIfAvailable(XPOWERS_DLDO2);
    disablePowerOutputIfAvailable(XPOWERS_CPULDO);

    enablePowerOutputMv(XPOWERS_VBACKUP, 3300, "GNSS backup");
    enablePowerOutputMv(XPOWERS_ALDO2, 3300, "LoRa VDD");
    enablePowerOutputMv(XPOWERS_ALDO3, 3300, "GNSS VDD");

    power->enableSystemVoltageMeasure();
    power->enableVbusVoltageMeasure();
    power->enableBattVoltageMeasure();
    power->enableBattDetection();
    power->setPowerKeyPressOffTime(XPOWERS_POWEROFF_4S);

    applyPowerConfig();
    return true;
}

String batteryDisplayText()
{
    if(!isPmuReady)
    {
        return "PMU?";
    }
    if(config.batteryProfile == "none")
    {
        return "NoBat";
    }
    if(!power->isBatteryConnect())
    {
        return "NoBat";
    }
    uint16_t millivolts = power->getBattVoltage();
    if(millivolts == 0)
    {
        return "Batt?";
    }
    return String(millivolts / 1000.0f, 2) + "V";
}

String powerStatusText()
{
    if(!isPmuReady)
    {
        return "pmu-missing";
    }
    if(config.batteryProfile == "none")
    {
        return "no-battery-configured";
    }
    if(!power->isBatteryConnect())
    {
        return "battery-not-present";
    }
    uint16_t millivolts = power->getBattVoltage();
    if(config.batteryProfile == "lipo" &&
       config.batteryChargingEnabled &&
       millivolts > 0 &&
       millivolts < LIPO_CHARGE_MIN_MV)
    {
        return "battery-low-charge-lockout";
    }
    if(power->isCharging())
    {
        return "charging";
    }
    if(power->isDischarge())
    {
        return "discharging";
    }
    return "standby";
}
void repaintDisplay()
{
    display.clear();
    display.drawString(0, 0, isPTTPressed ? "TX" : "RX");
    char buff[100];
    sprintf(buff, "f:%7.3fMHz", config.qrt);
    display.drawString(20, 0, buff);
    display.drawString(90, 0, gps.location.isValid() ? "GPS" : "gps");
    display.drawString(115, 0, serialBT.connected() ? "BT" : "bt");
    display.drawString(0, 10, "CS:" + config.callsign);
    display.drawString(67, 10, "CP:" + config.companion);
    display.drawLine(0, 21, 128, 21);
    char buffHeader[20];
    if(receivedValidRFHeader && m_RXDataShownSeconds)
    {
        //callsign
        memcpy(buffHeader, dStarRxHeaderData + 27, 8);
        buffHeader[8] = 0x00;
        display.drawStringf(0, 22, buff, "Cs:%s", buffHeader);
        //rig
        memcpy(buffHeader, dStarRxHeaderData + 35, 4);
        buffHeader[4] = 0x00;
        display.drawStringf(65, 22, buff, "Rig:%s", buffHeader);
        //dst
        memcpy(buffHeader, dStarRxHeaderData + 3, 8);
        buffHeader[8] = 0x00;
        display.drawStringf(0, 32, buff, "Ds:%s", buffHeader);
        //companion
        memcpy(buffHeader, dStarRxHeaderData + 19, 8);
        buffHeader[8] = 0x00;
        display.drawStringf(65, 32, buff, "Cp:%s", buffHeader);
        //D-Star msg
        display.drawStringf(0, 42, buff, "Msg:%s", m_dStarMsg);
        //AFC value
        display.drawStringf(0, 52, buff, "f er: %.1f kHz", m_afc / 1000);
        //Display timeout
        display.drawStringf(70, 52, buff, "to: %d s", m_RXDataShownSeconds);
    }
    else
    {
        display.drawString(0, 22, (m_isAp ? "AP:" : "IP:") + config.ipaddr);
        display.drawString(75, 22, "Batt:" + batteryDisplayText());
        display.drawString(0, 32, "ssid:" + (m_isAp ? WiFi.softAPSSID() : WiFi.SSID()));
        display.drawStringf(0, 42, buff, "LA: %07.4f LO:%08.4f",
                            hasUsableLocation() ? activeLatitude() : 0.0,
                            hasUsableLocation() ? activeLongitude() : 0.0);
        display.drawStringf(0, 52, buff, "beacon in: %d s", config.beaconInterval ? m_timeToBeacon : 0);
    }
    display.display();
}
//----------------------------------TX bit routines -----------------------
void sendBit(uint8_t* sendBuff, uint buffBitPos)
{
    auto bytePos = buffBitPos / 8;
    auto bitPos = buffBitPos % 8;
    bool bit = sendBuff[bytePos] & (0b10000000 >> bitPos);
    digitalWrite(LORA_IO2, bit);
}

void sendPreambleBit()
{
    sendBit(preambleAndBitSync, preambleBitPos);
    preambleBitPos++;
}

void sendHeaderBit()
{
    sendBit(headerRXTXBuffer, headerBitPos);
    headerBitPos++;
}

void IRAM_ATTR sendPayloadBit()
{
    if(frameDataBitPos == DStarDV::SLOW_AMBE_BITSIZE ||
       isFirstFrame)
    {
        isFirstFrame = false;
        memcpy(payloadData, m_DStarData.getNextData().data, DStarDV::DSTAR_FRAME_SIZE);
        frameDataBitPos = 0;
    }
    sendBit(payloadData, frameDataBitPos);
    frameDataBitPos++;
}

void sendStoppingFrameBit()
{
    sendBit(stoppingFrame, stoppingFramePos);
    stoppingFramePos++;
}
//--------------------------------Interrupt handler-------------------------------------
void IRAM_ATTR txBit()
{
    if(preambleBitPos < PREAMBLE_BITSIZE)
    {
        sendPreambleBit();
    }
    else if(headerBitPos < DSTAR::RF_HEADER_TRANSFER_BITSIZE)
    {
        sendHeaderBit();
    }
    else if(!xQueueIsQueueEmptyFromISR(txQueue) ||
            frameDataBitPos < DStarDV::SLOW_AMBE_BITSIZE)
    {
        sendPayloadBit();
    }
    else if(stoppingFramePos < STOPPING_FRAME_BITSIZE)
    {
        sendStoppingFrameBit();
    }
    else
    {
        radio.clearDio1Action();
        m_isRxOrTxActive = false;
        stopTx = true;
    }
}

void IRAM_ATTR rxBit()
{
    auto receivedBit = digitalRead(LORA_IO2);
    //    Serial << receivedBit;
    auto commStopped = m_bitSlicer.appendBit(receivedBit);
    if(commStopped)
    {
        radio.clearDio1Action();
        m_isRxOrTxActive = false;
        receivedPacket = true;
    }
}

void IRAM_ATTR receivedSyncWord(void)
{
    radio.setDio1Action(rxBit, RISING);
    m_isRxOrTxActive = true;
}
//----------------------------------------------------------------------------------------
void printHeader(uint8_t* rfHeader)
{
    Serial << endl << "RF Header:\"";
    for(uint i = 0; i < DSTAR::RF_HEADER_SIZE; i++)
    {
        if(rfHeader[i] >= 0x20 && rfHeader[i] <= 0x7F)
        {
            Serial << char(rfHeader[i]);
        }
        else
        {
            Serial << "0x" << _HEX(rfHeader[i]) << " ";
        }
    }
    Serial << "\"" << endl;
}
void prepareHeader()
{
    Serial << __FUNCTION__ << endl;
    memset(dStarTxHeaderData + 3, 0x20, 4 * 8);
    memcpy(dStarTxHeaderData + 3, config.destination.c_str(), min(int(config.destination.length()), 8));
    memcpy(dStarTxHeaderData + 3 + 8, config.repeater.c_str(), min(int(config.repeater.length()), 8));
    memcpy(dStarTxHeaderData + 3 + 16, config.companion.c_str(), min(int(config.companion.length()), 8));
    memcpy(dStarTxHeaderData + 3 + 24, config.callsign.c_str(), min(int(config.callsign.length()), 8));
    memset(dStarTxHeaderData + 3 + 32, 0x20, 4);
    memcpy(dStarTxHeaderData + 3 + 32, config.rigId.c_str(), min(int(config.rigId.length()), 4));
    printHeader(dStarTxHeaderData);
    m_dStarHeaderCoder.add_crc(dStarTxHeaderData);
    m_dStarHeaderCoder.convolution(dStarTxHeaderData, headerRXTXBuffer);   //source, dest
    m_dStarHeaderCoder.interleave(headerRXTXBuffer);
    m_dStarHeaderCoder.pseudo_random(headerRXTXBuffer, DSTAR::RF_HEADER_TRANSFER_BITSIZE);
}

void decodeHeader(uint8_t* bufferConv)
{
    m_dStarHeaderCoder.pseudo_random(bufferConv, 660);
    m_dStarHeaderCoder.deInterleave(bufferConv);
    m_dStarHeaderCoder.viterbi(bufferConv, history, dStarRxHeaderData); //decode data

    Serial << "Nb errors:";
    Serial << int(m_dStarHeaderCoder.acc_error[1][0]) << endl;    //print nb errors

    auto isCrcFine = m_dStarHeaderCoder.check_crc(dStarRxHeaderData);
    Serial << "Checking crc: " << isCrcFine << endl;    //crc testing

    if(isCrcFine)
    {
        receivedValidRFHeader = true;
        copyStringToBuffer(m_lastRxCallsign, sizeof(m_lastRxCallsign), callsignFromHeader(dStarRxHeaderData + 27));
        printHeader(dStarRxHeaderData);
    }
}
void prepareDPRS(const String& data)
{
    auto crc = m_dStarHeaderCoder.calcCCITTCRC((uint8_t*)data.c_str(), 0, data.length());
    char crcHex[5];
    snprintf(crcHex, sizeof(crcHex), "%04X", crc);
    String dprs = String("$$CRC") + crcHex + "," + data;
    Serial << "DPRS string:" << dprs;
    m_DStarData.setDPRS((uint8_t*)dprs.c_str(), dprs.length(), config.isFastGPSEnabled);
}

void resetTXData();

bool applyRadioFrequencyAndPower(float frequency, const char* mode)
{
    int16_t freqState = radio.setFrequency(frequency);
    int16_t powerState = radio.setOutputPower(config.txPower);
    if(!checkLoraState(freqState) || !checkLoraState(powerState))
    {
        Serial.printf("[radio] Failed to apply %s settings: %.3f MHz, PWR=%u dBm\n",
            mode, frequency, config.txPower);
        return false;
    }
    return true;
}

void startTX(bool includeNativeDvText = true)
{
    if(!isRadioReady)
    {
        Serial.println("[radio] TX requested while radio is not ready");
        return;
    }
    if(!applyRadioFrequencyAndPower(transmitFrequencyMHz(), "TX"))
    {
        return;
    }
    isPTTPressed = true;
    repaintDisplay();
    prepareHeader();
    m_DStarData.reset();
    m_bitSlicer.reset();
    if(includeNativeDvText)
    {
        m_DStarData.setMSG(config.dStarMsg);
    }
    frameDataBitPos = DStarDV::SLOW_AMBE_BITSIZE;//to run into data fetch immediately
    radio.clearDio0Action();
    radio.setDio1Action(txBit, RISING);
    m_isRxOrTxActive = true;
    if(!checkLoraState(radio.transmitDirect()))
    {
        m_isRxOrTxActive = false;
        isPTTPressed = false;
        return;
    }
    Serial << __FUNCTION__ << endl;
}
void startRX()
{
    if(!isRadioReady)
    {
        Serial.println("[radio] RX requested while radio is not ready");
        return;
    }
    if(!applyRadioFrequencyAndPower(receiveFrequencyMHz(), "RX"))
    {
        m_isRxOrTxActive = false;
        return;
    }
    isPTTPressed = false;
    m_DStarData.reset();
    m_bitSlicer.reset();
    radio.setDio0Action(receivedSyncWord, RISING);
    if(!checkLoraState(radio.receiveDirect()))
    {
        m_isRxOrTxActive = false;
        return;
    }
    Serial << __FUNCTION__ << endl;
}

bool triggerTestTransmission(const char* source)
{
    if(!isRadioReady)
    {
        Serial.println("[testtx] Radio is not ready");
        return false;
    }
    if(txQueue == nullptr)
    {
        Serial.println("[testtx] TX queue is not available");
        return false;
    }
    if(isPTTPressed || m_isRxOrTxActive)
    {
        Serial.println("[testtx] Radio is busy");
        return false;
    }

    xQueueReset(txQueue);
    resetTXData();
    stopTx = false;
    Serial.printf("[testtx] One-shot D-Star TX requested from %s at %.3f MHz, PWR=%u dBm\n",
        source, transmitFrequencyMHz(), config.txPower);
    startTX(true);
    return isPTTPressed;
}

// Serve config values as JSON — useful for debugging from curl.
uint16_t appDataPayloadCapacityBytesFor(bool useFastData)
{
    static constexpr uint16_t RESERVED_NATIVE_DV_FRAMES{10};
    uint16_t reservedFrames = RESERVED_NATIVE_DV_FRAMES +
                              config.appDataTxLeadFillFrames +
                              config.appDataTxTrailFillFrames;
    uint16_t usableFrames = QUEUE_SIZE > reservedFrames ? QUEUE_SIZE - reservedFrames : 0;
    uint16_t bytesPerTwoFrames = useFastData ?
                                 DStarDV::BYTES_PER_PACKET_FAST :
                                 DStarDV::BYTES_PER_PACKET_SLOW;
    return (usableFrames / 2) * bytesPerTwoFrames;
}

uint16_t appDataPayloadCapacityBytes()
{
    return appDataPayloadCapacityBytesFor(false);
}

bool triggerQueuedTransmission(const char* source, bool includeNativeDvText = true)
{
    if(!isRadioReady)
    {
        Serial.println("[appdata] Radio is not ready");
        return false;
    }
    if(txQueue == nullptr || uxQueueMessagesWaiting(txQueue) == 0)
    {
        Serial.println("[appdata] No queued app data to transmit");
        return false;
    }
    if(isPTTPressed || m_isRxOrTxActive)
    {
        Serial.println("[appdata] Radio is busy");
        return false;
    }
    resetTXData();
    stopTx = false;
    Serial.printf("[appdata] D-Star app-data TX requested from %s at %.3f MHz, PWR=%u dBm, queuedFrames=%u\n",
        source, transmitFrequencyMHz(), config.txPower, uxQueueMessagesWaiting(txQueue));
    startTX(includeNativeDvText);
    return isPTTPressed;
}

bool queueRsMs1aTextMessage(String destination, String text, String payloadToMode, String payloadTo,
                            bool useFastData, String& error, uint16_t& payloadBytes)
{
    payloadBytes = 0;
    if(txQueue == nullptr)
    {
        error = "tx-queue-missing";
        return false;
    }
    if(isPTTPressed || m_isRxOrTxActive)
    {
        error = "radio-busy";
        return false;
    }

    destination.trim();
    destination.toUpperCase();
    if(destination.isEmpty())
    {
        destination = "CQCQCQ";
    }
    destination = destination.substring(0, 8);
    applyConfigValue("Companion", destination, config);

    text.replace("\r", " ");
    text.replace("\n", " ");
    text.trim();
    if(text.isEmpty())
    {
        error = "empty-message";
        return false;
    }
    if(text.length() > RSMS1A_WEB_TEXT_MAX)
    {
        error = "message-too-long";
        return false;
    }

    payloadToMode.trim();
    payloadToMode.toLowerCase();
    payloadTo.trim();
    payloadTo.toUpperCase();

    String sourcePayload = rsms1::payloadCallsign(config.callsign, "MYCALL");
    String destinationPayload;
    if(payloadToMode == "empty")
    {
        destinationPayload = "";
    }
    else if(payloadToMode == "destination")
    {
        destinationPayload = rsms1::payloadCallsign(destination, "");
    }
    else if(payloadToMode == "custom")
    {
        destinationPayload = rsms1::payloadCallsign(payloadTo, "");
    }
    else
    {
        payloadToMode = "default";
        destinationPayload = "";
    }
    uint16_t capacity = appDataPayloadCapacityBytesFor(useFastData);
    String control;
    memset(m_rsMs1aTxBuffer, 0, sizeof(m_rsMs1aTxBuffer));
    if(!rsms1::buildTextFrame(sourcePayload, destinationPayload, text,
                              m_rsMs1aTxBuffer,
                              min(static_cast<size_t>(capacity), sizeof(m_rsMs1aTxBuffer)),
                              payloadBytes, control, error))
    {
        return false;
    }
    copyStringToBuffer(m_rsMs1aTxText, sizeof(m_rsMs1aTxText), text);
    copyStringToBuffer(m_rsMs1aRxControl, sizeof(m_rsMs1aRxControl), control);
    copyStringToBuffer(m_appDataTxPayloadTo, sizeof(m_appDataTxPayloadTo), destinationPayload);
    copyStringToBuffer(m_appDataTxPayloadToMode, sizeof(m_appDataTxPayloadToMode), payloadToMode);
    m_appDataTxFast = useFastData;
    m_appDataTxLen = payloadBytes;
    bytesToEscapedBuffer(m_appDataTxEscaped, m_appDataTxEscapedSize, m_rsMs1aTxBuffer, payloadBytes);
    bytesToHexBuffer(m_appDataTxHex, m_appDataTxHexSize, m_rsMs1aTxBuffer, payloadBytes);
    Serial.printf("[rsms1-tx] len=%u fast=%s leadFill=%u trailFill=%u payloadToMode=%s escaped=\"%s\"\n",
                  payloadBytes, useFastData ? "true" : "false",
                  config.appDataTxLeadFillFrames, config.appDataTxTrailFillFrames,
                  payloadToMode.c_str(), m_appDataTxEscaped);
    Serial.printf("[rsms1-tx] hex=%s\n", m_appDataTxHex);

    xQueueReset(txQueue);
    m_DStarData.addFillFrames(config.appDataTxLeadFillFrames);
    m_DStarData.setDPRS(m_rsMs1aTxBuffer, payloadBytes, useFastData);
    m_DStarData.addFillFrames(config.appDataTxTrailFillFrames);
    return true;
}

static constexpr size_t WEB_RESPONSE_EMERGENCY_BUFFER_SIZE{512};
static constexpr size_t WEB_RESPONSE_FALLBACK_BUFFER_SIZE{4096};
static constexpr size_t WEB_RESPONSE_PSRAM_BUFFER_SIZE{98304};
char webResponseEmergencyBuffer[WEB_RESPONSE_EMERGENCY_BUFFER_SIZE]{0};
char* webResponseFallbackBuffer{nullptr};
char* webResponsePsramBuffer{nullptr};
bool webResponseInPsram{false};
FixedBufferPrint webResponse(webResponseEmergencyBuffer, sizeof(webResponseEmergencyBuffer));

void markWebRequest()
{
    m_lastWebRequestMillis = millis();
}

void setupMemoryBuffers()
{
    // Keep large web/chat/debug buffers out of internal heap. WiFi, WebServer,
    // and Classic BT SPP need contiguous internal heap to remain stable.
    m_rsMs1aChatLog.begin(nullptr, 0, false);
    webResponse.setBuffer(webResponseEmergencyBuffer, sizeof(webResponseEmergencyBuffer));
    webResponseInPsram = false;

    size_t psramSize = ESP.getPsramSize();
    if(psramSize > 0)
    {
        webResponsePsramBuffer = static_cast<char*>(
            heap_caps_malloc(WEB_RESPONSE_PSRAM_BUFFER_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if(webResponsePsramBuffer != nullptr)
        {
            webResponse.setBuffer(webResponsePsramBuffer, WEB_RESPONSE_PSRAM_BUFFER_SIZE);
            webResponseInPsram = true;
        }

        auto allocateDebugBuffer = [](char*& target, size_t& targetSize, size_t requestedSize) {
            char* buffer = static_cast<char*>(
                heap_caps_malloc(requestedSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if(buffer != nullptr)
            {
                buffer[0] = '\0';
                target = buffer;
                targetSize = requestedSize;
            }
        };
        allocateDebugBuffer(m_appDataRxLastEscaped, m_appDataRxLastEscapedSize, RSMS1A_DEBUG_ESCAPED_SIZE);
        allocateDebugBuffer(m_appDataRxLastHex, m_appDataRxLastHexSize, RSMS1A_DEBUG_HEX_SIZE);
        allocateDebugBuffer(m_appDataTxEscaped, m_appDataTxEscapedSize, RSMS1A_DEBUG_ESCAPED_SIZE);
        allocateDebugBuffer(m_appDataTxHex, m_appDataTxHexSize, RSMS1A_DEBUG_HEX_SIZE);

        ChatLogEntry* psramHistory = static_cast<ChatLogEntry*>(
            heap_caps_calloc(RSMS1A_CHAT_HISTORY_PSRAM_COUNT,
                             sizeof(ChatLogEntry),
                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if(psramHistory != nullptr)
        {
            m_rsMs1aChatLog.begin(psramHistory, RSMS1A_CHAT_HISTORY_PSRAM_COUNT, true);
        }
    }

    if(!webResponseInPsram)
    {
        webResponseFallbackBuffer = static_cast<char*>(
            heap_caps_malloc(WEB_RESPONSE_FALLBACK_BUFFER_SIZE, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if(webResponseFallbackBuffer != nullptr)
        {
            webResponse.setBuffer(webResponseFallbackBuffer, WEB_RESPONSE_FALLBACK_BUFFER_SIZE);
        }
    }

    if(m_rsMs1aChatLog.capacity() == 0)
    {
        m_rsMs1aChatHistoryFallback = static_cast<ChatLogEntry*>(
            heap_caps_calloc(RSMS1A_CHAT_HISTORY_FALLBACK_COUNT,
                             sizeof(ChatLogEntry),
                             MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if(m_rsMs1aChatHistoryFallback != nullptr)
        {
            m_rsMs1aChatLog.begin(m_rsMs1aChatHistoryFallback,
                                  RSMS1A_CHAT_HISTORY_FALLBACK_COUNT,
                                  false);
        }
    }

    Serial.printf("[memory] flash=%u sketch=%u freeSketch=%u psram=%u freePsram=%u\n",
                  ESP.getFlashChipSize(),
                  ESP.getSketchSize(),
                  ESP.getFreeSketchSpace(),
                  ESP.getPsramSize(),
                  ESP.getFreePsram());
    Serial.printf("[memory] chat capacity=%u (%s) web response=%u (%s)\n",
                  m_rsMs1aChatLog.capacity(),
                  m_rsMs1aChatLog.inPsram() ? "psram" : "internal",
                  static_cast<unsigned>(webResponse.capacity()),
                  webResponseInPsram ? "psram" : "internal");
}

void sendBufferedResponse(int code, const char* contentType)
{
    markWebRequest();
    server.client().setTimeout(100);
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Connection", "close");
    if(webResponse.overflowed())
    {
        server.send(500, "application/json", "{\"error\":\"response-too-large\"}");
    }
    else
    {
        const char* body = webResponse.c_str();
        size_t bodyLen = webResponse.length();
        if(bodyLen <= 4096)
        {
            server.send(code, contentType, body);
            return;
        }
        server.setContentLength(bodyLen);
        server.send(code, contentType, "");
        static constexpr size_t CHUNK_SIZE{1024};
        for(size_t offset = 0; offset < bodyLen; offset += CHUNK_SIZE)
        {
            size_t chunkLen = min(CHUNK_SIZE, bodyLen - offset);
            server.sendContent(body + offset, chunkLen);
            delay(0);
        }
    }
}

void sendTextResponse(int code, const char* contentType, const String& text)
{
    markWebRequest();
    server.client().setTimeout(100);
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Connection", "close");
    server.send(code, contentType, text);
}

void sendProgmemResponse(int code, const char* contentType, PGM_P body)
{
    markWebRequest();
    server.client().setTimeout(100);
    size_t bodyLen = strlen_P(body);
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Connection", "close");
    server.setContentLength(bodyLen);
    server.send(code, contentType, "");
    static constexpr size_t CHUNK_SIZE{512};
    char chunk[CHUNK_SIZE];
    for(size_t offset = 0; offset < bodyLen; offset += CHUNK_SIZE)
    {
        size_t chunkLen = min(CHUNK_SIZE, bodyLen - offset);
        memcpy_P(chunk, body + offset, chunkLen);
        server.sendContent(chunk, chunkLen);
        delay(0);
    }
}

void handleApiConfig()
{
    webResponse.reset();
    webResponse.print('{');
    printJsonStringField(webResponse, "Callsign", config.callsign);
    printJsonStringField(webResponse, "RigId", config.rigId);
    printJsonStringField(webResponse, "Destination", config.destination);
    printJsonStringField(webResponse, "Repeater", config.repeater);
    printJsonStringField(webResponse, "Companion", config.companion);
    printJsonNumberField(webResponse, "Suffix", config.callsignSuffix.isEmpty() ? 0 : config.callsignSuffix.toInt());
    printJsonStringField(webResponse, "aprsSymbol", config.aprsSymbol);
    webResponse.printf("\"QRT\":\"%.3f\",", config.qrt);
    webResponse.printf("\"TxQRT\":\"%.3f\",", config.txQrt);
    webResponse.printf("\"RXFrequency\":\"%.3f\",", receiveFrequencyMHz());
    webResponse.printf("\"TXFrequency\":\"%.3f\",", transmitFrequencyMHz());
    printJsonBoolField(webResponse, "Duplex", isDuplexEnabled());
    webResponse.printf("\"Offset\":\"%.3f\",", config.offset);
    webResponse.printf("\"AFC\":\"%.3f\",", m_afc / 1000.0);
    printJsonNumberField(webResponse, "PWR", config.txPower);
    printJsonStringField(webResponse, "dStarMsg", config.dStarMsg);
    printJsonStringField(webResponse, "dprsMsg", config.dprsMsg);
    printJsonNumberField(webResponse, "BeaconInterval", config.beaconInterval);
    printJsonBoolField(webResponse, "useFastData", config.isFastDataEnabled);
    printJsonBoolField(webResponse, "useFastGPS", config.isFastGPSEnabled);
    printJsonBoolField(webResponse, "UseManualLocation", config.useManualLocation);
    webResponse.printf("\"ManualLatitude\":\"%.6f\",", config.manualLatitude);
    webResponse.printf("\"ManualLongitude\":\"%.6f\",", config.manualLongitude);
    printJsonNumberField(webResponse, "ManualAltitudeFeet", config.manualAltitudeFeet);
    printJsonStringField(webResponse, "WifiMode", config.wifiMode);
    printJsonStringField(webResponse, "WifiSsid", config.wifiSsid);
    printJsonBoolField(webResponse, "WifiPasswordSet", !config.wifiPassword.isEmpty());
    printJsonStringField(webResponse, "WifiSecurity", config.wifiSecurity);
    printJsonBoolField(webResponse, "WifiDhcp", config.wifiDhcp);
    printJsonStringField(webResponse, "WifiStaticIp", config.wifiStaticIp);
    printJsonStringField(webResponse, "WifiGateway", config.wifiGateway);
    printJsonStringField(webResponse, "WifiSubnet", config.wifiSubnet);
    printJsonStringField(webResponse, "WifiDns", config.wifiDns);
    printJsonStringField(webResponse, "BatteryProfile", config.batteryProfile);
    printJsonBoolField(webResponse, "BatteryChargingEnabled", config.batteryChargingEnabled);
    printJsonNumberField(webResponse, "BatteryChargeVoltageMv", config.batteryChargeVoltageMv);
    printJsonNumberField(webResponse, "BatteryChargeCurrentMa", config.batteryChargeCurrentMa);
    printJsonNumberField(webResponse, "VbusCurrentLimitMa", config.vbusCurrentLimitMa);
    printJsonNumberField(webResponse, "LowBatteryWarnPercent", config.lowBatteryWarnPercent);
    printJsonNumberField(webResponse, "LowBatteryShutdownPercent", config.lowBatteryShutdownPercent);
    printJsonStringField(webResponse, "PowerStatus", powerStatusText());
    printJsonBoolField(webResponse, "PowerChargerEnabled", m_effectiveBatteryChargingAllowed);
    printJsonStringField(webResponse, "PowerDisableReason", m_lastPowerDisableReason, false);
    webResponse.print('}');
    sendBufferedResponse(200, "application/json");
}

// Serve the HTML page from PROGMEM (flash). Config values are loaded by JavaScript via /api/config.
String currentReceivedDStarMessage()
{
    char message[DStarDV::DSTAR_MSG_SIZE + 1];
    memcpy(message, m_dStarMsg, DStarDV::DSTAR_MSG_SIZE);
    message[DStarDV::DSTAR_MSG_SIZE] = '\0';
    String value(message);
    value.trim();
    return value;
}

bool writeConfigFile(const BeaconConfig& cfg, String& error);

String gpsDateUtc()
{
    if(!gps.date.isValid())
    {
        return "";
    }
    char date[11];
    snprintf(date, sizeof(date), "%04d-%02d-%02d",
             gps.date.year(), gps.date.month(), gps.date.day());
    return String(date);
}

void writeGpsJson(int code = 200, const String& error = "")
{
    webResponse.reset();
    webResponse.print('{');
    if(!error.isEmpty())
    {
        printJsonStringField(webResponse, "error", error);
    }
    printJsonBoolField(webResponse, "GpsLocationValid", gps.location.isValid());
    printJsonBoolField(webResponse, "GpsTimeValid", gps.time.isValid());
    printJsonBoolField(webResponse, "GpsDateValid", gps.date.isValid());
    printJsonNumberField(webResponse, "Satellites", gps.satellites.isValid() ? gps.satellites.value() : 0);
    webResponse.printf("\"HDOP\":\"%.2f\",", gps.hdop.isValid() ? gps.hdop.hdop() : 0.0);
    printJsonNumberField(webResponse, "HDOPRaw", gps.hdop.isValid() ? gps.hdop.value() : 0);
    webResponse.printf("\"GpsLatitude\":\"%.6f\",", gps.location.isValid() ? gps.location.lat() : 0.0);
    webResponse.printf("\"GpsLongitude\":\"%.6f\",", gps.location.isValid() ? gps.location.lng() : 0.0);
    printJsonNumberField(webResponse, "GpsAltitudeFeet", gps.altitude.isValid() ? static_cast<long>(gps.altitude.feet()) : 0);
    printJsonNumberField(webResponse, "GpsLocationAgeMs", gps.location.isValid() ? static_cast<long>(gps.location.age()) : -1);
    printJsonNumberField(webResponse, "CharsProcessed", static_cast<long>(gps.charsProcessed()));
    printJsonNumberField(webResponse, "SentencesWithFix", static_cast<long>(gps.sentencesWithFix()));
    printJsonNumberField(webResponse, "FailedChecksum", static_cast<long>(gps.failedChecksum()));
    printJsonStringField(webResponse, "UtcDate", gpsDateUtc());
    printJsonStringField(webResponse, "UtcTime", gpsUtcTimestamp());
    printJsonBoolField(webResponse, "UseManualLocation", config.useManualLocation);
    webResponse.printf("\"ManualLatitude\":\"%.6f\",", config.manualLatitude);
    webResponse.printf("\"ManualLongitude\":\"%.6f\",", config.manualLongitude);
    printJsonNumberField(webResponse, "ManualAltitudeFeet", config.manualAltitudeFeet);
    printJsonStringField(webResponse, "ActiveLocationSource", activeLocationSource());
    webResponse.printf("\"ActiveLatitude\":\"%.6f\",", hasUsableLocation() ? activeLatitude() : 0.0);
    webResponse.printf("\"ActiveLongitude\":\"%.6f\",", hasUsableLocation() ? activeLongitude() : 0.0);
    printJsonNumberField(webResponse, "ActiveAltitudeFeet", hasUsableLocation() ? activeAltitudeFeet() : 0, false);
    webResponse.print('}');
    sendBufferedResponse(code, "application/json");
}

void handleApiGpsPost()
{
    BeaconConfig next = config;
    if(server.hasArg("UseManualLocation"))
    {
        applyConfigValue("UseManualLocation", server.arg("UseManualLocation"), next);
    }
    if(server.hasArg("ManualLatitude"))
    {
        applyConfigValue("ManualLatitude", server.arg("ManualLatitude"), next);
    }
    if(server.hasArg("ManualLongitude"))
    {
        applyConfigValue("ManualLongitude", server.arg("ManualLongitude"), next);
    }
    if(server.hasArg("ManualAltitudeFeet"))
    {
        applyConfigValue("ManualAltitudeFeet", server.arg("ManualAltitudeFeet"), next);
    }

    String error;
    if(!writeConfigFile(next, error))
    {
        writeGpsJson(500, error);
        return;
    }
    config = next;
    writeGpsJson();
}

void writeDebugJson(bool queued = false, bool includeQueued = false, int code = 200, const String& error = "")
{
    webResponse.reset();
    webResponse.print('{');
    if(includeQueued)
    {
        printJsonBoolField(webResponse, "queued", queued);
    }
    if(!error.isEmpty())
    {
        printJsonStringField(webResponse, "error", error);
    }
    printJsonStringField(webResponse, "DestinationCallsign", config.companion);
    printJsonStringField(webResponse, "RPT1", config.repeater);
    printJsonStringField(webResponse, "RPT2", config.destination);
    printJsonStringField(webResponse, "AppSendText", String(m_rsMs1aTxText));
    printJsonStringField(webResponse, "AppControl", String(m_rsMs1aRxControl));
    printJsonStringField(webResponse, "AppReceivedCallsign", String(m_rsMs1aRxSource));
    printJsonStringField(webResponse, "AppReceivedText", String(m_rsMs1aRxText));
    printJsonStringField(webResponse, "AppReceivedHistory", rsMs1aHistoryText());
    printJsonStringField(webResponse, "AppReceivedRaw", String(m_rsMs1aRxRaw));
    printJsonNumberField(webResponse, "LastAppReceivedMillis", m_lastRsMs1aRxMillis);
    printJsonNumberField(webResponse, "AppReceivedCount", m_rsMs1aRxCount);
    printJsonNumberField(webResponse, "LastAnyAppDataReceivedMillis", m_lastAnyAppDataRxMillis);
    printJsonNumberField(webResponse, "AppDataRxByteCount", m_appDataRxByteCount);
    printJsonNumberField(webResponse, "AppDataRxLineCount", m_appDataRxLineCount);
    printJsonNumberField(webResponse, "AppDataRxRejectedLineCount", m_appDataRxRejectedLineCount);
    printJsonNumberField(webResponse, "AppDataRxIgnoredLineCount", m_appDataRxIgnoredLineCount);
    printJsonNumberField(webResponse, "AppDataRxNonTextLineCount", m_appDataRxNonTextLineCount);
    printJsonNumberField(webResponse, "AppDataRxPendingLen", m_rsMs1aRxLinePos);
    printJsonNumberField(webResponse, "AppDataRxLineIdleTimeoutMs", RSMS1A_RX_LINE_IDLE_TIMEOUT_MS);
    printJsonNumberField(webResponse, "AppDataRxLastLen", m_appDataRxLastLen);
    printJsonStringField(webResponse, "AppDataRxLastKind", String(m_appDataRxLastKind));
    printJsonStringField(webResponse, "AppDataRxLastEscaped", String(m_appDataRxLastEscaped));
    printJsonStringField(webResponse, "AppDataRxLastHex", String(m_appDataRxLastHex));
    printJsonStringField(webResponse, "AppDataRxLastIgnoredReason", String(m_appDataRxLastIgnoredReason));
    printJsonNumberField(webResponse, "AppDataRxLastIgnoredLen", m_appDataRxLastIgnoredLen);
    printJsonStringField(webResponse, "AppDataRxLastMalformedReason", String(m_appDataRxLastMalformedReason));
    printJsonNumberField(webResponse, "AppDataRxLastMalformedLen", m_appDataRxLastMalformedLen);
    printJsonNumberField(webResponse, "AppDataTxLen", m_appDataTxLen);
    printJsonBoolField(webResponse, "AppDataTxFast", m_appDataTxFast);
    printJsonStringField(webResponse, "AppDataTxPayloadToMode", String(m_appDataTxPayloadToMode));
    printJsonStringField(webResponse, "AppDataTxPayloadTo", String(m_appDataTxPayloadTo));
    printJsonStringField(webResponse, "AppDataTxEscaped", String(m_appDataTxEscaped));
    printJsonStringField(webResponse, "AppDataTxHex", String(m_appDataTxHex));
    printJsonNumberField(webResponse, "NowMillis", millis());
    printJsonNumberField(webResponse, "AppMaxBytes", min(static_cast<uint16_t>(RSMS1A_WEB_TEXT_MAX), appDataPayloadCapacityBytes()));
    printJsonNumberField(webResponse, "AppRfCapacityBytes", appDataPayloadCapacityBytes());
    printJsonStringField(webResponse, "NativeSendText", config.dStarMsg);
    printJsonStringField(webResponse, "NativeReceivedText", currentReceivedDStarMessage());
    printJsonNumberField(webResponse, "LastNativeReceivedMillis", m_lastRxMessageMillis);
    webResponse.printf("\"RXFrequency\":\"%.3f\",", receiveFrequencyMHz());
    webResponse.printf("\"TXFrequency\":\"%.3f\",", transmitFrequencyMHz());
    printJsonBoolField(webResponse, "Duplex", isDuplexEnabled(), false);
    webResponse.print('}');
    sendBufferedResponse(code, "application/json");
}

void writeChatJson(bool queued = false, bool includeQueued = false, int code = 200, const String& error = "")
{
    uint32_t afterId{0};
    if(server.hasArg("after"))
    {
        afterId = strtoul(server.arg("after").c_str(), nullptr, 10);
    }
    webResponse.reset();
    webResponse.print('{');
    if(includeQueued)
    {
        printJsonBoolField(webResponse, "queued", queued);
    }
    if(!error.isEmpty())
    {
        printJsonStringField(webResponse, "error", error);
    }
    printJsonStringField(webResponse, "DestinationCallsign", config.companion);
    webResponse.printf("\"NowMillis\":%lu,", static_cast<unsigned long>(millis()));
    webResponse.printf("\"LastAppReceivedMillis\":%lu,", static_cast<unsigned long>(m_lastRsMs1aRxMillis));
    printJsonNumberField(webResponse, "AppReceivedCount", m_rsMs1aRxCount);
    printJsonNumberField(webResponse, "AppDataRxLineCount", m_appDataRxLineCount);
    printJsonNumberField(webResponse, "AppDataRxRejectedLineCount", m_appDataRxRejectedLineCount);
    printJsonNumberField(webResponse, "AppDataRxIgnoredLineCount", m_appDataRxIgnoredLineCount);
    printJsonNumberField(webResponse, "AppDataRxNonTextLineCount", m_appDataRxNonTextLineCount);
    printJsonNumberField(webResponse, "AppDataRxPendingLen", m_rsMs1aRxLinePos);
    printJsonNumberField(webResponse, "TxPendingFrames", txQueue == nullptr ? 0 : uxQueueMessagesWaiting(txQueue));
    printJsonBoolField(webResponse, "PttActive", isPTTPressed);
    printJsonBoolField(webResponse, "RadioActive", m_isRxOrTxActive);
    printJsonNumberField(webResponse, "MaxChars", RSMS1A_WEB_TEXT_MAX);
    printJsonNumberField(webResponse, "ChatCapacity", m_rsMs1aChatLog.capacity());
    printJsonNumberField(webResponse, "ChatStored", m_rsMs1aChatLog.size());
    printJsonNumberField(webResponse, "NewestChatId", m_rsMs1aChatLog.newestId());
    printJsonNumberField(webResponse, "AfterId", afterId);
    printJsonNumberField(webResponse, "AppRfCapacityBytes", appDataPayloadCapacityBytes());
    printJsonStringField(webResponse, "AppDataRxLastKind", String(m_appDataRxLastKind));
    printJsonStringField(webResponse, "AppDataRxLastRaw", String(m_appDataRxLastEscaped));
    webResponse.printf("\"RXFrequency\":\"%.3f\",", receiveFrequencyMHz());
    webResponse.printf("\"TXFrequency\":\"%.3f\",", transmitFrequencyMHz());
    printJsonBoolField(webResponse, "Duplex", isDuplexEnabled());
    webResponse.print("\"entries\":[");
    bool first{true};
    for(uint16_t offset = 0; offset < m_rsMs1aChatLog.size(); offset++)
    {
        const ChatLogEntry& entry = m_rsMs1aChatLog.entryAtOffset(offset);
        if(entry.id == 0)
        {
            continue;
        }
        if(afterId != 0 && entry.id <= afterId)
        {
            continue;
        }
        if(!first)
        {
            webResponse.print(',');
        }
        first = false;
        webResponse.print('{');
        webResponse.printf("\"id\":%lu,", static_cast<unsigned long>(entry.id));
        webResponse.printf("\"ms\":%lu,", static_cast<unsigned long>(entry.receivedMillis));
        printJsonCStringField(webResponse, "dir", entry.direction);
        printJsonCStringField(webResponse, "t", entry.utc);
        printJsonCStringField(webResponse, "call", entry.callsign);
        printJsonCStringField(webResponse, "text", entry.text);
        printJsonCStringField(webResponse, "status", entry.status, false);
        webResponse.print('}');
    }
    webResponse.print(']');
    webResponse.print('}');
    sendBufferedResponse(code, "application/json");
}

void handleApiMessagePost(bool chatResponse = false)
{
    if(server.hasArg("DestinationCallsign"))
    {
        applyConfigValue("Companion", server.arg("DestinationCallsign"), config);
    }
    else if(server.hasArg("Companion"))
    {
        applyConfigValue("Companion", server.arg("Companion"), config);
    }

    if(server.hasArg("NativeMessage"))
    {
        applyConfigValue("dStarMsg", server.arg("NativeMessage"), config);
    }

    if(server.hasArg("AppControl"))
    {
        String control = server.arg("AppControl");
        control.trim();
        control.toUpperCase();
        if(rsms1::isSixHexField(control))
        {
            copyStringToBuffer(m_rsMs1aRxControl, sizeof(m_rsMs1aRxControl), control);
        }
        else
        {
            Serial.printf("[rsms1-tx] Ignoring invalid legacy AppControl=%s\n", control.c_str());
        }
    }

    String message;
    if(server.hasArg("AppMessage"))
    {
        message = server.arg("AppMessage");
    }
    else if(server.hasArg("Message"))
    {
        message = server.arg("Message");
    }
    if(message.length() == 0)
    {
        if(chatResponse)
        {
            writeChatJson(false, true, 400, "empty-rs-ms1-message");
        }
        else
        {
            writeDebugJson(false, true, 400, "empty-rs-ms1-message");
        }
        return;
    }

    String payloadToMode = server.hasArg("AppPayloadToMode") ? server.arg("AppPayloadToMode") : "";
    String payloadTo = server.hasArg("AppPayloadTo") ? server.arg("AppPayloadTo") : "";
    bool appUseFastData = server.hasArg("AppUseFastData") &&
                          (server.arg("AppUseFastData") == "true" || server.arg("AppUseFastData") == "on" || server.arg("AppUseFastData") == "1");
    String error;
    uint16_t payloadBytes{0};
    bool queued = queueRsMs1aTextMessage(config.companion, message, payloadToMode, payloadTo, appUseFastData, error, payloadBytes);
    if(queued)
    {
        queued = triggerQueuedTransmission("web-rsms1a", false);
        if(!queued && error.isEmpty())
        {
            error = "tx-start-failed";
        }
    }
    if(!queued)
    {
        Serial.printf("[appdata] Message rejected: %s\n", error.c_str());
    }
    String chatText = message;
    chatText.replace("\r", " ");
    chatText.replace("\n", " ");
    chatText.trim();
    if(!chatText.isEmpty())
    {
        appendRsMs1aChatEntry("tx", config.companion, chatText,
                              queued ? "" : (error.isEmpty() ? "failed" : error.c_str()));
    }
    if(chatResponse)
    {
        writeChatJson(queued, true, queued ? 200 : 409, error);
    }
    else
    {
        writeDebugJson(queued, true, queued ? 200 : 409, error);
    }
}

void sendIndexHtml()
{
    Serial.printf("sendIndexHtml: free=%u largest=%u\n",
        ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    sendProgmemResponse(200, "text/html", HTML_INDEX);
}


void writeConfigString(File& file, const char* name, const String& value)
{
    file.print(name);
    file.print('=');
    file.println(value);
}

void writeConfigBool(File& file, const char* name, bool value)
{
    writeConfigString(file, name, value ? "true" : "false");
}

bool writeConfigFile(const BeaconConfig& cfg, String& error)
{
    File file = LittleFS.open("/config.txt.tmp", "w");
    if(!file)
    {
        error = "Error while opening '/config.txt.tmp' for writing";
        Serial.println(error);
        return false;
    }

    writeConfigString(file, "Callsign", cfg.callsign);
    writeConfigString(file, "RigId", cfg.rigId);
    file.printf("QRT=%.3f\n", cfg.qrt);
    file.printf("TxQRT=%.3f\n", cfg.txQrt);
    writeConfigString(file, "dStarMsg", cfg.dStarMsg);
    writeConfigString(file, "dprsMsg", cfg.dprsMsg);
    file.printf("BeaconInterval=%u\n", cfg.beaconInterval);
    file.printf("Suffix=%d\n", cfg.callsignSuffix.isEmpty() ? 0 : cfg.callsignSuffix.toInt());
    file.printf("PWR=%u\n", cfg.txPower);
    writeConfigString(file, "Destination", cfg.destination);
    writeConfigString(file, "Repeater", cfg.repeater);
    writeConfigString(file, "Companion", cfg.companion);
    file.printf("Offset=%.3f\n", cfg.offset);
    writeConfigString(file, "aprsSymbol", cfg.aprsSymbol);
    writeConfigBool(file, "useFastData", cfg.isFastDataEnabled);
    writeConfigBool(file, "useFastGPS", cfg.isFastGPSEnabled);
    writeConfigBool(file, "UseManualLocation", cfg.useManualLocation);
    file.printf("ManualLatitude=%.6f\n", cfg.manualLatitude);
    file.printf("ManualLongitude=%.6f\n", cfg.manualLongitude);
    file.printf("ManualAltitudeFeet=%d\n", cfg.manualAltitudeFeet);
    file.println();
    file.println("# WiFi configuration.");
    file.println("# WifiMode=ap keeps the built-in D-StarBeacon access point.");
    file.println("# WifiMode=client tries the configured AP, then falls back to D-StarBeacon.");
    writeConfigString(file, "WifiMode", cfg.wifiMode);
    writeConfigString(file, "WifiSsid", cfg.wifiSsid);
    writeConfigString(file, "WifiPassword", cfg.wifiPassword);
    writeConfigString(file, "WifiSecurity", cfg.wifiSecurity);
    writeConfigBool(file, "WifiDhcp", cfg.wifiDhcp);
    writeConfigString(file, "WifiStaticIp", cfg.wifiStaticIp);
    writeConfigString(file, "WifiGateway", cfg.wifiGateway);
    writeConfigString(file, "WifiSubnet", cfg.wifiSubnet);
    writeConfigString(file, "WifiDns", cfg.wifiDns);
    file.println();
    file.println("# Advanced RF compatibility option for web-originated RS-MS1 text.");
    file.println("# Normal/default is no extra D-Star fill frames.");
    file.println("# Raise these only if a receiver needs extra settling margin before/after app data.");
    file.printf("AppDataTxLeadFillFrames=%u\n", cfg.appDataTxLeadFillFrames);
    file.printf("AppDataTxTrailFillFrames=%u\n", cfg.appDataTxTrailFillFrames);
    file.println();
    writeConfigString(file, "BatteryProfile", cfg.batteryProfile);
    writeConfigBool(file, "BatteryChargingEnabled", cfg.batteryChargingEnabled);
    file.printf("BatteryChargeVoltageMv=%u\n", cfg.batteryChargeVoltageMv);
    file.printf("BatteryChargeCurrentMa=%u\n", cfg.batteryChargeCurrentMa);
    file.printf("VbusCurrentLimitMa=%u\n", cfg.vbusCurrentLimitMa);
    file.printf("LowBatteryWarnPercent=%u\n", cfg.lowBatteryWarnPercent);
    file.printf("LowBatteryShutdownPercent=%u\n", cfg.lowBatteryShutdownPercent);

    file.flush();
    file.close();

    LittleFS.remove("/config.txt.bak");
    bool hadExistingConfig = LittleFS.exists("/config.txt");
    if(hadExistingConfig && !LittleFS.rename("/config.txt", "/config.txt.bak"))
    {
        LittleFS.remove("/config.txt.tmp");
        error = "Failed to create config backup";
        Serial.println(error);
        return false;
    }
    if(!LittleFS.rename("/config.txt.tmp", "/config.txt"))
    {
        if(hadExistingConfig)
        {
            LittleFS.rename("/config.txt.bak", "/config.txt");
        }
        error = "Failed to commit new config";
        Serial.println(error);
        return false;
    }
    LittleFS.remove("/config.txt.bak");
    return true;
}

void applyPostParameters(BeaconConfig& next)
{
    bool fullFormPost = server.hasArg("_form");
    static const char* fields[] =
    {
        "Callsign", "RigId", "Suffix", "QRT", "TxQRT", "Offset", "PWR", "dStarMsg", "dprsMsg",
        "BeaconInterval", "Destination", "Repeater", "Companion", "aprsSymbol",
        "UseManualLocation", "ManualLatitude", "ManualLongitude", "ManualAltitudeFeet",
        "WifiMode", "WifiSsid", "WifiSecurity", "WifiStaticIp", "WifiGateway", "WifiSubnet", "WifiDns",
        "AppDataTxLeadFillFrames", "AppDataTxTrailFillFrames",
        "BatteryProfile", "BatteryChargeVoltageMv", "BatteryChargeCurrentMa",
        "VbusCurrentLimitMa", "LowBatteryWarnPercent", "LowBatteryShutdownPercent"
    };

    for(uint8_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++)
    {
        if(server.hasArg(fields[i]))
        {
            applyConfigValue(fields[i], server.arg(fields[i]), next);
        }
    }
    if(server.hasArg("WifiPassword"))
    {
        String password = server.arg("WifiPassword");
        if(!password.isEmpty())
        {
            applyConfigValue("WifiPassword", password, next);
        }
    }

    if(server.hasArg("useFastData"))
    {
        next.isFastDataEnabled = parseBoolValue(server.arg("useFastData"), true);
    }
    else if(fullFormPost)
    {
        next.isFastDataEnabled = false;
    }

    if(server.hasArg("useFastGPS"))
    {
        next.isFastGPSEnabled = parseBoolValue(server.arg("useFastGPS"), true);
    }
    else if(fullFormPost)
    {
        next.isFastGPSEnabled = false;
    }

    if(server.hasArg("WifiDhcp"))
    {
        next.wifiDhcp = parseBoolValue(server.arg("WifiDhcp"), true);
    }
    else if(fullFormPost)
    {
        next.wifiDhcp = false;
    }

    if(server.hasArg("BatteryChargingEnabled"))
    {
        next.batteryChargingEnabled = parseBoolValue(server.arg("BatteryChargingEnabled"), true);
    }
    else if(fullFormPost)
    {
        next.batteryChargingEnabled = false;
    }

    normalizePowerConfig(next);
}

bool handleConfigPost(String& error)
{
    BeaconConfig next = config;
    applyPostParameters(next);

    if(!writeConfigFile(next, error))
    {
        return false;
    }

    config = next;
    applyPowerConfig();

    if(isRadioReady && !isPTTPressed)
    {
        startRX();
    }
    return true;
}

const char* wifiModeName();

void setupWebServer()
{
    Serial << __FUNCTION__ << endl;
    server.on("/", HTTP_GET, []()
    {
        Serial.printf("GET / heap=%d\n", ESP.getFreeHeap());
        sendIndexHtml();
    });
    server.on("/config.txt", HTTP_GET, []()
    {
        markWebRequest();
        Serial.printf("GET /config.txt heap=%d\n", ESP.getFreeHeap());
        File file = LittleFS.open("/config.txt", "r");
        if(!file)
        {
            sendTextResponse(404, "text/plain", "config.txt not found");
            return;
        }
        server.sendHeader("Cache-Control", "no-store");
        server.sendHeader("Connection", "close");
        server.setContentLength(CONTENT_LENGTH_UNKNOWN);
        server.send(200, "text/plain", "");
        while(file.available())
        {
            String line = readLine(file);
            if(line.startsWith("WifiPassword="))
            {
                line = config.wifiPassword.isEmpty() ? "WifiPassword=" : "WifiPassword=<redacted>";
            }
            server.sendContent(line);
            server.sendContent("\n");
        }
        server.sendContent("");
        file.close();
        server.client().stop();
    });
    server.on("/index.html", HTTP_GET, []()
    {
        Serial.printf("GET /index.html heap=%d\n", ESP.getFreeHeap());
        sendIndexHtml();
    });
    server.on("/api/config", HTTP_GET, []()
    {
        handleApiConfig();
    });
    server.on("/api/config", HTTP_POST, []()
    {
        String error;
        if(!handleConfigPost(error))
        {
            sendTextResponse(500, "text/plain", error);
            return;
        }
        handleApiConfig();
    });
    server.on("/api/heap", HTTP_GET, []()
    {
        webResponse.reset();
        webResponse.printf("{\"free\":%u,\"largest\":%u,\"minFree\":%u,",
            ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap());
        webResponse.printf("\"psramSize\":%u,\"psramFree\":%u,\"psramMinFree\":%u,\"psramLargest\":%u,",
            ESP.getPsramSize(),
            ESP.getFreePsram(),
            ESP.getMinFreePsram(),
            heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        webResponse.printf("\"flashSize\":%u,\"flashSpeed\":%u,\"sketchSize\":%u,\"freeSketchSpace\":%u,",
            ESP.getFlashChipSize(),
            ESP.getFlashChipSpeed(),
            ESP.getSketchSize(),
            ESP.getFreeSketchSpace());
        webResponse.printf("\"littlefsTotal\":%u,\"littlefsUsed\":%u,",
            LittleFS.totalBytes(),
            LittleFS.usedBytes());
        webResponse.printf("\"chatCapacity\":%u,\"chatStored\":%u,\"chatInPsram\":%s,",
            m_rsMs1aChatLog.capacity(),
            m_rsMs1aChatLog.size(),
            m_rsMs1aChatLog.inPsram() ? "true" : "false");
        webResponse.printf("\"webResponseCapacity\":%u,\"webResponseInPsram\":%s,",
            static_cast<unsigned>(webResponse.capacity()),
            webResponseInPsram ? "true" : "false");
        webResponse.printf("\"wifiMode\":\"%s\",\"wifiStations\":%u,\"wifiWatchdogRestarts\":%u,",
            wifiModeName(),
            m_isAp ? WiFi.softAPgetStationNum() : 0,
            m_wifiWatchdogRestarts);
        webResponse.printf("\"lastWebRequestMillis\":%lu,\"lastApStartMillis\":%lu}",
            static_cast<unsigned long>(m_lastWebRequestMillis),
            static_cast<unsigned long>(m_lastApStartMillis));
        sendBufferedResponse(200, "application/json");
    });
    server.on("/api/messages", HTTP_GET, []()
    {
        writeChatJson();
    });
    server.on("/api/messages", HTTP_POST, []()
    {
        handleApiMessagePost(true);
    });
    server.on("/api/debug", HTTP_GET, []()
    {
        writeDebugJson();
    });
    server.on("/api/debug", HTTP_POST, []()
    {
        handleApiMessagePost();
    });
    server.on("/api/chat", HTTP_GET, []()
    {
        writeChatJson();
    });
    server.on("/api/chat", HTTP_POST, []()
    {
        handleApiMessagePost(true);
    });
    server.on("/api/gps", HTTP_GET, []()
    {
        writeGpsJson();
    });
    server.on("/api/gps", HTTP_POST, []()
    {
        handleApiGpsPost();
    });
    server.on("/api/testtx", HTTP_POST, []()
    {
        bool queued = triggerTestTransmission("web");
        webResponse.reset();
        webResponse.print(queued ? "{\"queued\":true}" : "{\"queued\":false}");
        sendBufferedResponse(queued ? 200 : 409, "application/json");
    });
    server.on("/index.html", HTTP_POST, []()
    {
        Serial.printf("POST /index.html heap=%d\n", ESP.getFreeHeap());
        String error;
        if(!handleConfigPost(error))
        {
            sendTextResponse(500, "text/plain", error);
            return;
        }
        sendIndexHtml();
    });
    server.onNotFound([]()
    {
        Serial << "Processing onNotFound!" << endl;
        if(server.method() == HTTP_OPTIONS)
        {
            sendTextResponse(200, "text/plain", "");
        }
        else
        {
            sendTextResponse(404, "text/plain", "Not found");
        }
    });

    server.begin();
}

/////////////////// Functions for reading/writing Wifi networks from networks.txt

#define MAX_WIFI 10
int nNetworks;
struct
{
    String id;
    String pw;
} networks[MAX_WIFI];

void setDefaultAccessPointNetwork()
{
    nNetworks = 1;
    networks[0].id = "D-StarBeacon";
    networks[0].pw = "D-StarBeacon";
}

// FIXME: For now, we don't uspport wifi networks that contain newline or null characters
// ... would require a more sophisicated file format (currently one line SSID; one line Password
void setupWifiList()
{
    nNetworks = 0;
    File file = LittleFS.open("/networks.txt", "r");
    if(!file)
    {
        Serial.println("There was an error opening the file '/networks.txt' for reading");
        setDefaultAccessPointNetwork();
        return;
    }
    int i = 0;

    while(file.available() && i < MAX_WIFI)
    {
        String line = readLine(file);  //file.readStringUntil('\n');
        line.trim();
        if(!file.available())
        {
            break;
        }
        String password = readLine(file); // file.readStringUntil('\n');
        password.trim();
        if(!line.isEmpty())
        {
            networks[i].id = line;
            networks[i].pw = password;
            i++;
        }
    }
    nNetworks = i;
    if(nNetworks == 0)
    {
        Serial.println("No usable WiFi networks configured; using default access point credentials");
        setDefaultAccessPointNetwork();
        return;
    }
    Serial.print(i);
    Serial.println(" networks in networks.txt\n");
    for(int j = 0; j < i; j++)
    {
        Serial.print(networks[j].id);
        Serial.println(": configured");
    }
}

void startAP()
{
    Serial.println("Activating access point mode");
    WiFi.persistent(false);
    WiFi.disconnect(true);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.setSleep(false);
    Serial.println(WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0)) ? "Ready" : "Failed!");
    bool apStarted = networks[0].pw.length() >= 8 ?
                     WiFi.softAP(networks[0].id.c_str(), networks[0].pw.c_str()) :
                     WiFi.softAP(networks[0].id.c_str());
    Serial.println(apStarted ? "AP started" : "AP start failed");

    Serial.println("Wait 100 ms for AP_START...");
    delay(100);

    IPAddress myIP = WiFi.softAPIP();
    config.ipaddr = myIP.toString();
    m_isAp = true;
    m_lastApStartMillis = millis();
    m_lastWebRequestMillis = 0;
}
const char* wifiModeName()
{
    wifi_mode_t mode = WiFi.getMode();
    if(mode == WIFI_STA)
    {
        return "sta";
    }
    if(mode == WIFI_AP)
    {
        return "ap";
    }
    if(mode == WIFI_AP_STA)
    {
        return "ap+sta";
    }
    return "off";
}

#define MAXWIFIDELAY 20

bool parseIpAddress(const String& value, IPAddress& ip)
{
    String trimmed = value;
    trimmed.trim();
    return !trimmed.isEmpty() && ip.fromString(trimmed);
}

bool connectConfiguredWifiClient()
{
    if(config.wifiMode != "client" || config.wifiSsid.isEmpty())
    {
        return false;
    }

    Serial.printf("[wifi] Client mode requested for SSID \"%s\"\n",
                  config.wifiSsid.c_str());
    WiFi.persistent(false);
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(true);

    if(!config.wifiDhcp)
    {
        IPAddress ip;
        IPAddress gateway;
        IPAddress subnet;
        IPAddress dns;
        bool ipOk = parseIpAddress(config.wifiStaticIp, ip);
        bool gatewayOk = parseIpAddress(config.wifiGateway, gateway);
        bool subnetOk = parseIpAddress(config.wifiSubnet, subnet);
        bool dnsOk = parseIpAddress(config.wifiDns, dns);
        if(ipOk && gatewayOk && subnetOk)
        {
            if(dnsOk)
            {
                WiFi.config(ip, gateway, subnet, dns);
            }
            else
            {
                WiFi.config(ip, gateway, subnet);
            }
            Serial.printf("[wifi] Static IP requested: ip=%s gw=%s subnet=%s dns=%s\n",
                          ip.toString().c_str(),
                          gateway.toString().c_str(),
                          subnet.toString().c_str(),
                          dnsOk ? dns.toString().c_str() : "(dhcp/default)");
        }
        else
        {
            Serial.println("[wifi] Static TCP settings invalid; falling back to DHCP");
            WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
        }
    }
    else
    {
        WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
    }

    if(config.wifiSecurity == "open")
    {
        WiFi.begin(config.wifiSsid.c_str());
    }
    else
    {
        WiFi.begin(config.wifiSsid.c_str(), config.wifiPassword.c_str());
    }

    for(int cnt = 0; WiFi.status() != WL_CONNECTED && cnt < MAXWIFIDELAY; cnt++)
    {
        delay(500);
        Serial.print('.');
    }
    Serial.println();

    if(WiFi.status() != WL_CONNECTED)
    {
        Serial.println("[wifi] Client connection failed; starting AP fallback");
        return false;
    }

    config.ipaddr = WiFi.localIP().toString();
    m_isAp = false;
    Serial.printf("[wifi] Client connected: ip=%s gw=%s rssi=%d\n",
                  WiFi.localIP().toString().c_str(),
                  WiFi.gatewayIP().toString().c_str(),
                  WiFi.RSSI());
    return true;
}

void setupWifiConnection()
{
    if(config.wifiMode == "client" && !config.wifiSsid.isEmpty())
    {
        if(!connectConfiguredWifiClient())
        {
            startAP();
            Serial.print("AP IP address: ");
            Serial.println(WiFi.softAPIP());
        }
        setupWebServer();
        return;
    }

    Serial.println("Access point WiFi mode");
    WiFi.persistent(false);
    startAP();
    Serial.print("AP IP address: ");
    Serial.println(WiFi.softAPIP());
    setupWebServer();
}

void maintainWifi()
{
    static uint32_t lastWifiWatchdogMillis{0};
    if(millis() - lastWifiWatchdogMillis < 10000)
    {
        return;
    }
    lastWifiWatchdogMillis = millis();

    if(m_isAp)
    {
        uint32_t now = millis();
        wifi_mode_t mode = WiFi.getMode();
        uint8_t stationCount = WiFi.softAPgetStationNum();
        if(mode != WIFI_AP || WiFi.softAPIP() != IPAddress(192, 168, 4, 1))
        {
            m_wifiWatchdogRestarts++;
            Serial.printf("[wifi] AP watchdog restart #%u mode=%d ip=%s stations=%u lastWebAge=%lu ms\n",
                          m_wifiWatchdogRestarts,
                          static_cast<int>(mode),
                          WiFi.softAPIP().toString().c_str(),
                          stationCount,
                          m_lastWebRequestMillis == 0 ? 0UL : static_cast<unsigned long>(now - m_lastWebRequestMillis));
            server.stop();
            startAP();
            server.begin();
        }
        return;
    }

    if(WiFi.status() != WL_CONNECTED)
    {
        m_wifiWatchdogRestarts++;
        Serial.printf("[wifi] STA disconnected; starting AP fallback #%u\n", m_wifiWatchdogRestarts);
        server.stop();
        startAP();
        server.begin();
    }
}

long lastBEaconTime{0};
long getGPSTime()
{
    time_t t_of_day{1618227800};
    struct tm t;
    if(gps.date.isValid())
    {
        t.tm_year = gps.date.year() - 1900;
        t.tm_mon = gps.date.month() - 1;         // Month, 0 - jan
        t.tm_mday = gps.date.day();          // Day of the month
        t.tm_hour = gps.time.hour();
        t.tm_min =  gps.time.minute();
        t.tm_sec = gps.time.second();
        t_of_day = mktime(&t);
    }
    return t_of_day;
}
//--------------------------------------------------setup()-------------------------------------------

void gpsTask(void* /*parameters*/)
{
    while(true)
    {
        while(gpsSerial.available() > 0)
        {
            auto ch = gpsSerial.read();
            gps.encode(ch);
            //        Serial.write(ch);
        }
        taskYIELD();
    }
}
void bluetoothTask(void* /*parameters*/)
{
    uint8_t readBTByte{0};
    while(true)
    {
        if(m_DStarData.hasSpaceInBuffer(QUEUE_SIZE))
        {
            //if buffer has some space, request more data
            if(isPTTPressed &&
               bluetoothXOFF)
            {
                bluetoothXOFF = false;
                serialBT.write(0x11);//XON
                //            Serial << "TX buffer is ready:" << m_DStarData.comBuffer.size() << endl;;
            }
            while(serialBT.available() > 0)
            {
                auto ch = serialBT.read();
                plainDataBTRXBuff[readBTByte] = ch;
                readBTByte++;
                if(readBTByte == DStarDV::BYTES_PER_PACKET_FAST)
                {
                    //                Serial << "Adding full: " << uint(DStarDV::BYTES_PER_PACKET_FAST) << endl;
                    m_DStarData.setDPRS(plainDataBTRXBuff, sizeof(plainDataBTRXBuff), config.isFastDataEnabled);
                    readBTByte = 0;
                    break;
                }
            }
            if(readBTByte != 0)//send the rest from the buffer
            {
                //            Serial << "Adding rest: " << uint(readBTByte) << endl;
                m_DStarData.setDPRS(plainDataBTRXBuff, readBTByte, config.isFastDataEnabled);
                readBTByte = 0;
            }
        }
        else
        {
            if(!bluetoothXOFF)
            {
                //            Serial << "TX buffer is full:" << m_DStarData.comBuffer.size() << endl;
                serialBT.write(0x13);//XOFF
                bluetoothXOFF = true;
            }
        }
        taskYIELD();
    }
}

void setup()
{
    pinMode(BUILTIN_LED, OUTPUT);
    Serial.begin(115200);
    Serial.printf("[boot] heap free=%u largest=%u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    setupMemoryBuffers();
    gpsSerial.begin(9600, SERIAL_8N1, GPS_TX, GPS_RX);
    // We only use Classic BT (SPP) — release BLE host + controller memory before BT init.
    // Must be called before serialBT.begin() / esp_bt_controller_init().
    // Frees ~30-70 KB of heap that would otherwise be reserved for the BLE stack.
    esp_bt_mem_release(ESP_BT_MODE_BLE);
    Serial.printf("[bt-mem-release] heap free=%u largest=%u\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    serialBT.begin("D-Star Beacon");
    m_DStarData.setDataOutput(&appDataOutput);
    Wire.begin(SDA, SCL);
    Serial.println("Initializing LittleFS");
    if(!LittleFS.begin(true))
    {
        Serial.println("An Error has occurred while mounting LittleFS");
    }
    else
    {
        Serial.println("Reading initial configuration");
        readConfig();
    }
    setupPowerManagement();
    display.init();
    display.flipScreenVertically();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);
    repaintDisplay();//to show something's happening ASAP after power on
    m_bitSlicer.setHeaderBuffer(headerRXTXBuffer, DSTAR::RF_HEADER_SIZE * 2); //TODO refactore to constrctor
    memset(m_dStarMsg, 0x20, DStarDV::DSTAR_MSG_SIZE);
    m_dStarMsg[DStarDV::DSTAR_MSG_SIZE] = 0x00;

    setupWifiList();
    setupWifiConnection();

    lastBEaconTime = getGPSTime();
    radio.reset();
    Serial.print(F("Initializing ... "));
    pinMode(LORA_IO2, OUTPUT);
    pinMode(LORA_IO1, INPUT);
    bool radioInitOk = true;
    radioInitOk &= checkLoraState(radio.beginFSK(receiveFrequencyMHz(), 4.8f, 4.8 * 0.25f, 25.0f, config.txPower, 48, false));
    radioInitOk &= checkLoraState(radio.setEncoding(RADIOLIB_ENCODING_NRZ));
    radioInitOk &= checkLoraState(radio.setDataShaping(RADIOLIB_SHAPING_0_5));
    radioInitOk &= checkLoraState(radio.setSyncWord(syncWord, sizeof(syncWord)));

    txQueue = xQueueCreate(QUEUE_SIZE, DStarDV::DSTAR_FRAME_SIZE);
    if(txQueue == nullptr)
    {
        Serial.println("[queue] Failed to create TX queue");
        radioInitOk = false;
    }
    xTaskCreatePinnedToCore(gpsTask, "GPS", 2048, NULL, 1, NULL, 1);
    if(txQueue != nullptr)
    {
        xTaskCreatePinnedToCore(bluetoothTask, "BTTask", 10000, NULL, 1, NULL, 1);
    }
    isRadioReady = radioInitOk;
    if(isRadioReady)
    {
        startRX();
    }
}

String formatDPRSString(String callsign, String symbol, double lat, double lon, int alt, String message)
{
    //OK1CHP-1>API705,DSTAR*:!4946.70N/01329.43E-/A=001198TTGO Esp32 rulez!\r
    double absLat = fabs(lat);
    double absLon = fabs(lon);
    int deg_lat = int(absLat);
    double min_lat = (absLat - deg_lat) * 60.0f;
    int deg_lon = int(absLon);
    double min_lon = (absLon - deg_lon) * 60.0f;
    char buff_lat[9];
    char buff_long[10];
    snprintf(buff_lat, sizeof(buff_lat), "%02d%05.2f%c", deg_lat, min_lat, (lat >= 0.0f) ? 'N' : 'S');
    snprintf(buff_long, sizeof(buff_long), "%03d%05.2f%c", deg_lon, min_lon, (lon >= 0.0f) ? 'E' : 'W');

    char buff_alt[7];
    snprintf(buff_alt, sizeof(buff_alt), "%06d", alt);
    symbol = symbol.length() == 2 ? symbol : "/[";
    return String(callsign
                  + ">API705,DSTAR*:!"
                  + String(buff_lat)
                  + symbol[0]
                  + String(buff_long)
                  + symbol[1]
                  + "/A=" + String(buff_alt)
                  + message
                  + "\r");
}


void resetTXData()
{
    preambleBitPos = 0;
    headerBitPos = 0;
    frameDataBitPos = 0;
    stoppingFramePos = 0;
    isFirstFrame = true;
}

auto m_lastTime = millis();
void handleSerialCommand(const String& cmd)
{
    if(cmd == "status" || cmd == "s")
    {
        wifi_mode_t mode = WiFi.getMode();
        Serial.printf("[status] WiFi mode: %s\n", wifiModeName());
        if(WiFi.status() == WL_CONNECTED)
        {
            Serial.printf("[status] SSID: %s  RSSI: %d dBm\n",
                WiFi.SSID().c_str(), WiFi.RSSI());
            Serial.printf("[status] IP: %s  GW: %s\n",
                WiFi.localIP().toString().c_str(),
                WiFi.gatewayIP().toString().c_str());
        }
        else if(mode == WIFI_AP || mode == WIFI_AP_STA)
        {
            uint32_t now = millis();
            Serial.printf("[status] AP IP: %s stations=%u watchdogRestarts=%u lastWebAge=%lu ms\n",
                WiFi.softAPIP().toString().c_str(),
                WiFi.softAPgetStationNum(),
                m_wifiWatchdogRestarts,
                m_lastWebRequestMillis == 0 ? 0UL : static_cast<unsigned long>(now - m_lastWebRequestMillis));
        }
        else
        {
            Serial.println("[status] WiFi not connected");
        }
        Serial.printf("[status] Heap free=%d  largest=%d  minEver=%d\n",
            ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap());
        Serial.printf("[status] PSRAM size=%u free=%u minEver=%u largest=%u chat=%u %s response=%u %s\n",
            ESP.getPsramSize(),
            ESP.getFreePsram(),
            ESP.getMinFreePsram(),
            heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
            m_rsMs1aChatLog.capacity(),
            m_rsMs1aChatLog.inPsram() ? "psram" : "internal",
            static_cast<unsigned>(webResponse.capacity()),
            webResponseInPsram ? "psram" : "internal");
        Serial.printf("[status] Flash size=%u speed=%u sketch=%u freeSketch=%u LittleFS=%u/%u\n",
            ESP.getFlashChipSize(),
            ESP.getFlashChipSpeed(),
            ESP.getSketchSize(),
            ESP.getFreeSketchSpace(),
            LittleFS.usedBytes(),
            LittleFS.totalBytes());
        Serial.printf("[status] RF rx=%.3f MHz tx=%.3f MHz pwr=%u dBm duplex=%s\n",
            receiveFrequencyMHz(), transmitFrequencyMHz(), config.txPower,
            isDuplexEnabled() ? "true" : "false");
        Serial.printf("[status] Power profile=%s status=%s chargeRequest=%s chargerEnabled=%s reason=%s\n",
            config.batteryProfile.c_str(),
            powerStatusText().c_str(),
            config.batteryChargingEnabled ? "true" : "false",
            m_effectiveBatteryChargingAllowed ? "true" : "false",
            m_lastPowerDisableReason);
        if(isPmuReady)
        {
            Serial.printf("[status] Battery=%s batt=%u mV vbus=%u mV sys=%u mV\n",
                power->isBatteryConnect() ? "present" : "not-present",
                power->getBattVoltage(),
                power->getVbusVoltage(),
                power->getSystemVoltage());
        }
    }
    else if(cmd == "reboot" || cmd == "r")
    {
        Serial.println("Rebooting...");
        Serial.flush();
        ESP.restart();
    }
    else if(cmd == "testtx" || cmd == "tx")
    {
        triggerTestTransmission("serial");
    }
    else if(cmd.length() > 0)
    {
        Serial.println("Commands: status (s)  testtx (tx)  reboot (r)");
    }
}

void loop()
{
    server.handleClient();
    maintainWifi();
    flushStaleRsMs1aRxLine();

    // Handle serial console commands
    static String serialBuf;
    while(Serial.available())
    {
        char c = Serial.read();
        if(c == '\n' || c == '\r')
        {
            serialBuf.trim();
            handleSerialCommand(serialBuf);
            serialBuf = "";
        }
        else
        {
            serialBuf += c;
        }
    }

    //run each 1s
    if(millis() - m_lastTime > 1000)
    {
        m_lastTime = millis();
        m_RXDataShownSeconds = m_RXDataShownSeconds > 0 ? m_RXDataShownSeconds - 1 : m_RXDataShownSeconds;
        if(!m_isRxOrTxActive)
        {
            repaintDisplay();
        }
        // Print heap every 10s
        static int heapLogCounter = 0;
        if(++heapLogCounter >= 10)
        {
            heapLogCounter = 0;
            Serial.printf("[heap] free=%d min=%d largest=%d\n",
                          ESP.getFreeHeap(), ESP.getMinFreeHeap(),
                          ESP.getMaxAllocHeap());
        }
    }

    static uint32_t lastBeaconMillis{0};
    if(!isPTTPressed &&
       config.beaconInterval &&
       hasUsableLocation())
    {
        bool shouldBeacon = false;
        if(gps.time.isUpdated() && gps.time.isValid())
        {
            auto newSecond = getGPSTime();
            Serial << newSecond << endl;
            if(newSecond % config.beaconInterval == 0
               && lastBEaconTime != newSecond)
            {
                lastBEaconTime = newSecond;
                lastBeaconMillis = millis();
                shouldBeacon = true;
            }
            else
            {
                m_timeToBeacon = config.beaconInterval - newSecond + lastBEaconTime;
            }
        }
        else
        {
            uint32_t intervalMs = config.beaconInterval * 1000UL;
            uint32_t elapsed = millis() - lastBeaconMillis;
            if(lastBeaconMillis == 0 || elapsed >= intervalMs)
            {
                lastBeaconMillis = millis();
                shouldBeacon = true;
                m_timeToBeacon = config.beaconInterval;
            }
            else
            {
                m_timeToBeacon = (intervalMs - elapsed) / 1000UL;
            }
        }
        if(shouldBeacon)
        {
            prepareDPRS(formatDPRSString(config.callsign +
                                         (config.callsignSuffix.isEmpty() ? "" : ("-" + config.callsignSuffix)),
                                         config.aprsSymbol,
                                         activeLatitude(),
                                         activeLongitude(),
                                         activeAltitudeFeet(),
                                         config.dprsMsg));
        }
    }
    if(txQueue != nullptr && uxQueueMessagesWaiting(txQueue) && !isPTTPressed)
    {
        startTX();
    }

    if(isPTTPressed && stopTx)
    {
        startRX();
        stopTx = false;
        resetTXData();
    }

    if(receivedPacket)
    {
        Serial << endl << "RX Stopped" << endl;
        receivedPacket = false;
        m_RXDataShownSeconds = RX_SCREEN_TIMEOUT_SECONDS;
        m_afc = radio.getAFCError();
        Serial << "You are of:" << m_afc << "Hz from carrier.";
        radio.receiveDirect();//reset IRQ flags
        if(m_bitSlicer.haveHeader())
        {
            decodeHeader(headerRXTXBuffer);
        }
        if(m_DStarData.haveDStarMsg())
        {
            memcpy(m_dStarMsg, m_DStarData.getDStarMsg(), DStarDV::DSTAR_MSG_SIZE);
            m_dStarMsg[DStarDV::DSTAR_MSG_SIZE] = 0x00;
            m_lastRxMessageMillis = millis();
        }
        startRX();
    }
    if(m_bitSlicer.isEvenDataReady())
    {
        m_DStarData.receiveData(m_bitSlicer.getEvenData());
    }
    if(m_bitSlicer.isOddDataReady())
    {
        m_DStarData.receiveData(m_bitSlicer.getOddData());
    }
    if(m_bitSlicer.isSyncDataReady())
    {
        m_DStarData.receiveSyncData(m_bitSlicer.getSyncData());
    }
}

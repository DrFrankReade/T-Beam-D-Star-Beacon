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
#include "rsms1_picture.h"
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
body{font:15px Arial;margin:10px;max-width:920px;color:#111}button,input,select,textarea{font:inherit}button{margin:4px 4px 4px 0}label{display:block}input,select,textarea{width:100%;box-sizing:border-box;margin:2px 0 7px;padding:5px}input[type=checkbox]{width:auto}textarea{height:7em}fieldset{border:1px solid #bbb;margin:10px 0;padding:8px}legend{font-weight:bold}.p{display:none}.on{display:block}.g{display:grid;grid-template-columns:1fr 1fr;gap:6px 10px}.s,.note{color:#333;white-space:pre-line}.note{font-size:13px;margin:2px 0 7px}.chat{height:48vh;min-height:260px;overflow:auto;border:1px solid #bbb;background:#fafafa;padding:7px}.gpslog{height:32vh;min-height:170px;overflow:auto;border:1px solid #bbb;background:#fafafa;padding:7px;margin:8px 0;white-space:pre-line}.b{max-width:78%;margin:5px 0;padding:6px 8px;border-radius:6px;white-space:pre-wrap;overflow-wrap:anywhere}.rxm{background:#e9eef5;margin-right:auto}.txm{background:#e7f3e7;margin-left:auto}.meta{font-size:12px;color:#555;margin-bottom:2px}.empty{color:#666;padding:8px}.dest,.sendrow,.row{display:flex;gap:8px;align-items:center}.dest{margin-top:7px}.dest label{margin:0}.dest input{width:8.5em;margin:0}.sendrow{align-items:stretch}.sendrow label{flex:1}.sendrow button{width:auto;min-width:76px;padding:6px 12px}.msg{height:4.2em}.foot{margin-top:4px}.picgrid{display:grid;grid-template-columns:1fr 1fr;gap:10px}.pane{border:1px solid #bbb;padding:8px}.pic{width:100%;height:auto;max-width:320px;background:#eee;border:1px solid #bbb}.mini{width:5.5em}.grow{flex:1}.bar{height:8px;background:#ddd;margin:4px 0}.bar span{display:block;height:100%;background:#49795f;width:0}@media(max-width:720px){.g,.picgrid{display:block}.sendrow{display:flex}.dest,.row{flex-wrap:wrap}.b{max-width:92%}}
</style></head><body><h2>T-Beam D-Star Beacon</h2><button id=mb onclick="tab('m')">Messages</button><button id=pb onclick="tab('p')">Pictures</button><button id=gb onclick="tab('g')">GPS</button><button id=cb onclick="tab('c')">Config</button>
<section id=m class=p><form id=mf><input type=hidden name=AppPayloadToMode value=destination><div id=cl class=chat></div><div class=dest><label for=dc>Destination call sign</label><input id=dc name=DestinationCallsign maxlength=8 autocomplete=off autocapitalize=characters></div><div class=sendrow><label>Transmit Text<textarea class=msg name=AppMessage maxlength=128></textarea></label><button id=sb>Send</button></div><div><span id=cc class=s>0/128</span> <span id=ms class=s></span></div><div id=rt class="s foot"></div></form></section>
<section id=p class=p><div class=picgrid><div class=pane><b>Received Picture</b><br><canvas id=prx class=pic width=320 height=240></canvas><div id=pm class=s></div><div id=pbar class=bar><span></span></div></div><div class=pane><b>Transmit Picture</b><br><canvas id=ptx class=pic width=320 height=240></canvas><form id=pf><label>Image file<input id=pfile type=file accept=image/*></label><div class=row><label class=grow>Destination call sign<input name=PictureDestination maxlength=8 autocomplete=off autocapitalize=characters></label><label class=mini>Picture #<input name=PictureNumber type=number min=0 max=255 value=68></label><label class=mini>Quality<select name=PictureQuality><option value=25>25%</option><option value=50>50%</option><option value=75 selected>75%</option></select></label><label class=mini>Size<select name=PictureSize><option value=160x120>160x120</option><option value=320x240 selected>320x240</option><option value=640x480>640x480</option></select></label></div><label>Attached message<input name=PictureMessage maxlength=80></label><label><input name=PictureUseGps type=checkbox> Current GPS position</label><button id=psb>Send Picture</button><span id=pts class=s></span></form></div></div></section>
<section id=g class=p><form id=gf><div id=gs class=s></div><div id=gl class=gpslog></div><div class=g><label><input name=UseManualLocation type=checkbox> Use manual coordinates</label><span></span><label>Latitude<input name=ManualLatitude type=number step=.000001 min=-90 max=90></label><label>Longitude<input name=ManualLongitude type=number step=.000001 min=-180 max=180></label><label>Altitude ft<input name=ManualAltitudeFeet type=number step=1></label></div><button>Save GPS</button><span id=gpss class=s></span></form></section>
<section id=c class=p><form id=cf><input type=hidden name=_form value=1>
<fieldset><legend>D-Star</legend><div class=g><label>My call<input name=Callsign maxlength=8></label><label>Rig ID<input name=RigId maxlength=4></label><label>YOUR call<input name=Companion maxlength=8></label><label>RPT1<input name=Repeater maxlength=8></label><label>RPT2<input name=Destination maxlength=8></label></div></fieldset>
<fieldset><legend>RF</legend><div class=g><label>RX MHz<input name=QRT></label><label>TX MHz, 0=simplex<input name=TxQRT></label><label>Trim kHz<input name=Offset type=number step=.001></label><label>Power dBm<input name=PWR type=number min=2 max=17></label><label><input name=useFastData type=checkbox> Fast data TX</label></div></fieldset>
<fieldset><legend>DPRS Beacon</legend><div class=g><label>DPRS<input name=dprsMsg maxlength=67></label><label>Native DV<input name=dStarMsg maxlength=20></label><label>Beacon s<input name=BeaconInterval type=number></label><label>APRS SSID<input name=Suffix type=number min=0 max=15></label><label>APRS symbol<input name=aprsSymbol maxlength=2></label><label><input name=useFastGPS type=checkbox> Fast data GPS</label></div></fieldset>
<fieldset><legend>WiFi</legend><div class=note>WiFi mode and network changes take effect after reboot. Client mode uses the SSID entered here and falls back to the local access point if it cannot connect.</div><div class=g><label>WiFi mode<select name=WifiMode><option value=ap>Access point</option><option value=client>Client with AP fallback</option></select></label><label>WiFi SSID<input name=WifiSsid maxlength=32></label><label>WiFi password<input name=WifiPassword type=password maxlength=64 placeholder="leave blank to keep current"></label><label>WiFi security<select name=WifiSecurity><option value=wpa2>WPA/WPA2 Personal</option><option value=open>Open</option></select></label><label><input name=WifiDhcp type=checkbox> Use DHCP</label><label>Static IP<input name=WifiStaticIp placeholder="192.168.1.50"></label><label>Gateway<input name=WifiGateway placeholder="192.168.1.1"></label><label>Subnet<input name=WifiSubnet placeholder="255.255.255.0"></label><label>DNS<input name=WifiDns placeholder="192.168.1.1"></label></div></fieldset>
<fieldset><legend>Battery and Power</legend><div class=g><label>Battery<select name=BatteryProfile><option value=no-charge>No charging</option><option value=none>No battery</option><option value=lifepo4>LiFePO4 monitor</option><option value=lipo>LiPo/Li-ion</option></select></label><label><input name=BatteryChargingEnabled type=checkbox> Enable LiPo charge</label><label>Charge mV<select name=BatteryChargeVoltageMv><option>4000</option><option>4100</option><option>4200</option></select></label><label>Charge mA<input name=BatteryChargeCurrentMa type=number min=0 max=1000 step=25></label><label>USB limit mA<input name=VbusCurrentLimitMa type=number min=100 max=2000 step=100></label><label>Warn %<input name=LowBatteryWarnPercent type=number min=5 max=20></label><label>Shutdown %<input name=LowBatteryShutdownPercent type=number min=0 max=15></label></div><div id=ps class=s></div></fieldset>
<button>Save</button><button type=button onclick=tt()>Native TX</button><span id=cs class=s></span></form></section><script>
let D=document,T=0,L=0,G=0,W0={},B=[],MI=0,LP=0,PI=0,PK='',PP=0,RQ=75,TXI=0,TXIMG=0,F=x=>D.getElementById(x),N=x=>D.getElementsByName(x)[0];function tab(x){['m','p','g','c'].forEach(y=>F(y).className='p '+(x==y?'on':''));F('mb').disabled=x=='m';F('pb').disabled=x=='p';F('gb').disabled=x=='g';F('cb').disabled=x=='c';if(x=='c')lc();if(x=='g')lg();if(x=='p'){if(!L)lc();lp()}}function v(n,x){let e=N(n);if(e)e.value=x==null?'':x}function ch(n,x){let e=N(n);if(e)e.checked=!!x}
function E(s){return String(s==null?'':s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]))}function cc(){F('cc').textContent=(N('AppMessage').value.length||0)+'/128'}
function wifiChanged(){return ['WifiMode','WifiSsid','WifiSecurity','WifiStaticIp','WifiGateway','WifiSubnet','WifiDns'].some(k=>(N(k).value||'')!=(W0[k]||''))||N('WifiDhcp').checked!=!!W0.WifiDhcp}
function fill(c){['Callsign','RigId','Companion','Repeater','Destination','QRT','TxQRT','Offset','PWR','dStarMsg','dprsMsg','BeaconInterval','Suffix','aprsSymbol','WifiMode','WifiSsid','WifiSecurity','WifiStaticIp','WifiGateway','WifiSubnet','WifiDns','BatteryChargeCurrentMa','VbusCurrentLimitMa','LowBatteryWarnPercent','LowBatteryShutdownPercent'].forEach(k=>v(k,c[k]));v('WifiPassword','');N('WifiPassword').placeholder=c.WifiPasswordSet?'leave blank to keep current':'not set';v('BatteryProfile',c.BatteryProfile||'no-charge');v('BatteryChargeVoltageMv',c.BatteryChargeVoltageMv||4200);ch('useFastData',c.useFastData);ch('useFastGPS',c.useFastGPS);ch('WifiDhcp',c.WifiDhcp!==false);ch('BatteryChargingEnabled',c.BatteryChargingEnabled);F('ps').textContent=(c.PowerStatus||'')+(c.PowerChargerEnabled?' charger enabled':(c.PowerDisableReason?' charger off: '+c.PowerDisableReason:''));W0={WifiMode:c.WifiMode||'ap',WifiSsid:c.WifiSsid||'',WifiSecurity:c.WifiSecurity||'wpa2',WifiDhcp:c.WifiDhcp!==false,WifiStaticIp:c.WifiStaticIp||'',WifiGateway:c.WifiGateway||'',WifiSubnet:c.WifiSubnet||'255.255.255.0',WifiDns:c.WifiDns||''};if(!T){v('DestinationCallsign',c.Companion||'CQCQCQ')}v('PictureDestination',c.Companion||'CQCQCQ')}async function lc(){let r=await fetch('/api/config');fill(await r.json());L=1}
function fg(g){ch('UseManualLocation',g.UseManualLocation);v('ManualLatitude',g.ManualLatitude);v('ManualLongitude',g.ManualLongitude);v('ManualAltitudeFeet',g.ManualAltitudeFeet);F('gs').textContent='Active '+(g.ActiveLocationSource||'none')+': '+(g.ActiveLatitude||'0')+', '+(g.ActiveLongitude||'0')+' alt '+(g.ActiveAltitudeFeet||0)+' ft\nGPS sats '+(g.Satellites||0)+' HDOP '+(g.HDOP||'?')+' fix '+(g.GpsLocationValid?'yes':'no')+' age '+(g.GpsLocationAgeMs||-1)+' ms\nUTC '+((g.UtcDate||'')+' '+(g.UtcTime||'')).trim()+'\nNMEA chars '+(g.CharsProcessed||0)+' sentences '+(g.SentencesWithFix||0)+' bad '+(g.FailedChecksum||0);let a=g.RemoteGps||[],r=a.map(e=>(e.utc?e.utc+' ':'')+(e.call||'?')+' '+(e.hasPictureNumber?'pic '+e.pictureNumber+' ':'')+(e.position||'')+(e.hasRange?' '+e.distanceMi+' mi '+e.bearingDeg+' deg':'')+' '+(e.source||'')).join('\n');F('gl').textContent='Remote GPS '+(g.RemoteGpsStored||0)+'/'+(g.RemoteGpsCapacity||0)+(r?'\n'+r:'\nnone')}
async function lg(){let r=await fetch('/api/gps');fg(await r.json());G=1}
function uh(s){let a=new Uint8Array((s||'').length/2);for(let i=0;i<a.length;i++)a[i]=parseInt(s.substr(i*2,2),16);return a}function hx(a){let h='0123456789ABCDEF',s='';for(let i=0;i<a.length;i++)s+=h[a[i]>>4]+h[a[i]&15];return s}
const JZ=[0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63],JY=[16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99],JC=[17,18,24,47,99,99,99,99,18,21,26,66,99,99,99,99,24,26,56,99,99,99,99,99,47,66,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99],BDY=[0,0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0],VDY=[0,1,2,3,4,5,6,7,8,9,10,11],BAY=[0,0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,125],VAY=[1,2,3,0,4,17,5,18,33,49,65,6,19,81,97,7,34,113,20,50,129,145,161,8,35,66,177,193,21,82,209,240,36,51,98,114,130,9,10,22,23,24,25,26,37,38,39,40,41,42,52,53,54,55,56,57,58,67,68,69,70,71,72,73,74,83,84,85,86,87,88,89,90,99,100,101,102,103,104,105,106,115,116,117,118,119,120,121,122,131,132,133,134,135,136,137,138,146,147,148,149,150,151,152,153,154,162,163,164,165,166,167,168,169,170,178,179,180,181,182,183,184,185,186,194,195,196,197,198,199,200,201,202,210,211,212,213,214,215,216,217,218,225,226,227,228,229,230,231,232,233,234,241,242,243,244,245,246,247,248,249,250],BDC=[0,0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0],VDC=[0,1,2,3,4,5,6,7,8,9,10,11],BAC=[0,0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,119],VAC=[0,1,2,3,17,4,5,33,49,6,18,65,81,7,97,113,19,34,50,129,8,20,66,145,161,177,193,9,35,51,82,240,21,98,114,209,10,22,36,52,225,37,241,23,24,25,26,38,39,40,41,42,53,54,55,56,57,58,67,68,69,70,71,72,73,74,83,84,85,86,87,88,89,90,99,100,101,102,103,104,105,106,115,116,117,118,119,120,121,122,130,131,132,133,134,135,136,137,138,146,147,148,149,150,151,152,153,154,162,163,164,165,166,167,168,169,170,178,179,180,181,182,183,184,185,186,194,195,196,197,198,199,200,201,202,210,211,212,213,214,215,216,217,218,226,227,228,229,230,231,232,233,234,242,243,244,245,246,247,248,249,250];
function jq(q){q=Math.max(1,Math.min(100,Math.round(q)));let s=q<50?Math.floor(5000/q):200-q*2,f=a=>a.map(v=>Math.max(1,Math.min(255,Math.floor((v*s+50)/100))));return[f(JY),f(JC)]}
function jht(b,v){let h={},c=0,k=0;for(let i=1;i<=16;i++){for(let j=0;j<b[i];j++)h[v[k++]]=[c++,i];c<<=1}return h}
const HDY=jht(BDY,VDY),HAY=jht(BAY,VAY),HDC=jht(BDC,VDC),HAC=jht(BAC,VAC);
function jseg(a,m,d){a.push(255,m,(d.length+2)>>8,(d.length+2)&255,...d)}function jdht(a,tc,th,b,v){jseg(a,196,[(tc<<4)|th,...b.slice(1),...v])}
function jhead(q){let z=jq(q),y=z[0],c=z[1],a=[255,216];jseg(a,224,[74,70,73,70,0,1,1,0,0,1,0,1,0,0]);jseg(a,219,[0,...JZ.map(i=>y[i])]);jseg(a,219,[1,...JZ.map(i=>c[i])]);jseg(a,192,[8,0,16,0,16,3,1,34,0,2,17,1,3,17,1]);jdht(a,0,0,BDY,VDY);jdht(a,1,0,BAY,VAY);jdht(a,0,1,BDC,VDC);jdht(a,1,1,BAC,VAC);jseg(a,218,[3,1,0,2,17,3,17,0,63,0]);return new Uint8Array(a)}
function jbw(){return{a:[],b:0,n:0,w:function(c,l){for(let i=l-1;i>=0;i--){this.b=(this.b<<1)|((c>>i)&1);if(++this.n==8){this.a.push(this.b);if(this.b==255)this.a.push(0);this.b=0;this.n=0}}},f:function(){if(this.n){this.b=(this.b<<(8-this.n))|((1<<(8-this.n))-1);this.a.push(this.b);if(this.b==255)this.a.push(0)}return new Uint8Array(this.a)}}}
let JCO=[];for(let u=0;u<8;u++){JCO[u]=[];for(let x=0;x<8;x++)JCO[u][x]=Math.cos(((2*x+1)*u*Math.PI)/16)}
function jdct(s,q){let o=new Array(64);for(let v=0;v<8;v++)for(let u=0;u<8;u++){let m=0;for(let y=0;y<8;y++)for(let x=0;x<8;x++)m+=(s[y*8+x]-128)*JCO[u][x]*JCO[v][y];let cu=u?1:.70710678118,cv=v?1:.70710678118;o[v*8+u]=Math.round(.25*cu*cv*m/q[v*8+u])}return o}
function jcat(v){let a=Math.abs(v),n=0;while(a){n++;a>>=1}return n}function jamb(v,n){return v>=0?v:(1<<n)+v-1}
function jeb(co,dc,hd,ha,bw){let d=co[0]-dc,n=jcat(d),h=hd[n];bw.w(h[0],h[1]);if(n)bw.w(jamb(d,n),n);let z=0;for(let i=1;i<64;i++){let v=co[JZ[i]];if(v==0){z++;continue}while(z>15){h=ha[240];bw.w(h[0],h[1]);z-=16}n=jcat(v);h=ha[z*16+n];bw.w(h[0],h[1]);bw.w(jamb(v,n),n);z=0}if(z){h=ha[0];bw.w(h[0],h[1])}return co[0]}
function jscan(img,q){let z=jq(q),Y=new Array(256),CB=new Array(64),CR=new Array(64),Cb=new Array(256),Cr=new Array(256);for(let i=0,p=0;i<256;i++,p+=4){let r=img[p],g=img[p+1],b=img[p+2];Y[i]=.299*r+.587*g+.114*b;Cb[i]=-.168736*r-.331264*g+.5*b+128;Cr[i]=.5*r-.418688*g-.081312*b+128}for(let y=0;y<8;y++)for(let x=0;x<8;x++){let p=(y*2)*16+x*2;CB[y*8+x]=(Cb[p]+Cb[p+1]+Cb[p+16]+Cb[p+17])*.25;CR[y*8+x]=(Cr[p]+Cr[p+1]+Cr[p+16]+Cr[p+17])*.25}let bw=jbw(),dy=0,dc1=0,dc2=0,blk=new Array(64),pos=[[0,0],[8,0],[0,8],[8,8]];for(let k=0;k<4;k++){let ox=pos[k][0],oy=pos[k][1];for(let y=0;y<8;y++)for(let x=0;x<8;x++)blk[y*8+x]=Y[(oy+y)*16+ox+x];dy=jeb(jdct(blk,z[0]),dy,HDY,HAY,bw)}dc1=jeb(jdct(CB,z[1]),dc1,HDC,HAC,bw);dc2=jeb(jdct(CR,z[1]),dc2,HDC,HAC,bw);return bw.f()}
let JH={};function jh(q){q=Math.max(1,Math.min(100,parseInt(q||75)));return JH[q]||(JH[q]=jhead(q))}
async function dt(t){try{let bl=new Blob([jh(RQ),uh(t.hex),new Uint8Array([255,217])],{type:'image/jpeg'}),bm=await createImageBitmap(bl),c=F('prx');c.getContext('2d').drawImage(bm,t.x*16,t.y*16,16,16);if(bm.close)bm.close()}catch(e){}}
function rq(r){let o=r&7;return o==0?25:(o==1?50:75)}
function rp(m){let cv=F('prx'),c=cv.getContext('2d'),w=m.width||320,h=m.height||240;if(cv.width!=w)cv.width=w;if(cv.height!=h)cv.height=h;if(!m.enabled){F('pm').textContent='Picture PSRAM unavailable';return}RQ=m.quality||rq(m.record||10);let k=[m.sequence,m.record,w,h].join('|');if(k!=PK){PK=k;PI=0;c.fillStyle='#eee';c.fillRect(0,0,w,h)}let pct=m.tileCount?Math.round(100*(m.receivedTiles||0)/m.tileCount):0;F('pbar').firstChild.style.width=pct+'%';F('pm').textContent='From: '+(m.source||'')+'  To: '+(m.destination||'')+'  '+(m.utc||'')+'\nPicture '+(m.sequence||0)+' record '+(m.record||0)+' '+w+'x'+h+' q'+RQ+' tiles '+(m.receivedTiles||0)+'/'+(m.tileCount||0)+' '+pct+'%\nmessage: '+(m.message||'')+'\ngps: '+(m.gps||'')+(m.metadata?'\nmetadata: '+m.metadata:'')+'\nrx frames '+(m.frameCount||0)+', meta '+(m.metadataCount||0)+', bad '+(m.rejectedCount||0)+', tx '+(m.txTileCount||0)}
async function lp(){if(PP)return;PP=1;try{let m=await (await fetch('/api/picture')).json();rp(m);let loops=0;while(m.enabled&&(m.newestTileUpdateId||0)>PI&&loops++<8){let t=await (await fetch('/api/picture/tiles?after='+PI+'&limit='+(m.tileBatchDefaultLimit||16))).json();for(let z of (t.tiles||[]))await dt(z);PI=t.nextAfter||PI;if(!t.hasMore)break}}catch(e){}PP=0}
function ps(){let s=N('PictureSize').value||'320x240',q=parseInt(N('PictureQuality').value||75),o=q==25?0:(q==50?1:2),r=0,w=320,h=240,ty=15;if(s=='160x120'){w=160;h=128;ty=8;r=o}else if(s=='640x480'){w=640;h=480;ty=30;r=16+o}else{r=8+o}return{s,w,h,tx:w/16,ty,record:r,quality:q}}
function fit(img){let P=ps(),c=F('ptx'),x=c.getContext('2d');c.width=P.w;c.height=P.h;x.fillStyle='#fff';x.fillRect(0,0,P.w,P.h);let s=Math.min(P.w/img.width,P.h/img.height),w=img.width*s,h=img.height*s;x.drawImage(img,(P.w-w)/2,(P.h-h)/2,w,h);TXI=1}
F('pfile').onchange=e=>{let f=e.target.files&&e.target.files[0];if(!f)return;let im=new Image;im.onload=()=>{TXIMG=im;fit(im);URL.revokeObjectURL(im.src)};im.src=URL.createObjectURL(f)}
async function tileScan(sx,sy,q,max){let x=F('ptx').getContext('2d');for(let qq=q;qq>=25;qq-=10){let sc=jscan(x.getImageData(sx,sy,16,16).data,qq);if(sc.length<=max)return sc;await new Promise(r=>setTimeout(r,0))}throw Error('tile too large')}
function dm(v,w,n){let a=Math.abs(v),d=Math.floor(a),m=(a-d)*60;return String(d).padStart(w,'0')+m.toFixed(2).padStart(5,'0')+(v>=0?n[0]:n[1])}
function dprs(g,call){let la=parseFloat(g.GpsLatitude),lo=parseFloat(g.GpsLongitude);if(!g.GpsLocationValid||!isFinite(la)||!isFinite(lo))return'';return(call||'N0CALL')+'>API31,DSTAR*:!'+dm(la,2,'NS')+'/'+dm(lo,3,'EW')+'>/RS-MS1A TX Picture'}
async function picGps(){if(!N('PictureUseGps').checked)return'';let g=await (await fetch('/api/gps')).json();if(!L)await lc();return dprs(g,N('Callsign').value||'N0CALL')}
function csn(s,d){s=String(s||d||'').trim().toUpperCase().slice(0,8);return s||d}function bhex(n){return (n&255).toString(16).toUpperCase().padStart(2,'0')}function ebyte(a,b){if(b==0||b==13||b==17||b==19||b==26||b==36||b==44||b==231||b==239||b==253||b==254||b==255)a.push(239,b^128);else a.push(b)}function pctl(src,dst,n){let h=bhex(n),c=88;for(let x of src+dst+h)c=(c+x.charCodeAt(0))&255;return h+bhex(c)}function pfrm(src,dst,n,r,x,y,scan){let pre='$$Pic,'+src+','+dst+','+pctl(src,dst,n),a=[];for(let c of pre)a.push(c.charCodeAt(0)&255);let s=(r+x+y)&255;ebyte(a,r);ebyte(a,x);ebyte(a,y);for(let b of scan){s=(s+b)&255;ebyte(a,b)}ebyte(a,s);a.push(13);return new Uint8Array(a)}
async function upic(blob,P,gps){let q=new URLSearchParams;q.set('DestinationCallsign',csn(N('PictureDestination').value,'CQCQCQ'));q.set('PictureNumber',N('PictureNumber').value||68);q.set('UseFastData','true');q.set('TileCount',P.tx*P.ty);q.set('Message',N('PictureMessage').value||'');q.set('Gps',gps||'');let fd=new FormData;fd.append('Stream',blob,'picture.bin');let r=await fetch('/api/picture/tx/upload?'+q.toString(),{method:'POST',body:fd}),j={};try{j=await r.json()}catch(z){}if(!r.ok)throw Error(j.error||'upload failed');return j}
async function stx(e){e.preventDefault();let st=F('pts'),bt=F('psb');if(!TXI){st.textContent='choose an image';return}bt.disabled=true;try{if(!L)await lc();let P=ps();if(P.record==null||P.w%16||P.h%16)throw Error('picture size not supported yet');let m=await (await fetch('/api/picture')).json(),max=m.maxTilePayloadBytes||1450,cap=m.txStreamCapacityBytes||1048576,q=P.quality,gps=await picGps(),total=P.tx*P.ty,src=csn(N('Callsign').value,'N0CALL'),dst=csn(N('PictureDestination').value,'CQCQCQ'),num=parseInt(N('PictureNumber').value||68)&255,chunks=[],bytes=0,sent=0;for(let y=0;y<P.ty;y++)for(let x=0;x<P.tx;x++){st.textContent='encoding tile '+(sent+1)+'/'+total;let scan=await tileScan(x*16,y*16,q,max),fr=pfrm(src,dst,num,P.record,x,y,scan);bytes+=fr.length;if(bytes>cap)throw Error('picture too large for PSRAM stream');chunks.push(fr);sent++}st.textContent='uploading '+Math.round(bytes/1024)+' KB';await upic(new Blob(chunks,{type:'application/octet-stream'}),P,gps);st.textContent='transmitting '+sent+' tiles';let sr=await fetch('/api/picture/tx/start',{method:'POST'}),sj={};try{sj=await sr.json()}catch(z){}if(!sr.ok)throw Error(sj.error||'start failed');st.textContent='transmitting picture '+(N('PictureNumber').value||68)}catch(ex){st.textContent='stopped: '+ex.message}bt.disabled=false}
F('pf').onsubmit=stx;N('PictureSize').onchange=()=>{if(TXIMG)fit(TXIMG)};
function cu(){return '/api/chat?after='+MI}function mt(e){let t=e.t?e.t+' - ':'';let s=e.status&&e.status!='queued'?' '+e.status:'';return t+(e.dir=='tx'?'To: ':'From: ')+(e.call||'')+s}
function rc(m){if((m.NewestChatId||0)<MI){MI=0;B=[];return}let b=F('cl'),stick=b.scrollHeight-b.scrollTop-b.clientHeight<28,a=m.LastAppReceivedMillis?Math.max(0,Math.round(((m.NowMillis||0)-m.LastAppReceivedMillis)/1000))+'s ago':'none',rows=m.entries||[];if((m.AfterId||0)==0)B=[];rows.forEach(e=>{let i=B.findIndex(x=>x.id==e.id);if(i>=0)B[i]=e;else B.push(e);if(e.id>MI)MI=e.id});B.sort((a,b)=>(a.id||0)-(b.id||0));let max=m.ChatCapacity||256;if(B.length>max)B=B.slice(B.length-max);b.innerHTML=B.length?B.map(e=>'<div class="b '+(e.dir=='tx'?'txm':'rxm')+'"><div class=meta>'+E(mt(e))+'</div><div>'+E(e.text||'')+'</div></div>').join(''):'<div class=empty>No messages</div>';if(stick)b.scrollTop=b.scrollHeight;let raw=m.AppDataRxLastRaw?('\nlast raw '+(m.AppDataRxLastKind||'?')+': '+m.AppDataRxLastRaw):'';F('rt').textContent='RX '+(m.RXFrequency||'?')+' / TX '+(m.TXFrequency||'?')+' MHz '+(m.Duplex?'duplex':'simplex')+', max '+(m.MaxChars||128)+' chars\nlast text '+a+', msg '+(m.AppReceivedCount||0)+', raw '+(m.AppDataRxLineCount||0)+', other '+(m.AppDataRxNonTextLineCount||0)+', bad '+(m.AppDataRxRejectedLineCount||0)+', ignored '+(m.AppDataRxIgnoredLineCount||0)+', pending '+(m.AppDataRxPendingLen||0)+raw;if(!T)v('DestinationCallsign',m.DestinationCallsign||'CQCQCQ');cc()}
async function lm(){if(LP)return;LP=1;try{let r=await fetch(cu());rc(await r.json())}catch(e){}LP=0}
async function post(f,u,s){F(s).textContent='working';let r=await fetch(u,{method:'POST',body:new URLSearchParams(new FormData(F(f)))}),j={};try{j=await r.json()}catch(e){}F(s).textContent=r.ok?(j.queued===false?'not queued':'ok'):'failed';return j}F('mf').onsubmit=async e=>{e.preventDefault();let ta=N('AppMessage'),st=F('ms'),btn=F('sb');if(!ta.value.trim()){st.textContent='empty';return}btn.disabled=true;st.textContent='sending';try{let r=await fetch(cu(),{method:'POST',body:new URLSearchParams(new FormData(F('mf')))}),j={};try{j=await r.json()}catch(x){}if(r.ok&&j.queued){ta.value='';T=0;st.textContent=''}else st.textContent=j.error||'not sent';if(j.entries)rc(j);else lm()}catch(x){st.textContent='failed'}btn.disabled=false;cc()};F('cf').onsubmit=async e=>{e.preventDefault();if(!L)await lc();let wc=wifiChanged(),j=await post('cf','/api/config','cs');if(j.Callsign)fill(j);if(wc)F('cs').textContent='saved; reboot to apply WiFi'};F('gf').onsubmit=async e=>{e.preventDefault();let fd=new FormData(F('gf'));fd.set('UseManualLocation',N('UseManualLocation').checked?'true':'false');F('gpss').textContent='saving';let r=await fetch('/api/gps',{method:'POST',body:new URLSearchParams(fd)});F('gpss').textContent=r.ok?'saved':'save failed';fg(await r.json())};F('mf').oninput=()=>{T=1;cc()};N('AppMessage').onkeydown=e=>{if(e.key=='Enter'){e.preventDefault();F('mf').requestSubmit()}};async function tt(){await fetch('/api/testtx',{method:'POST'});F('cs').textContent='TX requested'}tab('m');lm();setInterval(lm,1000);setInterval(()=>{if(F('g').className.indexOf('on')>0)lg()},5000);
setInterval(()=>{if(F('p').className.indexOf('on')>0)lp()},1500);
</script></body></html>)HTML";

static constexpr uint16_t RX_SCREEN_TIMEOUT_SECONDS{10};
uint16_t m_RXDataShownSeconds{0};
bool m_isRxOrTxActive{false};

static constexpr uint QUEUE_SIZE{160};
QueueHandle_t txQueue;
static constexpr uint16_t RSMS1A_WEB_TEXT_MAX{128};
static constexpr uint16_t RSMS1A_RX_TEXT_BUFFER_SIZE{512};
static constexpr uint16_t RSMS1A_RX_LINE_FALLBACK_SIZE{512};
static constexpr uint16_t RSMS1A_RX_LINE_PSRAM_SIZE{4096};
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
static constexpr uint16_t PICTURE_MAX_TILES{1200};
static constexpr uint16_t PICTURE_TILE_SLOT_BYTES{1536};
static constexpr uint16_t PICTURE_PARSE_BUFFER_SIZE{2048};
static constexpr uint16_t PICTURE_TX_FRAME_BUFFER_SIZE{4096};
static constexpr uint16_t PICTURE_TX_JPEG_MAX_BYTES{1450};
static constexpr uint8_t PICTURE_TILE_RESPONSE_DEFAULT_LIMIT{16};
static constexpr uint8_t PICTURE_TILE_RESPONSE_MAX_LIMIT{24};
static constexpr uint16_t PICTURE_RX_LINE_IDLE_TIMEOUT_MS{5000};
static constexpr size_t PICTURE_TX_STREAM_BUFFER_SIZE{1048576};
static constexpr uint16_t REMOTE_GPS_LOG_PSRAM_COUNT{128};
static constexpr uint8_t REMOTE_GPS_LOG_FALLBACK_COUNT{8};
// Conservative firmware lockout: do not use the T-Beam as a recovery charger
// for a deeply discharged LiPo/Li-ion cell.
static constexpr uint16_t LIPO_CHARGE_MIN_MV{3000};
static constexpr uint16_t LIPO_CHARGE_MAX_MV{4250};
struct PictureTileMeta
{
    uint16_t length{0};
    uint32_t updateId{0};
    uint8_t checksum{0};
};

struct PictureStore
{
    bool available{false};
    bool inPsram{false};
    uint8_t sequence{0};
    uint8_t record{0};
    uint16_t width{0};
    uint16_t height{0};
    uint8_t tilesX{0};
    uint8_t tilesY{0};
    uint16_t tileCount{0};
    uint16_t receivedTiles{0};
    uint32_t newestTileUpdateId{0};
    uint32_t frameCount{0};
    uint32_t metadataCount{0};
    uint32_t rejectedCount{0};
    uint32_t controlMismatchCount{0};
    uint32_t oversizedCount{0};
    uint32_t firstMillis{0};
    uint32_t lastMillis{0};
    char source[9]{0};
    char destination[9]{0};
    char utc[10]{0};
    char message[82]{0};
    char gps[70]{0};
    char metadata[80]{0};
    char lastError[40]{0};
};

struct RemoteGpsLogEntry
{
    uint32_t id{0};
    uint32_t receivedMillis{0};
    double latitude{0.0};
    double longitude{0.0};
    uint8_t pictureNumber{0};
    bool hasPictureNumber{false};
    char utc[10]{0};
    char callsign[14]{0};
    char source[14]{0};
    char position[24]{0};
};

char m_rsMs1aRxRaw[RSMS1A_RX_TEXT_BUFFER_SIZE]{0};
char m_rsMs1aRxText[RSMS1A_RX_TEXT_BUFFER_SIZE]{0};
char m_rsMs1aRxLineFallback[RSMS1A_RX_LINE_FALLBACK_SIZE]{0};
char* m_rsMs1aRxLine{m_rsMs1aRxLineFallback};
size_t m_rsMs1aRxLineCapacity{sizeof(m_rsMs1aRxLineFallback)};
char m_rsMs1aRxSource[9]{0};
char m_rsMs1aRxControl[7]{"001100"};
char m_lastRxCallsign[9]{0};
char m_rsMs1aRxHistory[RSMS1A_RX_HISTORY_COUNT][RSMS1A_RX_HISTORY_LINE_SIZE]{};
char m_rsMs1aTxText[RSMS1A_WEB_TEXT_MAX + 1]{0};
uint8_t m_rsMs1aTxBuffer[RSMS1A_WEB_TEXT_MAX * 2 + 96]{0};
uint8_t* m_pictureParseBuffer{nullptr};
uint8_t* m_pictureTxFrameBuffer{nullptr};
uint8_t* m_pictureTxStreamBuffer{nullptr};
uint8_t* m_pictureTileStorage{nullptr};
PictureTileMeta* m_pictureTileMeta{nullptr};
PictureStore m_pictureRx{};
char m_pictureRxPendingMessage[82]{0};
uint8_t m_pictureRxPendingMessageNumber{0};
bool m_pictureRxPendingMessageValid{false};
char m_pictureRxPendingGps[70]{0};
uint32_t m_pictureRxPendingGpsMillis{0};
char m_pictureRxPendingGpsCallsign[14]{0};
double m_pictureRxPendingGpsLatitude{0.0};
double m_pictureRxPendingGpsLongitude{0.0};
bool m_pictureRxPendingGpsValid{false};
char m_pictureTxMessage[82]{0};
char m_pictureTxGps[96]{0};
uint32_t m_pictureTxTileCount{0};
uint32_t m_pictureTxRejectedCount{0};
uint32_t m_pictureTxLastMillis{0};
uint32_t m_pictureTxStreamLength{0};
uint32_t m_pictureTxStreamOffset{0};
uint32_t m_pictureTxStreamStartedMillis{0};
uint32_t m_pictureTxStreamCompletedMillis{0};
uint16_t m_pictureTxStreamTileCount{0};
uint8_t m_pictureTxStreamSequence{0};
bool m_pictureTxStreamActive{false};
bool m_pictureTxStreamFast{true};
bool m_pictureTxStreamTailQueued{false};
char m_pictureTxStreamError[40]{0};
RemoteGpsLogEntry m_remoteGpsFallback[REMOTE_GPS_LOG_FALLBACK_COUNT]{};
RemoteGpsLogEntry* m_remoteGpsLog{m_remoteGpsFallback};
uint16_t m_remoteGpsCapacity{REMOTE_GPS_LOG_FALLBACK_COUNT};
uint16_t m_remoteGpsSize{0};
uint16_t m_remoteGpsNext{0};
uint32_t m_remoteGpsNewestId{0};
bool m_remoteGpsInPsram{false};
bool m_pictureTxUploadOk{false};
bool m_pictureTxUploadActive{false};
uint32_t m_pictureTxUploadBytes{0};
uint16_t m_pictureTxUploadTileCount{0};
char m_pictureTxUploadError[40]{0};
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
uint32_t m_appDataRxPreambleByteCount{0};
uint32_t m_appDataRxResyncCount{0};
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
    for(size_t i = 0; raw[i] != '\0' && out.length() < RSMS1A_RX_TEXT_BUFFER_SIZE - 1; i++)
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

uint8_t hexDigitValue(char ch)
{
    if(ch >= '0' && ch <= '9')
    {
        return ch - '0';
    }
    if(ch >= 'A' && ch <= 'F')
    {
        return ch - 'A' + 10;
    }
    if(ch >= 'a' && ch <= 'f')
    {
        return ch - 'a' + 10;
    }
    return 0;
}

bool decodeHexToBuffer(const String& hex, uint8_t* output, size_t capacity, size_t& outputLength)
{
    outputLength = 0;
    size_t nibbleCount{0};
    for(size_t i = 0; i < static_cast<size_t>(hex.length()); i++)
    {
        char ch = hex[i];
        if(ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t')
        {
            continue;
        }
        if(!isHexDigitChar(ch))
        {
            return false;
        }
        if((nibbleCount & 1) == 0)
        {
            if(outputLength >= capacity)
            {
                return false;
            }
            output[outputLength] = hexDigitValue(ch) << 4;
        }
        else
        {
            output[outputLength++] |= hexDigitValue(ch);
        }
        nibbleCount++;
    }
    return (nibbleCount & 1) == 0;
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

double degToRad(double degrees)
{
    return degrees * PI / 180.0;
}

double radToDeg(double radians)
{
    return radians * 180.0 / PI;
}

double distanceKmBetween(double lat1, double lon1, double lat2, double lon2)
{
    double dLat = degToRad(lat2 - lat1);
    double dLon = degToRad(lon2 - lon1);
    double rLat1 = degToRad(lat1);
    double rLat2 = degToRad(lat2);
    double a = sin(dLat / 2.0) * sin(dLat / 2.0) +
               cos(rLat1) * cos(rLat2) * sin(dLon / 2.0) * sin(dLon / 2.0);
    double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
    return 6371.0 * c;
}

double bearingDegBetween(double lat1, double lon1, double lat2, double lon2)
{
    double rLat1 = degToRad(lat1);
    double rLat2 = degToRad(lat2);
    double dLon = degToRad(lon2 - lon1);
    double y = sin(dLon) * cos(rLat2);
    double x = cos(rLat1) * sin(rLat2) -
               sin(rLat1) * cos(rLat2) * cos(dLon);
    double bearing = fmod(radToDeg(atan2(y, x)) + 360.0, 360.0);
    return bearing < 0.0 ? bearing + 360.0 : bearing;
}

bool decodeBcdByte(uint8_t value, uint8_t& decoded)
{
    uint8_t high = value >> 4;
    uint8_t low = value & 0x0F;
    if(high > 9 || low > 9)
    {
        return false;
    }
    decoded = high * 10 + low;
    return true;
}

String formatDprsPosition(double lat, double lon)
{
    double absLat = fabs(lat);
    double absLon = fabs(lon);
    int latDeg = static_cast<int>(absLat);
    int lonDeg = static_cast<int>(absLon);
    double latMin = (absLat - latDeg) * 60.0;
    double lonMin = (absLon - lonDeg) * 60.0;
    char buffer[24];
    snprintf(buffer, sizeof(buffer), "%02d%05.2f%c/%03d%05.2f%c",
             latDeg, latMin, lat >= 0.0 ? 'N' : 'S',
             lonDeg, lonMin, lon >= 0.0 ? 'E' : 'W');
    return String(buffer);
}

bool parseDprsCoordinateFields(const String& latField, const String& lonField,
                               double& latitude, double& longitude)
{
    if(latField.length() < 8 || lonField.length() < 9)
    {
        return false;
    }
    char latHem = latField[7];
    char lonHem = lonField[8];
    if((latHem != 'N' && latHem != 'S') || (lonHem != 'E' && lonHem != 'W'))
    {
        return false;
    }
    double latDeg = latField.substring(0, 2).toFloat();
    double latMin = latField.substring(2, 7).toFloat();
    double lonDeg = lonField.substring(0, 3).toFloat();
    double lonMin = lonField.substring(3, 8).toFloat();
    if(latDeg > 90.0 || lonDeg > 180.0 || latMin >= 60.0 || lonMin >= 60.0)
    {
        return false;
    }
    latitude = latDeg + latMin / 60.0;
    longitude = lonDeg + lonMin / 60.0;
    if(latHem == 'S')
    {
        latitude = -latitude;
    }
    if(lonHem == 'W')
    {
        longitude = -longitude;
    }
    return true;
}

bool parseDprsAppData(const String& raw, String& callsign, double& latitude, double& longitude)
{
    int comma = raw.indexOf(',');
    String body = comma >= 0 ? raw.substring(comma + 1) : raw;
    body.trim();
    int sourceEnd = body.indexOf('>');
    if(sourceEnd <= 0)
    {
        return false;
    }
    callsign = body.substring(0, sourceEnd);
    callsign.trim();
    callsign.toUpperCase();

    int positionStart = body.indexOf('!');
    if(positionStart < 0)
    {
        positionStart = body.indexOf('=');
    }
    if(positionStart < 0 || positionStart + 19 > body.length())
    {
        return false;
    }

    String latField = body.substring(positionStart + 1, positionStart + 9);
    String lonField = body.substring(positionStart + 10, positionStart + 19);
    return parseDprsCoordinateFields(latField, lonField, latitude, longitude);
}

bool parsePictureGpsMetadata(const uint8_t* payload, size_t payloadLength,
                             double& latitude, double& longitude, String& formatted)
{
    if(payload == nullptr || payloadLength < 13 || payload[0] != rsms1::PICTURE_RECORD_METADATA)
    {
        return false;
    }

    uint8_t latDeg{0};
    uint8_t latMinWhole{0};
    uint8_t latMinHundredths{0};
    uint8_t lonHundreds{0};
    uint8_t lonDegRemainder{0};
    uint8_t lonMinWhole{0};
    uint8_t lonMinHundredths{0};
    if(!decodeBcdByte(payload[1], latDeg) ||
       !decodeBcdByte(payload[2], latMinWhole) ||
       !decodeBcdByte(payload[3], latMinHundredths) ||
       !decodeBcdByte(payload[6], lonHundreds) ||
       !decodeBcdByte(payload[7], lonDegRemainder) ||
       !decodeBcdByte(payload[8], lonMinWhole) ||
       !decodeBcdByte(payload[9], lonMinHundredths))
    {
        return false;
    }

    double latMinutes = latMinWhole + latMinHundredths / 100.0;
    double lonMinutes = lonMinWhole + lonMinHundredths / 100.0;
    uint16_t lonDeg = lonHundreds * 100 + lonDegRemainder;
    if(latDeg > 90 || lonDeg > 180 || latMinutes >= 60.0 || lonMinutes >= 60.0)
    {
        return false;
    }

    latitude = latDeg + latMinutes / 60.0;
    longitude = lonDeg + lonMinutes / 60.0;
    if(payload[5] == 0)
    {
        latitude = -latitude;
    }
    if(payload[11] == 0)
    {
        longitude = -longitude;
    }

    String dprs = formatDprsPosition(latitude, longitude);
    char buffer[70];
    snprintf(buffer, sizeof(buffer), "%.6f, %.6f (%s)",
             latitude, longitude, dprs.c_str());
    formatted = String(buffer);
    return true;
}

bool freshPendingPictureGps()
{
    return m_pictureRxPendingGpsValid &&
           m_pictureRxPendingGps[0] != '\0' &&
           millis() - m_pictureRxPendingGpsMillis < 60000UL;
}

void clearPendingPictureGps()
{
    m_pictureRxPendingGps[0] = '\0';
    m_pictureRxPendingGpsCallsign[0] = '\0';
    m_pictureRxPendingGpsMillis = 0;
    m_pictureRxPendingGpsLatitude = 0.0;
    m_pictureRxPendingGpsLongitude = 0.0;
    m_pictureRxPendingGpsValid = false;
}

void fillRemoteGpsEntry(RemoteGpsLogEntry& entry, const String& callsign,
                        double latitude, double longitude, const char* source,
                        int16_t pictureNumber)
{
    entry.id = ++m_remoteGpsNewestId;
    entry.receivedMillis = millis();
    entry.latitude = latitude;
    entry.longitude = longitude;
    entry.hasPictureNumber = pictureNumber >= 0;
    entry.pictureNumber = entry.hasPictureNumber ? static_cast<uint8_t>(pictureNumber) : 0;
    copyStringToBuffer(entry.utc, sizeof(entry.utc), gpsUtcTimestamp());
    copyStringToBuffer(entry.callsign, sizeof(entry.callsign), callsign.substring(0, sizeof(entry.callsign) - 1));
    copyStringToBuffer(entry.source, sizeof(entry.source), String(source == nullptr ? "" : source));
    copyStringToBuffer(entry.position, sizeof(entry.position), formatDprsPosition(latitude, longitude));
}

void appendRemoteGpsEntry(const String& callsign, double latitude, double longitude, const char* source,
                          int16_t pictureNumber = -1)
{
    if(m_remoteGpsLog == nullptr || m_remoteGpsCapacity == 0)
    {
        return;
    }

    if(pictureNumber >= 0)
    {
        for(uint16_t i = 0; i < m_remoteGpsCapacity; i++)
        {
            RemoteGpsLogEntry& existing = m_remoteGpsLog[i];
            if(existing.id != 0 &&
               existing.hasPictureNumber &&
               existing.pictureNumber == static_cast<uint8_t>(pictureNumber))
            {
                fillRemoteGpsEntry(existing, callsign, latitude, longitude, source, pictureNumber);
                return;
            }
        }
    }

    RemoteGpsLogEntry& entry = m_remoteGpsLog[m_remoteGpsNext];
    fillRemoteGpsEntry(entry, callsign, latitude, longitude, source, pictureNumber);

    m_remoteGpsNext = (m_remoteGpsNext + 1) % m_remoteGpsCapacity;
    if(m_remoteGpsSize < m_remoteGpsCapacity)
    {
        m_remoteGpsSize++;
    }
}

bool handleDprsAppData(const String& raw)
{
    String callsign;
    double latitude{0.0};
    double longitude{0.0};
    if(!parseDprsAppData(raw, callsign, latitude, longitude))
    {
        return false;
    }
    char formatted[70];
    snprintf(formatted, sizeof(formatted), "%.6f, %.6f (%s)",
             latitude, longitude, formatDprsPosition(latitude, longitude).c_str());
    if(raw.indexOf("RS-MS1") >= 0 && raw.indexOf("Picture") >= 0)
    {
        if(m_pictureRx.available && millis() - m_pictureRx.lastMillis < 60000UL)
        {
            copyStringToBuffer(m_pictureRx.gps, sizeof(m_pictureRx.gps), String(formatted));
            appendRemoteGpsEntry(callsign, latitude, longitude, "picture", m_pictureRx.sequence);
        }
        else
        {
            copyStringToBuffer(m_pictureRxPendingGps, sizeof(m_pictureRxPendingGps), String(formatted));
            copyStringToBuffer(m_pictureRxPendingGpsCallsign, sizeof(m_pictureRxPendingGpsCallsign), callsign);
            m_pictureRxPendingGpsLatitude = latitude;
            m_pictureRxPendingGpsLongitude = longitude;
            m_pictureRxPendingGpsValid = true;
            m_pictureRxPendingGpsMillis = millis();
        }
    }
    else
    {
        appendRemoteGpsEntry(callsign, latitude, longitude, "dprs");
    }
    Serial.printf("[gps-rx] source=%s lat=%.6f lon=%.6f\n",
                  callsign.c_str(), latitude, longitude);
    return true;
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

bool currentRxLineLooksLikePicture()
{
    static const char prefix[] = "$$Pic,";
    size_t prefixLength = sizeof(prefix) - 1;
    if(m_rsMs1aRxLinePos < prefixLength)
    {
        return false;
    }
    return memcmp(m_rsMs1aRxLine, prefix, prefixLength) == 0;
}

uint8_t* pictureTileSlot(uint16_t tileIndex)
{
    if(m_pictureTileStorage == nullptr || tileIndex >= PICTURE_MAX_TILES)
    {
        return nullptr;
    }
    return m_pictureTileStorage + static_cast<size_t>(tileIndex) * PICTURE_TILE_SLOT_BYTES;
}

void clearPictureTiles()
{
    if(m_pictureTileMeta != nullptr)
    {
        memset(m_pictureTileMeta, 0, sizeof(PictureTileMeta) * PICTURE_MAX_TILES);
    }
}

void resetPictureRxFor(const rsms1::PictureTileFrame& frame, const rsms1::PictureGeometry& geometry)
{
    bool preserveSamePictureSidebands = m_pictureRx.available && m_pictureRx.sequence == frame.sequence;
    char priorMessage[sizeof(m_pictureRx.message)];
    char priorGps[sizeof(m_pictureRx.gps)];
    char priorMetadata[sizeof(m_pictureRx.metadata)];
    if(preserveSamePictureSidebands)
    {
        memcpy(priorMessage, m_pictureRx.message, sizeof(priorMessage));
        memcpy(priorGps, m_pictureRx.gps, sizeof(priorGps));
        memcpy(priorMetadata, m_pictureRx.metadata, sizeof(priorMetadata));
    }
    clearPictureTiles();
    m_pictureRx.available = true;
    m_pictureRx.sequence = frame.sequence;
    m_pictureRx.record = frame.record;
    m_pictureRx.width = geometry.width;
    m_pictureRx.height = geometry.height;
    m_pictureRx.tilesX = geometry.tilesX;
    m_pictureRx.tilesY = geometry.tilesY;
    m_pictureRx.tileCount = geometry.tileCount;
    m_pictureRx.receivedTiles = 0;
    m_pictureRx.newestTileUpdateId = 0;
    m_pictureRx.frameCount = 0;
    m_pictureRx.metadataCount = 0;
    m_pictureRx.controlMismatchCount = 0;
    m_pictureRx.firstMillis = millis();
    m_pictureRx.lastMillis = millis();
    copyStringToBuffer(m_pictureRx.source, sizeof(m_pictureRx.source), frame.source);
    copyStringToBuffer(m_pictureRx.destination, sizeof(m_pictureRx.destination), frame.destination);
    copyStringToBuffer(m_pictureRx.utc, sizeof(m_pictureRx.utc), gpsUtcTimestamp());
    if(m_pictureRxPendingMessageValid && m_pictureRxPendingMessageNumber == frame.sequence)
    {
        copyStringToBuffer(m_pictureRx.message, sizeof(m_pictureRx.message), String(m_pictureRxPendingMessage));
        m_pictureRxPendingMessageValid = false;
        m_pictureRxPendingMessage[0] = '\0';
    }
    else if(preserveSamePictureSidebands)
    {
        memcpy(m_pictureRx.message, priorMessage, sizeof(m_pictureRx.message));
    }
    else
    {
        m_pictureRx.message[0] = '\0';
    }
    if(preserveSamePictureSidebands)
    {
        memcpy(m_pictureRx.gps, priorGps, sizeof(m_pictureRx.gps));
        memcpy(m_pictureRx.metadata, priorMetadata, sizeof(m_pictureRx.metadata));
    }
    else if(freshPendingPictureGps())
    {
        copyStringToBuffer(m_pictureRx.gps, sizeof(m_pictureRx.gps), String(m_pictureRxPendingGps));
        appendRemoteGpsEntry(String(m_pictureRxPendingGpsCallsign),
                             m_pictureRxPendingGpsLatitude,
                             m_pictureRxPendingGpsLongitude,
                             "picture",
                             frame.sequence);
        clearPendingPictureGps();
        m_pictureRx.metadata[0] = '\0';
    }
    else
    {
        m_pictureRx.gps[0] = '\0';
        m_pictureRx.metadata[0] = '\0';
    }
    m_pictureRx.lastError[0] = '\0';
}

void resetPictureRxForRaw(const rsms1::PictureRawFrame& frame, const rsms1::PictureGeometry& geometry)
{
    rsms1::PictureTileFrame tileFrame;
    tileFrame.source = frame.source;
    tileFrame.destination = frame.destination;
    tileFrame.sequence = frame.sequence;
    tileFrame.record = frame.record;
    resetPictureRxFor(tileFrame, geometry);
}

bool pictureFrameStartsNewImage(const rsms1::PictureTileFrame& frame, const rsms1::PictureGeometry& geometry)
{
    if(!m_pictureRx.available)
    {
        return true;
    }
    return m_pictureRx.sequence != frame.sequence ||
           m_pictureRx.tileCount == 0;
}

bool storePictureTile(const rsms1::PictureTileFrame& frame, String& error)
{
    if(m_pictureTileMeta == nullptr || m_pictureTileStorage == nullptr)
    {
        error = "picture-storage-missing";
        return false;
    }
    rsms1::PictureGeometry geometry;
    if(!rsms1::pictureGeometryForRecord(frame.record, geometry))
    {
        error = "bad-picture-record";
        return false;
    }
    if(frame.jpegLength > PICTURE_TILE_SLOT_BYTES)
    {
        m_pictureRx.oversizedCount++;
        error = "picture-tile-too-large";
        return false;
    }
    if(pictureFrameStartsNewImage(frame, geometry))
    {
        resetPictureRxFor(frame, geometry);
    }
    else if(m_pictureRx.record != frame.record ||
            m_pictureRx.tilesX != geometry.tilesX ||
            m_pictureRx.tilesY != geometry.tilesY)
    {
        error = "picture-sequence-record-mismatch";
        return false;
    }

    uint16_t tileIndex = frame.y * m_pictureRx.tilesX + frame.x;
    if(tileIndex >= m_pictureRx.tileCount || tileIndex >= PICTURE_MAX_TILES)
    {
        error = "bad-picture-index";
        return false;
    }
    uint8_t* slot = pictureTileSlot(tileIndex);
    if(slot == nullptr)
    {
        error = "picture-slot-missing";
        return false;
    }
    PictureTileMeta& meta = m_pictureTileMeta[tileIndex];
    if(meta.length == 0)
    {
        m_pictureRx.receivedTiles++;
    }
    memcpy(slot, frame.jpeg, frame.jpegLength);
    meta.length = frame.jpegLength;
    meta.checksum = rsms1::pictureTileChecksum(frame.record, frame.x, frame.y, frame.jpeg, frame.jpegLength);
    meta.updateId = ++m_pictureRx.newestTileUpdateId;
    m_pictureRx.frameCount++;
    m_pictureRx.lastMillis = millis();
    if(m_pictureRx.utc[0] == '\0')
    {
        copyStringToBuffer(m_pictureRx.utc, sizeof(m_pictureRx.utc), gpsUtcTimestamp());
    }
    return true;
}

bool storePictureMetadata(const rsms1::PictureRawFrame& frame)
{
    if(frame.record != 0x60)
    {
        return false;
    }

    if(!m_pictureRx.available || m_pictureRx.sequence != frame.sequence)
    {
        clearPictureTiles();
        m_pictureRx.available = true;
        m_pictureRx.sequence = frame.sequence;
        m_pictureRx.record = frame.record;
        m_pictureRx.width = 0;
        m_pictureRx.height = 0;
        m_pictureRx.tilesX = 0;
        m_pictureRx.tilesY = 0;
        m_pictureRx.tileCount = 0;
        m_pictureRx.receivedTiles = 0;
        m_pictureRx.newestTileUpdateId = 0;
        m_pictureRx.frameCount = 0;
        m_pictureRx.metadataCount = 0;
        m_pictureRx.controlMismatchCount = 0;
        m_pictureRx.firstMillis = millis();
        copyStringToBuffer(m_pictureRx.source, sizeof(m_pictureRx.source), frame.source);
        copyStringToBuffer(m_pictureRx.destination, sizeof(m_pictureRx.destination), frame.destination);
        copyStringToBuffer(m_pictureRx.utc, sizeof(m_pictureRx.utc), gpsUtcTimestamp());
        if(m_pictureRxPendingMessageValid && m_pictureRxPendingMessageNumber == frame.sequence)
        {
            copyStringToBuffer(m_pictureRx.message, sizeof(m_pictureRx.message), String(m_pictureRxPendingMessage));
            m_pictureRxPendingMessageValid = false;
            m_pictureRxPendingMessage[0] = '\0';
        }
        else
        {
            m_pictureRx.message[0] = '\0';
        }
        if(freshPendingPictureGps())
        {
            copyStringToBuffer(m_pictureRx.gps, sizeof(m_pictureRx.gps), String(m_pictureRxPendingGps));
            appendRemoteGpsEntry(String(m_pictureRxPendingGpsCallsign),
                                 m_pictureRxPendingGpsLatitude,
                                 m_pictureRxPendingGpsLongitude,
                                 "picture",
                                 frame.sequence);
            clearPendingPictureGps();
        }
        else
        {
            m_pictureRx.gps[0] = '\0';
        }
        m_pictureRx.lastError[0] = '\0';
    }

    m_pictureRx.metadataCount++;
    if(!frame.validControl)
    {
        m_pictureRx.controlMismatchCount++;
    }
    m_pictureRx.lastMillis = millis();
    if(m_pictureRx.utc[0] == '\0')
    {
        copyStringToBuffer(m_pictureRx.utc, sizeof(m_pictureRx.utc), gpsUtcTimestamp());
    }

    char metadata[80];
    size_t pos{0};
    metadata[0] = '\0';
    for(size_t i = 0; i < frame.payloadLength && pos + 2 < sizeof(metadata); i++)
    {
        if(i > 0 && pos + 1 < sizeof(metadata))
        {
            metadata[pos++] = ' ';
        }
        metadata[pos++] = hexNibble(frame.payload[i] >> 4);
        metadata[pos++] = hexNibble(frame.payload[i]);
        metadata[pos] = '\0';
    }
    copyStringToBuffer(m_pictureRx.metadata, sizeof(m_pictureRx.metadata), String(metadata));

    double latitude{0.0};
    double longitude{0.0};
    String formattedGps;
    if(parsePictureGpsMetadata(frame.payload, frame.payloadLength,
                               latitude, longitude, formattedGps))
    {
        copyStringToBuffer(m_pictureRx.gps, sizeof(m_pictureRx.gps), formattedGps);
        appendRemoteGpsEntry(frame.source, latitude, longitude, "picture", frame.sequence);
    }
    return true;
}

void handlePictureRxFrame(const char* raw, uint16_t length)
{
    m_appDataRxNonTextLineCount++;
    if(m_pictureParseBuffer == nullptr)
    {
        m_pictureRx.rejectedCount++;
        copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "picture-disabled");
        copyStringToBuffer(m_pictureRx.lastError, sizeof(m_pictureRx.lastError), "picture-disabled");
        Serial.println("[picture-rx] rejected: no PSRAM parse buffer");
        return;
    }

    rsms1::PictureTileFrame frame;
    if(!rsms1::parsePictureTileFrame(raw, length,
                                     m_pictureParseBuffer,
                                     PICTURE_PARSE_BUFFER_SIZE,
                                     frame))
    {
        rsms1::PictureRawFrame rawFrame;
        if(rsms1::parsePictureRawFrame(raw, length,
                                       m_pictureParseBuffer,
                                       PICTURE_PARSE_BUFFER_SIZE,
                                       rawFrame) &&
           storePictureMetadata(rawFrame))
        {
            copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "rs-ms1-picture-meta");
            Serial.printf("[picture-rx] metadata seq=%u source=%s len=%u count=%lu\n",
                          rawFrame.sequence, rawFrame.source.c_str(),
                          static_cast<unsigned>(rawFrame.payloadLength),
                          static_cast<unsigned long>(m_pictureRx.metadataCount));
            return;
        }
        if(rawFrame.isPicture && rawFrame.validPayloadChecksum)
        {
            rsms1::PictureGeometry rawGeometry;
            if(rsms1::pictureGeometryForRecord(rawFrame.record, rawGeometry) &&
               (!m_pictureRx.available || m_pictureRx.sequence != rawFrame.sequence))
            {
                resetPictureRxForRaw(rawFrame, rawGeometry);
            }
        }
        m_pictureRx.rejectedCount++;
        copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "bad-picture");
        copyStringToBuffer(m_appDataRxLastMalformedReason, sizeof(m_appDataRxLastMalformedReason), frame.error);
        copyStringToBuffer(m_pictureRx.lastError, sizeof(m_pictureRx.lastError), frame.error);
        Serial.printf("[picture-rx] rejected len=%u reason=%s escaped=\"%s\"\n",
                      length, frame.error.c_str(), m_appDataRxLastEscaped);
        return;
    }

    String error;
    if(!storePictureTile(frame, error))
    {
        m_pictureRx.rejectedCount++;
        copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "bad-picture");
        copyStringToBuffer(m_appDataRxLastMalformedReason, sizeof(m_appDataRxLastMalformedReason), error);
        copyStringToBuffer(m_pictureRx.lastError, sizeof(m_pictureRx.lastError), error);
        Serial.printf("[picture-rx] rejected seq=%u tile=%u,%u len=%u reason=%s\n",
                      frame.sequence, frame.x, frame.y,
                      static_cast<unsigned>(frame.jpegLength), error.c_str());
        return;
    }

    copyStringToBuffer(m_appDataRxLastKind, sizeof(m_appDataRxLastKind), "rs-ms1-picture");
    m_pictureRx.lastError[0] = '\0';
    if(!frame.validControl)
    {
        m_pictureRx.controlMismatchCount++;
    }
    Serial.printf("[picture-rx] seq=%u source=%s tile=%u,%u len=%u received=%u/%u update=%lu\n",
                  frame.sequence, frame.source.c_str(), frame.x, frame.y,
                  static_cast<unsigned>(frame.jpegLength),
                  m_pictureRx.receivedTiles, m_pictureRx.tileCount,
                  static_cast<unsigned long>(m_pictureRx.newestTileUpdateId));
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
    if(raw.startsWith("$$Pic,"))
    {
        handlePictureRxFrame(m_rsMs1aRxLine, m_rsMs1aRxLinePos);
        m_rsMs1aRxLinePos = 0;
        return;
    }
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
                handleDprsAppData(raw);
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
    if(frame.hasPictureBinding)
    {
        copyStringToBuffer(m_pictureRxPendingMessage, sizeof(m_pictureRxPendingMessage), text);
        m_pictureRxPendingMessageNumber = frame.pictureNumber;
        m_pictureRxPendingMessageValid = true;
        if(m_pictureRx.available && m_pictureRx.sequence == frame.pictureNumber)
        {
            copyStringToBuffer(m_pictureRx.message, sizeof(m_pictureRx.message), text);
        }
        Serial.printf("[picture-rx] attached text picture=%u source=%s text=\"%s\"\n",
                      frame.pictureNumber, source.c_str(), text.c_str());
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

    if(m_rsMs1aRxLinePos == 0)
    {
        if(ch == '$')
        {
            m_rsMs1aRxLine[m_rsMs1aRxLinePos++] = static_cast<char>(ch);
        }
        else
        {
            m_appDataRxPreambleByteCount++;
        }
        return;
    }

    if(m_rsMs1aRxLinePos == 1)
    {
        if(m_rsMs1aRxLine[0] == '$' && ch == '$')
        {
            m_rsMs1aRxLine[m_rsMs1aRxLinePos++] = static_cast<char>(ch);
        }
        else
        {
            m_appDataRxPreambleByteCount += 2;
            m_rsMs1aRxLinePos = 0;
        }
        return;
    }

    if(m_rsMs1aRxLine[m_rsMs1aRxLinePos - 1] == '$' && ch == '$')
    {
        m_appDataRxResyncCount++;
        m_rsMs1aRxLine[0] = '$';
        m_rsMs1aRxLine[1] = '$';
        m_rsMs1aRxLinePos = 2;
        return;
    }

    bool pictureLine = currentRxLineLooksLikePicture();
    if((ch == '\0' && !pictureLine) ||
       ch == '\r' ||
       (ch == '\n' && !pictureLine))
    {
        finalizeRsMs1aRxLine();
        return;
    }
    if(m_rsMs1aRxLinePos + 1 >= m_rsMs1aRxLineCapacity)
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
    uint16_t timeoutMs = currentRxLineLooksLikePicture() ?
                         PICTURE_RX_LINE_IDLE_TIMEOUT_MS :
                         RSMS1A_RX_LINE_IDLE_TIMEOUT_MS;
    if(millis() - m_lastAppDataRxByteMillis < timeoutMs)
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

bool buildRsMs1PictureTileFrame(String destination, uint8_t sequence, uint8_t record, uint8_t x, uint8_t y,
                                const String& tileHex, bool useFastData,
                                String& error, uint16_t& payloadBytes, size_t& jpegBytes)
{
    payloadBytes = 0;
    jpegBytes = 0;
    if(m_pictureParseBuffer == nullptr || m_pictureTxFrameBuffer == nullptr)
    {
        error = "picture-psram-missing";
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

    if(tileHex.length() == 0 || tileHex.length() > PICTURE_TX_JPEG_MAX_BYTES * 2 + 32)
    {
        error = "picture-tile-hex-size";
        return false;
    }
    if(!decodeHexToBuffer(tileHex, m_pictureParseBuffer, PICTURE_TX_JPEG_MAX_BYTES, jpegBytes) ||
       jpegBytes == 0)
    {
        error = "bad-picture-tile-hex";
        return false;
    }

    String sourcePayload = rsms1::payloadCallsign(config.callsign, "MYCALL");
    String destinationPayload = rsms1::payloadCallsign(destination, "");
    uint16_t capacity = appDataPayloadCapacityBytesFor(useFastData);
    String control;
    if(!rsms1::buildPictureTileFrame(sourcePayload, destinationPayload, sequence,
                                     record, x, y,
                                     m_pictureParseBuffer, jpegBytes,
                                     m_pictureTxFrameBuffer,
                                     min(static_cast<size_t>(capacity), static_cast<size_t>(PICTURE_TX_FRAME_BUFFER_SIZE)),
                                     payloadBytes, control, error))
    {
        return false;
    }

    copyStringToBuffer(m_appDataTxPayloadTo, sizeof(m_appDataTxPayloadTo), destinationPayload);
    copyStringToBuffer(m_appDataTxPayloadToMode, sizeof(m_appDataTxPayloadToMode), "picture");
    m_appDataTxFast = useFastData;
    m_appDataTxLen = payloadBytes;
    bytesToEscapedBuffer(m_appDataTxEscaped, m_appDataTxEscapedSize, m_pictureTxFrameBuffer, payloadBytes);
    bytesToHexBuffer(m_appDataTxHex, m_appDataTxHexSize, m_pictureTxFrameBuffer, payloadBytes);
    Serial.printf("[picture-tx] seq=%u record=0x%02X tile=%u,%u jpeg=%u frame=%u fast=%s control=%s\n",
                  sequence, record, x, y,
                  static_cast<unsigned>(jpegBytes), payloadBytes,
                  useFastData ? "true" : "false", control.c_str());
    return true;
}

bool queueRsMs1PictureTile(String destination, uint8_t sequence, uint8_t record, uint8_t x, uint8_t y,
                           const String& tileHex, bool useFastData,
                           String& error, uint16_t& payloadBytes, size_t& jpegBytes)
{
    if(txQueue == nullptr)
    {
        error = "tx-queue-missing";
        return false;
    }
    if(isPTTPressed || m_isRxOrTxActive || m_pictureTxStreamActive)
    {
        error = "radio-busy";
        return false;
    }
    if(!buildRsMs1PictureTileFrame(destination, sequence, record, x, y,
                                   tileHex, useFastData,
                                   error, payloadBytes, jpegBytes))
    {
        return false;
    }
    xQueueReset(txQueue);
    m_DStarData.addFillFrames(config.appDataTxLeadFillFrames);
    m_DStarData.setDPRS(m_pictureTxFrameBuffer, payloadBytes, useFastData);
    m_DStarData.addFillFrames(config.appDataTxTrailFillFrames);
    return true;
}

void setPictureTxStreamError(const String& error)
{
    copyStringToBuffer(m_pictureTxStreamError, sizeof(m_pictureTxStreamError), error);
}

void resetPictureTxStreamState()
{
    m_pictureTxStreamLength = 0;
    m_pictureTxStreamOffset = 0;
    m_pictureTxStreamStartedMillis = 0;
    m_pictureTxStreamCompletedMillis = 0;
    m_pictureTxStreamTileCount = 0;
    m_pictureTxStreamSequence = 0;
    m_pictureTxStreamActive = false;
    m_pictureTxStreamFast = true;
    m_pictureTxStreamTailQueued = false;
    m_pictureTxStreamError[0] = '\0';
}

bool clearPictureTxStream(String& error)
{
    if(isPTTPressed || m_isRxOrTxActive || m_pictureTxStreamActive)
    {
        error = "radio-busy";
        setPictureTxStreamError(error);
        return false;
    }
    resetPictureTxStreamState();
    return true;
}

bool appendPictureTxStreamFrame(const uint8_t* frame, uint16_t frameLength, String& error)
{
    if(m_pictureTxStreamBuffer == nullptr)
    {
        error = "picture-stream-psram-missing";
        setPictureTxStreamError(error);
        return false;
    }
    if(frame == nullptr || frameLength == 0)
    {
        error = "empty-picture-frame";
        setPictureTxStreamError(error);
        return false;
    }
    if(m_pictureTxStreamLength + frameLength > PICTURE_TX_STREAM_BUFFER_SIZE)
    {
        error = "picture-stream-full";
        setPictureTxStreamError(error);
        return false;
    }

    memcpy(m_pictureTxStreamBuffer + m_pictureTxStreamLength, frame, frameLength);
    m_pictureTxStreamLength += frameLength;
    return true;
}

bool stageRsMs1PictureTile(String destination, uint8_t sequence, uint8_t record, uint8_t x, uint8_t y,
                           const String& tileHex, bool useFastData,
                           String& error, uint16_t& payloadBytes, size_t& jpegBytes)
{
    if(isPTTPressed || m_isRxOrTxActive || m_pictureTxStreamActive)
    {
        error = "radio-busy";
        setPictureTxStreamError(error);
        return false;
    }
    if(m_pictureTxStreamLength > 0 && m_pictureTxStreamFast != useFastData)
    {
        error = "picture-stream-fast-mode-mismatch";
        setPictureTxStreamError(error);
        return false;
    }
    if(m_pictureTxStreamLength > 0 && m_pictureTxStreamSequence != sequence)
    {
        error = "picture-stream-sequence-mismatch";
        setPictureTxStreamError(error);
        return false;
    }
    if(!buildRsMs1PictureTileFrame(destination, sequence, record, x, y,
                                   tileHex, useFastData,
                                   error, payloadBytes, jpegBytes))
    {
        setPictureTxStreamError(error);
        return false;
    }
    if(!appendPictureTxStreamFrame(m_pictureTxFrameBuffer, payloadBytes, error))
    {
        return false;
    }

    m_pictureTxStreamFast = useFastData;
    m_pictureTxStreamSequence = sequence;
    m_pictureTxStreamTileCount++;
    m_pictureTxTileCount++;
    m_pictureTxLastMillis = millis();
    m_pictureTxStreamError[0] = '\0';
    return true;
}

uint8_t pictureTxStreamChunkBytes()
{
    return m_pictureTxStreamFast ?
           DStarDV::BYTES_PER_PACKET_FAST :
           DStarDV::BYTES_PER_PACKET_SLOW;
}

void servicePictureTxStream()
{
    if(!m_pictureTxStreamActive)
    {
        return;
    }
    if(txQueue == nullptr)
    {
        setPictureTxStreamError("tx-queue-missing");
        m_pictureTxStreamActive = false;
        return;
    }

    uint8_t chunkBytes = pictureTxStreamChunkBytes();
    while(m_pictureTxStreamOffset < m_pictureTxStreamLength &&
          uxQueueSpacesAvailable(txQueue) >= 4)
    {
        uint32_t remaining = m_pictureTxStreamLength - m_pictureTxStreamOffset;
        uint8_t chunk = remaining > chunkBytes ? chunkBytes : static_cast<uint8_t>(remaining);
        m_DStarData.setDPRS(m_pictureTxStreamBuffer + m_pictureTxStreamOffset,
                            chunk,
                            m_pictureTxStreamFast);
        m_pictureTxStreamOffset += chunk;
    }

    if(m_pictureTxStreamOffset < m_pictureTxStreamLength)
    {
        return;
    }

    if(!m_pictureTxStreamTailQueued)
    {
        uint8_t trailFrames = config.appDataTxTrailFillFrames;
        if(uxQueueSpacesAvailable(txQueue) < trailFrames)
        {
            return;
        }
        m_DStarData.addFillFrames(trailFrames);
        m_pictureTxStreamTailQueued = true;
        Serial.printf("[picture-tx-stream] staged all bytes=%lu tiles=%u, trailFill=%u\n",
                      static_cast<unsigned long>(m_pictureTxStreamLength),
                      m_pictureTxStreamTileCount,
                      trailFrames);
    }

    if(!isPTTPressed && uxQueueMessagesWaiting(txQueue) == 0)
    {
        m_pictureTxStreamActive = false;
        m_pictureTxStreamCompletedMillis = millis();
        Serial.printf("[picture-tx-stream] completed bytes=%lu tiles=%u\n",
                      static_cast<unsigned long>(m_pictureTxStreamLength),
                      m_pictureTxStreamTileCount);
    }
}

bool startPictureTxStream(String& error)
{
    if(txQueue == nullptr)
    {
        error = "tx-queue-missing";
        setPictureTxStreamError(error);
        return false;
    }
    if(m_pictureTxStreamBuffer == nullptr)
    {
        error = "picture-stream-psram-missing";
        setPictureTxStreamError(error);
        return false;
    }
    if(m_pictureTxStreamLength == 0)
    {
        error = "picture-stream-empty";
        setPictureTxStreamError(error);
        return false;
    }
    if(isPTTPressed || m_isRxOrTxActive || m_pictureTxStreamActive)
    {
        error = "radio-busy";
        setPictureTxStreamError(error);
        return false;
    }

    xQueueReset(txQueue);
    m_DStarData.addFillFrames(config.appDataTxLeadFillFrames);
    if(m_pictureTxMessage[0] != '\0')
    {
        String sourcePayload = rsms1::payloadCallsign(config.callsign, "MYCALL");
        String destinationPayload(m_appDataTxPayloadTo);
        if(destinationPayload.isEmpty())
        {
            destinationPayload = rsms1::payloadCallsign(config.companion, "");
        }
        String text(m_pictureTxMessage);
        String control;
        uint16_t payloadBytes{0};
        memset(m_rsMs1aTxBuffer, 0, sizeof(m_rsMs1aTxBuffer));
        if(!rsms1::buildPictureTextFrame(sourcePayload, destinationPayload, text,
                                         m_pictureTxStreamSequence,
                                         m_rsMs1aTxBuffer,
                                         min(static_cast<size_t>(appDataPayloadCapacityBytesFor(m_pictureTxStreamFast)),
                                             sizeof(m_rsMs1aTxBuffer)),
                                         payloadBytes, control, error))
        {
            xQueueReset(txQueue);
            setPictureTxStreamError(error);
            return false;
        }
        m_DStarData.setDPRS(m_rsMs1aTxBuffer, payloadBytes, m_pictureTxStreamFast);
        Serial.printf("[picture-tx-stream] attached text picture=%u len=%u control=%s\n",
                      m_pictureTxStreamSequence, payloadBytes, control.c_str());
    }
    if(m_pictureTxGps[0] != '\0')
    {
        String gpsPayload(m_pictureTxGps);
        if(!gpsPayload.endsWith("\r"))
        {
            gpsPayload += "\r";
        }
        auto crc = m_dStarHeaderCoder.calcCCITTCRC((uint8_t*)gpsPayload.c_str(), 0, gpsPayload.length());
        char crcHex[5];
        snprintf(crcHex, sizeof(crcHex), "%04X", crc);
        String dprs = String("$$CRC") + crcHex + "," + gpsPayload;
        m_DStarData.setDPRS((uint8_t*)dprs.c_str(), dprs.length(), m_pictureTxStreamFast);
    }
    m_pictureTxStreamOffset = 0;
    m_pictureTxStreamStartedMillis = millis();
    m_pictureTxStreamCompletedMillis = 0;
    m_pictureTxStreamTailQueued = false;
    m_pictureTxStreamActive = true;
    m_pictureTxStreamError[0] = '\0';
    servicePictureTxStream();

    if(uxQueueMessagesWaiting(txQueue) == 0)
    {
        m_pictureTxStreamActive = false;
        error = "picture-stream-queue-empty";
        setPictureTxStreamError(error);
        return false;
    }

    bool started = triggerQueuedTransmission("web-picture-stream", false);
    if(!started)
    {
        m_pictureTxStreamActive = false;
        if(error.isEmpty())
        {
            error = "tx-start-failed";
        }
        setPictureTxStreamError(error);
        return false;
    }

    Serial.printf("[picture-tx-stream] started bytes=%lu tiles=%u fast=%s leadFill=%u\n",
                  static_cast<unsigned long>(m_pictureTxStreamLength),
                  m_pictureTxStreamTileCount,
                  m_pictureTxStreamFast ? "true" : "false",
                  config.appDataTxLeadFillFrames);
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

        RemoteGpsLogEntry* psramGpsLog = static_cast<RemoteGpsLogEntry*>(
            heap_caps_calloc(REMOTE_GPS_LOG_PSRAM_COUNT,
                             sizeof(RemoteGpsLogEntry),
                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if(psramGpsLog != nullptr)
        {
            m_remoteGpsLog = psramGpsLog;
            m_remoteGpsCapacity = REMOTE_GPS_LOG_PSRAM_COUNT;
            m_remoteGpsSize = 0;
            m_remoteGpsNext = 0;
            m_remoteGpsNewestId = 0;
            m_remoteGpsInPsram = true;
        }

        char* psramRxLine = static_cast<char*>(
            heap_caps_malloc(RSMS1A_RX_LINE_PSRAM_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if(psramRxLine != nullptr)
        {
            psramRxLine[0] = '\0';
            m_rsMs1aRxLine = psramRxLine;
            m_rsMs1aRxLineCapacity = RSMS1A_RX_LINE_PSRAM_SIZE;
        }

        m_pictureParseBuffer = static_cast<uint8_t*>(
            heap_caps_malloc(PICTURE_PARSE_BUFFER_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        m_pictureTxFrameBuffer = static_cast<uint8_t*>(
            heap_caps_malloc(PICTURE_TX_FRAME_BUFFER_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        m_pictureTxStreamBuffer = static_cast<uint8_t*>(
            heap_caps_malloc(PICTURE_TX_STREAM_BUFFER_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        m_pictureTileMeta = static_cast<PictureTileMeta*>(
            heap_caps_calloc(PICTURE_MAX_TILES, sizeof(PictureTileMeta), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        m_pictureTileStorage = static_cast<uint8_t*>(
            heap_caps_malloc(static_cast<size_t>(PICTURE_MAX_TILES) * PICTURE_TILE_SLOT_BYTES,
                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if(m_pictureParseBuffer != nullptr &&
           m_pictureTxFrameBuffer != nullptr &&
           m_pictureTileMeta != nullptr &&
           m_pictureTileStorage != nullptr)
        {
            m_pictureRx.inPsram = true;
        }
        else
        {
            Serial.println("[memory] Picture buffers unavailable; picture tab will report disabled.");
        }
        if(m_pictureTxStreamBuffer == nullptr)
        {
            Serial.println("[memory] Picture TX stream buffer unavailable; picture TX staging is disabled.");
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
    Serial.printf("[memory] chat capacity=%u (%s) gpsLog=%u (%s) web response=%u (%s)\n",
                  m_rsMs1aChatLog.capacity(),
                  m_rsMs1aChatLog.inPsram() ? "psram" : "internal",
                  m_remoteGpsCapacity,
                  m_remoteGpsInPsram ? "psram" : "internal",
                  static_cast<unsigned>(webResponse.capacity()),
                  webResponseInPsram ? "psram" : "internal");
    Serial.printf("[memory] app line=%u (%s) picture=%s tileSlot=%u maxTiles=%u\n",
                  static_cast<unsigned>(m_rsMs1aRxLineCapacity),
                  m_rsMs1aRxLine == m_rsMs1aRxLineFallback ? "internal" : "psram",
                  m_pictureRx.inPsram ? "psram" : "disabled",
                  PICTURE_TILE_SLOT_BYTES,
                  PICTURE_MAX_TILES);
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
    bool localValid = hasUsableLocation();
    double localLat = localValid ? activeLatitude() : 0.0;
    double localLon = localValid ? activeLongitude() : 0.0;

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
    printJsonNumberField(webResponse, "ActiveAltitudeFeet", hasUsableLocation() ? activeAltitudeFeet() : 0);
    printJsonNumberField(webResponse, "RemoteGpsCapacity", m_remoteGpsCapacity);
    printJsonNumberField(webResponse, "RemoteGpsStored", m_remoteGpsSize);
    printJsonBoolField(webResponse, "RemoteGpsInPsram", m_remoteGpsInPsram);
    webResponse.printf("\"RemoteGpsNewestId\":%lu,", static_cast<unsigned long>(m_remoteGpsNewestId));
    webResponse.print("\"RemoteGps\":[");
    uint16_t emittedGpsEntries{0};
    uint32_t cursorId{0xFFFFFFFFUL};
    while(emittedGpsEntries < m_remoteGpsSize)
    {
        uint32_t bestId{0};
        uint16_t index{0};
        for(uint16_t i = 0; i < m_remoteGpsCapacity; i++)
        {
            uint32_t id = m_remoteGpsLog[i].id;
            if(id != 0 && id < cursorId && id > bestId)
            {
                bestId = id;
                index = i;
            }
        }
        if(bestId == 0)
        {
            break;
        }
        const RemoteGpsLogEntry& entry = m_remoteGpsLog[index];
        if(emittedGpsEntries > 0)
        {
            webResponse.print(',');
        }
        cursorId = bestId;
        emittedGpsEntries++;
        double distanceKm = localValid ?
                            distanceKmBetween(localLat, localLon, entry.latitude, entry.longitude) :
                            0.0;
        double bearingDeg = localValid ?
                            bearingDegBetween(localLat, localLon, entry.latitude, entry.longitude) :
                            0.0;
        webResponse.print('{');
        webResponse.printf("\"id\":%lu,", static_cast<unsigned long>(entry.id));
        printJsonCStringField(webResponse, "utc", entry.utc);
        printJsonCStringField(webResponse, "call", entry.callsign);
        printJsonCStringField(webResponse, "source", entry.source);
        printJsonCStringField(webResponse, "position", entry.position);
        printJsonBoolField(webResponse, "hasPictureNumber", entry.hasPictureNumber);
        printJsonNumberField(webResponse, "pictureNumber", entry.hasPictureNumber ? entry.pictureNumber : -1);
        webResponse.printf("\"lat\":\"%.6f\",", entry.latitude);
        webResponse.printf("\"lon\":\"%.6f\",", entry.longitude);
        webResponse.printf("\"ageSec\":%lu,", static_cast<unsigned long>((millis() - entry.receivedMillis) / 1000));
        printJsonBoolField(webResponse, "hasRange", localValid);
        webResponse.printf("\"distanceKm\":\"%.2f\",", distanceKm);
        webResponse.printf("\"distanceMi\":\"%.2f\",", distanceKm * 0.621371);
        webResponse.printf("\"bearingDeg\":\"%.0f\"", bearingDeg);
        webResponse.print('}');
    }
    webResponse.print(']');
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
    printJsonNumberField(webResponse, "AppDataRxPreambleByteCount", m_appDataRxPreambleByteCount);
    printJsonNumberField(webResponse, "AppDataRxResyncCount", m_appDataRxResyncCount);
    printJsonNumberField(webResponse, "AppDataRxPendingLen", m_rsMs1aRxLinePos);
    printJsonNumberField(webResponse, "AppDataRxLineIdleTimeoutMs", RSMS1A_RX_LINE_IDLE_TIMEOUT_MS);
    printJsonNumberField(webResponse, "PictureRxLineIdleTimeoutMs", PICTURE_RX_LINE_IDLE_TIMEOUT_MS);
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
    printJsonNumberField(webResponse, "AppDataRxPreambleByteCount", m_appDataRxPreambleByteCount);
    printJsonNumberField(webResponse, "AppDataRxResyncCount", m_appDataRxResyncCount);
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

void printHexJsonString(Print& out, const uint8_t* data, uint16_t length)
{
    out.print('"');
    for(uint16_t i = 0; i < length; i++)
    {
        out.print(hexNibble(data[i] >> 4));
        out.print(hexNibble(data[i]));
    }
    out.print('"');
}

uint8_t parseByteArg(const char* name, uint8_t fallback)
{
    if(!server.hasArg(name))
    {
        return fallback;
    }
    String value = server.arg(name);
    value.trim();
    if(value.startsWith("0x") || value.startsWith("0X"))
    {
        char* end{nullptr};
        unsigned long parsed = strtoul(value.c_str() + 2, &end, 16);
        return end != value.c_str() + 2 ? static_cast<uint8_t>(parsed & 0xFF) : fallback;
    }
    return static_cast<uint8_t>(constrain(value.toInt(), 0, 255));
}

void writePictureJson(bool queued = false, bool includeQueued = false, int code = 200,
                      const String& error = "", uint16_t payloadBytes = 0, size_t jpegBytes = 0)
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
    printJsonBoolField(webResponse, "enabled", m_pictureRx.inPsram);
    printJsonBoolField(webResponse, "available", m_pictureRx.available);
    printJsonBoolField(webResponse, "inPsram", m_pictureRx.inPsram);
    printJsonCStringField(webResponse, "source", m_pictureRx.source);
    printJsonCStringField(webResponse, "destination", m_pictureRx.destination);
    printJsonCStringField(webResponse, "utc", m_pictureRx.utc);
    printJsonCStringField(webResponse, "message", m_pictureRx.message);
    printJsonCStringField(webResponse, "gps", m_pictureRx.gps);
    printJsonCStringField(webResponse, "metadata", m_pictureRx.metadata);
    printJsonCStringField(webResponse, "lastError", m_pictureRx.lastError);
    printJsonNumberField(webResponse, "sequence", m_pictureRx.sequence);
    printJsonNumberField(webResponse, "record", m_pictureRx.record);
    printJsonNumberField(webResponse, "quality", rsms1::pictureQualityForRecord(m_pictureRx.record));
    printJsonNumberField(webResponse, "width", m_pictureRx.width);
    printJsonNumberField(webResponse, "height", m_pictureRx.height);
    printJsonNumberField(webResponse, "tileSize", rsms1::PICTURE_TILE_SIZE);
    printJsonNumberField(webResponse, "tilesX", m_pictureRx.tilesX);
    printJsonNumberField(webResponse, "tilesY", m_pictureRx.tilesY);
    printJsonNumberField(webResponse, "tileCount", m_pictureRx.tileCount);
    printJsonNumberField(webResponse, "receivedTiles", m_pictureRx.receivedTiles);
    webResponse.printf("\"newestTileUpdateId\":%lu,", static_cast<unsigned long>(m_pictureRx.newestTileUpdateId));
    webResponse.printf("\"frameCount\":%lu,", static_cast<unsigned long>(m_pictureRx.frameCount));
    webResponse.printf("\"metadataCount\":%lu,", static_cast<unsigned long>(m_pictureRx.metadataCount));
    webResponse.printf("\"rejectedCount\":%lu,", static_cast<unsigned long>(m_pictureRx.rejectedCount));
    webResponse.printf("\"controlMismatchCount\":%lu,", static_cast<unsigned long>(m_pictureRx.controlMismatchCount));
    webResponse.printf("\"oversizedCount\":%lu,", static_cast<unsigned long>(m_pictureRx.oversizedCount));
    webResponse.printf("\"firstMillis\":%lu,", static_cast<unsigned long>(m_pictureRx.firstMillis));
    webResponse.printf("\"lastMillis\":%lu,", static_cast<unsigned long>(m_pictureRx.lastMillis));
    webResponse.printf("\"nowMillis\":%lu,", static_cast<unsigned long>(millis()));
    webResponse.printf("\"txLastMillis\":%lu,", static_cast<unsigned long>(m_pictureTxLastMillis));
    webResponse.printf("\"txTileCount\":%lu,", static_cast<unsigned long>(m_pictureTxTileCount));
    webResponse.printf("\"txRejectedCount\":%lu,", static_cast<unsigned long>(m_pictureTxRejectedCount));
    webResponse.printf("\"txStreamLength\":%lu,", static_cast<unsigned long>(m_pictureTxStreamLength));
    webResponse.printf("\"txStreamOffset\":%lu,", static_cast<unsigned long>(m_pictureTxStreamOffset));
    webResponse.printf("\"txStreamStartedMillis\":%lu,", static_cast<unsigned long>(m_pictureTxStreamStartedMillis));
    webResponse.printf("\"txStreamCompletedMillis\":%lu,", static_cast<unsigned long>(m_pictureTxStreamCompletedMillis));
    printJsonNumberField(webResponse, "txStreamTileCount", m_pictureTxStreamTileCount);
    printJsonNumberField(webResponse, "txStreamCapacityBytes", static_cast<long>(PICTURE_TX_STREAM_BUFFER_SIZE));
    printJsonBoolField(webResponse, "txStreamInPsram", m_pictureTxStreamBuffer != nullptr);
    printJsonBoolField(webResponse, "txStreamActive", m_pictureTxStreamActive);
    printJsonBoolField(webResponse, "txStreamFast", m_pictureTxStreamFast);
    printJsonBoolField(webResponse, "txStreamTailQueued", m_pictureTxStreamTailQueued);
    printJsonCStringField(webResponse, "txStreamError", m_pictureTxStreamError);
    printJsonBoolField(webResponse, "txUploadOk", m_pictureTxUploadOk);
    printJsonBoolField(webResponse, "txUploadActive", m_pictureTxUploadActive);
    webResponse.printf("\"txUploadBytes\":%lu,", static_cast<unsigned long>(m_pictureTxUploadBytes));
    printJsonNumberField(webResponse, "txUploadTileCount", m_pictureTxUploadTileCount);
    printJsonCStringField(webResponse, "txUploadError", m_pictureTxUploadError);
    printJsonNumberField(webResponse, "payloadBytes", payloadBytes);
    printJsonNumberField(webResponse, "jpegBytes", static_cast<long>(jpegBytes));
    printJsonNumberField(webResponse, "maxTilePayloadBytes", PICTURE_TX_JPEG_MAX_BYTES);
    printJsonNumberField(webResponse, "tileSlotBytes", PICTURE_TILE_SLOT_BYTES);
    printJsonNumberField(webResponse, "maxTiles", PICTURE_MAX_TILES);
    printJsonNumberField(webResponse, "tileBatchDefaultLimit", PICTURE_TILE_RESPONSE_DEFAULT_LIMIT);
    printJsonNumberField(webResponse, "appRfCapacityBytesSlow", appDataPayloadCapacityBytesFor(false));
    printJsonNumberField(webResponse, "appRfCapacityBytesFast", appDataPayloadCapacityBytesFor(true));
    printJsonNumberField(webResponse, "AppDataRxPreambleByteCount", m_appDataRxPreambleByteCount);
    printJsonNumberField(webResponse, "AppDataRxResyncCount", m_appDataRxResyncCount);
    printJsonNumberField(webResponse, "AppDataRxPendingLen", m_rsMs1aRxLinePos);
    printJsonStringField(webResponse, "AppDataRxLastKind", String(m_appDataRxLastKind));
    printJsonStringField(webResponse, "AppDataRxLastEscaped", String(m_appDataRxLastEscaped));
    printJsonStringField(webResponse, "AppDataRxLastMalformedReason", String(m_appDataRxLastMalformedReason));
    printJsonBoolField(webResponse, "useFastDataDefault", config.isFastDataEnabled);
    printJsonNumberField(webResponse, "TxPendingFrames", txQueue == nullptr ? 0 : uxQueueMessagesWaiting(txQueue));
    printJsonBoolField(webResponse, "PttActive", isPTTPressed);
    printJsonBoolField(webResponse, "RadioActive", m_isRxOrTxActive);
    printJsonStringField(webResponse, "DestinationCallsign", config.companion);
    webResponse.printf("\"RXFrequency\":\"%.3f\",", receiveFrequencyMHz());
    webResponse.printf("\"TXFrequency\":\"%.3f\",", transmitFrequencyMHz());
    printJsonBoolField(webResponse, "Duplex", isDuplexEnabled(), false);
    webResponse.print('}');
    sendBufferedResponse(code, "application/json");
}

void writePictureTilesJson()
{
    uint32_t afterId{0};
    if(server.hasArg("after"))
    {
        afterId = strtoul(server.arg("after").c_str(), nullptr, 10);
    }
    uint8_t limit = PICTURE_TILE_RESPONSE_DEFAULT_LIMIT;
    if(server.hasArg("limit"))
    {
        limit = constrain(server.arg("limit").toInt(), 1, PICTURE_TILE_RESPONSE_MAX_LIMIT);
    }

    webResponse.reset();
    webResponse.print('{');
    printJsonBoolField(webResponse, "enabled", m_pictureRx.inPsram);
    printJsonBoolField(webResponse, "available", m_pictureRx.available);
    webResponse.printf("\"after\":%lu,", static_cast<unsigned long>(afterId));
    webResponse.printf("\"newestTileUpdateId\":%lu,", static_cast<unsigned long>(m_pictureRx.newestTileUpdateId));
    printJsonNumberField(webResponse, "width", m_pictureRx.width);
    printJsonNumberField(webResponse, "height", m_pictureRx.height);
    printJsonNumberField(webResponse, "tilesX", m_pictureRx.tilesX);
    printJsonNumberField(webResponse, "tilesY", m_pictureRx.tilesY);
    printJsonNumberField(webResponse, "tileSize", rsms1::PICTURE_TILE_SIZE);
    printJsonNumberField(webResponse, "tileCount", m_pictureRx.tileCount);
    printJsonNumberField(webResponse, "receivedTiles", m_pictureRx.receivedTiles);
    webResponse.print("\"tiles\":[");

    bool first{true};
    uint8_t emitted{0};
    uint32_t cursor = afterId;
    while(emitted < limit && m_pictureTileMeta != nullptr && m_pictureTileStorage != nullptr && m_pictureRx.tileCount > 0)
    {
        uint16_t bestIndex{0};
        uint32_t bestUpdate{0xFFFFFFFFUL};
        for(uint16_t i = 0; i < m_pictureRx.tileCount && i < PICTURE_MAX_TILES; i++)
        {
            uint32_t update = m_pictureTileMeta[i].updateId;
            if(update > cursor && update < bestUpdate)
            {
                bestUpdate = update;
                bestIndex = i;
            }
        }
        if(bestUpdate == 0xFFFFFFFFUL)
        {
            break;
        }
        PictureTileMeta& meta = m_pictureTileMeta[bestIndex];
        uint8_t* slot = pictureTileSlot(bestIndex);
        if(slot != nullptr && meta.length > 0)
        {
            if(!first)
            {
                webResponse.print(',');
            }
            first = false;
            uint8_t x = m_pictureRx.tilesX == 0 ? 0 : bestIndex % m_pictureRx.tilesX;
            uint8_t y = m_pictureRx.tilesX == 0 ? 0 : bestIndex / m_pictureRx.tilesX;
            webResponse.print('{');
            printJsonNumberField(webResponse, "i", bestIndex);
            printJsonNumberField(webResponse, "x", x);
            printJsonNumberField(webResponse, "y", y);
            webResponse.printf("\"u\":%lu,", static_cast<unsigned long>(meta.updateId));
            printJsonNumberField(webResponse, "len", meta.length);
            printJsonNumberField(webResponse, "checksum", meta.checksum);
            webResponse.print("\"hex\":");
            printHexJsonString(webResponse, slot, meta.length);
            webResponse.print('}');
            emitted++;
        }
        cursor = bestUpdate;
    }

    bool hasMore = cursor < m_pictureRx.newestTileUpdateId;
    webResponse.print("],");
    printJsonNumberField(webResponse, "count", emitted);
    webResponse.printf("\"nextAfter\":%lu,", static_cast<unsigned long>(cursor));
    printJsonBoolField(webResponse, "hasMore", hasMore, false);
    webResponse.print('}');
    sendBufferedResponse(200, "application/json");
}

void handleApiPictureTx()
{
    String destination = server.hasArg("DestinationCallsign") ? server.arg("DestinationCallsign") : config.companion;
    uint8_t sequence = parseByteArg("PictureNumber", 0x44);
    uint8_t record = parseByteArg("Record", rsms1::PICTURE_RECORD_320X240);
    uint8_t x = parseByteArg("X", 0);
    uint8_t y = parseByteArg("Y", 0);
    bool useFastData = server.hasArg("UseFastData") ?
                       parseBoolValue(server.arg("UseFastData"), true) :
                       true;
    bool stageOnly = server.hasArg("StageOnly") ?
                     parseBoolValue(server.arg("StageOnly"), false) :
                     false;
    String tileHex = server.hasArg("TileHex") ? server.arg("TileHex") : "";
    if(server.hasArg("Message"))
    {
        String message = server.arg("Message");
        message.replace("\r", " ");
        message.replace("\n", " ");
        message.trim();
        copyStringToBuffer(m_pictureTxMessage, sizeof(m_pictureTxMessage), message.substring(0, sizeof(m_pictureTxMessage) - 1));
    }
    if(server.hasArg("Gps"))
    {
        String gpsText = server.arg("Gps");
        gpsText.replace("\r", " ");
        gpsText.replace("\n", " ");
        gpsText.trim();
        copyStringToBuffer(m_pictureTxGps, sizeof(m_pictureTxGps), gpsText.substring(0, sizeof(m_pictureTxGps) - 1));
    }

    String error;
    uint16_t payloadBytes{0};
    size_t jpegBytes{0};
    bool queued{false};
    if(stageOnly)
    {
        queued = stageRsMs1PictureTile(destination, sequence, record, x, y,
                                       tileHex, useFastData, error, payloadBytes, jpegBytes);
    }
    else
    {
        queued = queueRsMs1PictureTile(destination, sequence, record, x, y,
                                       tileHex, useFastData, error, payloadBytes, jpegBytes);
        if(queued)
        {
            queued = triggerQueuedTransmission("web-picture", false);
            if(!queued && error.isEmpty())
            {
                error = "tx-start-failed";
            }
        }
        if(queued)
        {
            m_pictureTxTileCount++;
            m_pictureTxLastMillis = millis();
        }
    }
    if(queued)
    {
        if(stageOnly)
        {
            Serial.printf("[picture-tx-stream] staged tile=%u,%u payload=%u streamBytes=%lu tiles=%u\n",
                          x, y, payloadBytes,
                          static_cast<unsigned long>(m_pictureTxStreamLength),
                          m_pictureTxStreamTileCount);
        }
    }
    else
    {
        m_pictureTxRejectedCount++;
        Serial.printf("[picture-tx] rejected tile=%u,%u reason=%s\n", x, y, error.c_str());
    }
    writePictureJson(queued, true, queued ? 200 : 409, error, payloadBytes, jpegBytes);
}

void handleApiPictureTxClear()
{
    String error;
    bool cleared = clearPictureTxStream(error);
    writePictureJson(cleared, true, cleared ? 200 : 409, error);
}

void handleApiPictureTxStart()
{
    String error;
    bool started = startPictureTxStream(error);
    if(!started)
    {
        m_pictureTxRejectedCount++;
    }
    writePictureJson(started, true, started ? 200 : 409, error);
}

void failPictureTxUpload(const String& error)
{
    m_pictureTxUploadOk = false;
    copyStringToBuffer(m_pictureTxUploadError, sizeof(m_pictureTxUploadError), error);
    resetPictureTxStreamState();
    setPictureTxStreamError(error);
}

void beginPictureTxUpload()
{
    m_pictureTxUploadOk = false;
    m_pictureTxUploadActive = true;
    m_pictureTxUploadBytes = 0;
    m_pictureTxUploadTileCount = 0;
    m_pictureTxUploadError[0] = '\0';

    if(isPTTPressed || m_isRxOrTxActive || m_pictureTxStreamActive)
    {
        failPictureTxUpload("radio-busy");
        return;
    }
    if(m_pictureTxStreamBuffer == nullptr)
    {
        failPictureTxUpload("picture-stream-psram-missing");
        return;
    }

    resetPictureTxStreamState();

    String destination = server.hasArg("DestinationCallsign") ? server.arg("DestinationCallsign") : config.companion;
    destination.trim();
    destination.toUpperCase();
    if(destination.isEmpty())
    {
        destination = "CQCQCQ";
    }
    destination = destination.substring(0, 8);
    applyConfigValue("Companion", destination, config);

    uint8_t sequence = parseByteArg("PictureNumber", 0x44);
    bool useFastData = server.hasArg("UseFastData") ?
                       parseBoolValue(server.arg("UseFastData"), true) :
                       true;
    uint16_t tileCount = server.hasArg("TileCount") ?
                         static_cast<uint16_t>(constrain(server.arg("TileCount").toInt(), 0, PICTURE_MAX_TILES)) :
                         0;

    if(server.hasArg("Message"))
    {
        String message = server.arg("Message");
        message.replace("\r", " ");
        message.replace("\n", " ");
        message.trim();
        copyStringToBuffer(m_pictureTxMessage, sizeof(m_pictureTxMessage),
                           message.substring(0, sizeof(m_pictureTxMessage) - 1));
    }
    else
    {
        m_pictureTxMessage[0] = '\0';
    }
    if(server.hasArg("Gps"))
    {
        String gpsText = server.arg("Gps");
        gpsText.replace("\r", " ");
        gpsText.replace("\n", " ");
        gpsText.trim();
        copyStringToBuffer(m_pictureTxGps, sizeof(m_pictureTxGps),
                           gpsText.substring(0, sizeof(m_pictureTxGps) - 1));
    }
    else
    {
        m_pictureTxGps[0] = '\0';
    }

    String destinationPayload = rsms1::payloadCallsign(destination, "");
    copyStringToBuffer(m_appDataTxPayloadTo, sizeof(m_appDataTxPayloadTo), destinationPayload);
    copyStringToBuffer(m_appDataTxPayloadToMode, sizeof(m_appDataTxPayloadToMode), "picture-upload");
    m_pictureTxStreamFast = useFastData;
    m_pictureTxStreamSequence = sequence;
    m_pictureTxStreamTileCount = tileCount;
    m_pictureTxUploadTileCount = tileCount;
    m_appDataTxFast = useFastData;
    m_pictureTxUploadOk = true;
}

void finishPictureTxUpload()
{
    if(m_pictureTxUploadOk && m_pictureTxStreamLength == 0)
    {
        failPictureTxUpload("picture-upload-empty");
    }
    if(m_pictureTxUploadOk)
    {
        m_pictureTxUploadBytes = m_pictureTxStreamLength;
        m_appDataTxLen = static_cast<uint16_t>(m_pictureTxStreamLength > 65535UL ? 65535UL : m_pictureTxStreamLength);
        uint16_t debugLength = static_cast<uint16_t>(m_pictureTxStreamLength > 1024UL ? 1024UL : m_pictureTxStreamLength);
        bytesToEscapedBuffer(m_appDataTxEscaped, m_appDataTxEscapedSize,
                             m_pictureTxStreamBuffer, debugLength);
        bytesToHexBuffer(m_appDataTxHex, m_appDataTxHexSize,
                         m_pictureTxStreamBuffer, debugLength);
        m_pictureTxTileCount += m_pictureTxUploadTileCount;
        m_pictureTxLastMillis = millis();
        Serial.printf("[picture-tx-upload] staged bytes=%lu tiles=%u fast=%s\n",
                      static_cast<unsigned long>(m_pictureTxStreamLength),
                      m_pictureTxStreamTileCount,
                      m_pictureTxStreamFast ? "true" : "false");
    }
    m_pictureTxUploadActive = false;
}

void handleApiPictureTxUploadBody()
{
    HTTPUpload& upload = server.upload();
    if(upload.status == UPLOAD_FILE_START)
    {
        beginPictureTxUpload();
        return;
    }
    if(upload.status == UPLOAD_FILE_WRITE)
    {
        if(!m_pictureTxUploadOk)
        {
            return;
        }
        if(m_pictureTxStreamLength + upload.currentSize > PICTURE_TX_STREAM_BUFFER_SIZE)
        {
            failPictureTxUpload("picture-stream-full");
            return;
        }
        String error;
        if(!appendPictureTxStreamFrame(upload.buf, static_cast<uint16_t>(upload.currentSize), error))
        {
            failPictureTxUpload(error);
            return;
        }
        m_pictureTxUploadBytes = m_pictureTxStreamLength;
        return;
    }
    if(upload.status == UPLOAD_FILE_END)
    {
        finishPictureTxUpload();
        return;
    }
    if(upload.status == UPLOAD_FILE_ABORTED)
    {
        failPictureTxUpload("picture-upload-aborted");
        m_pictureTxUploadActive = false;
    }
}

void handleApiPictureTxUploadComplete()
{
    String error = m_pictureTxUploadOk ? "" :
                   String(m_pictureTxUploadError[0] == '\0' ? "picture-upload-failed" : m_pictureTxUploadError);
    writePictureJson(m_pictureTxUploadOk, true, m_pictureTxUploadOk ? 200 : 409, error);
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
        webResponse.printf("\"appRxLineCapacity\":%u,\"pictureEnabled\":%s,\"pictureTileSlotBytes\":%u,",
            static_cast<unsigned>(m_rsMs1aRxLineCapacity),
            m_pictureRx.inPsram ? "true" : "false",
            PICTURE_TILE_SLOT_BYTES);
        webResponse.printf("\"pictureMaxTiles\":%u,\"pictureReceivedTiles\":%u,\"pictureNewestTileUpdateId\":%lu,",
            PICTURE_MAX_TILES,
            m_pictureRx.receivedTiles,
            static_cast<unsigned long>(m_pictureRx.newestTileUpdateId));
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
    server.on("/api/picture", HTTP_GET, []()
    {
        writePictureJson();
    });
    server.on("/api/picture/tiles", HTTP_GET, []()
    {
        writePictureTilesJson();
    });
    server.on("/api/picture/tx", HTTP_POST, []()
    {
        handleApiPictureTx();
    });
    server.on("/api/picture/tx/upload", HTTP_POST, []()
    {
        handleApiPictureTxUploadComplete();
    },
    []()
    {
        handleApiPictureTxUploadBody();
    });
    server.on("/api/picture/tx/clear", HTTP_POST, []()
    {
        handleApiPictureTxClear();
    });
    server.on("/api/picture/tx/start", HTTP_POST, []()
    {
        handleApiPictureTxStart();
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
    servicePictureTxStream();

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
    if(txQueue != nullptr && uxQueueMessagesWaiting(txQueue) && !isPTTPressed && !m_pictureTxStreamActive)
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

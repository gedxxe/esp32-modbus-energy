"""Generate GitHub-safe local SVGs from the firmware configuration (stdlib only)."""
from pathlib import Path
from html import escape
import re
import csv
import io
import sys

ROOT=Path(__file__).resolve().parent.parent
ASSETS=ROOT/'docs/assets'
BG='#f5f8f8'; PANEL='#ffffff'; LINE='#cbdada'; TEXT='#183438'; MUTED='#587176'
RED='#b5534a'; GRAY='#5d6f76'; BLUE='#087e82'; GREEN='#28755e'; PURPLE='#6d5897'; AMBER='#906121'
version=re.search(r'FIRMWARE_VERSION\[\] = "([^"]+)"',(ROOT/'firmware/include/version.h').read_text(encoding='utf-8')).group(1)
ini=(ROOT/'firmware/platformio.ini').read_text(encoding='utf-8')
libs=dict(re.findall(r'^\s+([^\n]+)@([\d.]+)\s*$',ini,re.M))
def write_generated(path,contents):
    if '--check' in sys.argv:
        if not path.exists() or path.read_text(encoding='utf-8')!=contents:
            raise SystemExit(f'Stale generated asset: {path.relative_to(ROOT)}; run tools/generate_docs.py')
    else:
        path.parent.mkdir(parents=True,exist_ok=True);path.write_text(contents,encoding='utf-8')

class SVG:
    def __init__(self,w,h,title,desc='Midea Fort schematic. Labels and colors identify connections. Screen values are simulated.'):
        self.w=w;self.h=h;self.parts=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" role="img" aria-labelledby="title desc"><title id="title">{escape(title)}</title><desc id="desc">{escape(desc)}</desc><rect width="100%" height="100%" fill="{BG}"/>']
    def rect(self,x,y,w,h,fill=PANEL,stroke=LINE,r=16):
        self.parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}"/>')
    def text(self,x,y,s,size=18,color=TEXT,weight=400,anchor='start',mono=False):
        self.parts.append(f'<text x="{x}" y="{y}" fill="{color}" font-family="{("Consolas, monospace" if mono else "Arial, sans-serif")}" font-size="{size}" font-weight="{weight}" text-anchor="{anchor}">{escape(str(s))}</text>')
    def wire(self,points,color=BLUE,width=3,dash=False):
        self.parts.append(f'<polyline points="{" ".join(f"{x},{y}" for x,y in points)}" fill="none" stroke="{color}" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round"'+(' stroke-dasharray="7 6"' if dash else '')+'/>')
    def dot(self,x,y,color=TEXT,r=4):
        self.parts.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{color}"/>')
    def port(self,x,y,label,color=TEXT,side='right'):
        self.dot(x,y,color,5);self.text(x+14 if side=='left' else x-14,y+6,label,17,color,anchor='start' if side=='left' else 'end',mono=True)
    def heading(self,title,sub):
        self.text(45,60,title,32,weight=700);self.text(45,96,sub,18,MUTED)
    def save(self,name):
        write_generated(ASSETS/name,'\n'.join(self.parts+['</svg>'])+'\n')

def badge(name,label,value,color,icon):
    left=42+len(label)*7;right=max(50,20+len(value)*7);w=left+right
    s=SVG(w,30,label+' '+value,label+': '+value+'. Metadata project.');s.rect(0,0,w,30,PANEL,LINE,6);s.rect(left,0,right,30,color,color,5)
    if icon=='chip':
        s.rect(10,8,14,14,'none',TEXT,2)
        for z in (12,17,22):s.wire([(z,5),(z,8)],TEXT,1);s.wire([(z,22),(z,25)],TEXT,1)
    elif icon=='display':s.rect(8,7,19,15,'none',TEXT,2);s.wire([(12,25),(24,25)],TEXT,1)
    elif icon=='clock':
        s.parts.append(f'<circle cx="18" cy="15" r="9" fill="none" stroke="{TEXT}" stroke-width="1.5"/>');s.wire([(18,9),(18,15),(23,18)],TEXT,1.5)
    elif icon=='code':s.text(7,21,'{ }',16,TEXT,mono=True)
    elif icon=='check':s.wire([(9,15),(15,21),(26,9)],TEXT,2)
    else:s.wire([(9,19),(15,11),(21,19),(27,11)],TEXT,2)
    s.text(35,20,label,12,TEXT,600);s.text(left+right/2,20,value,12,BG,700,anchor='middle');s.save('badges/'+name+'.svg')

badge('firmware','Firmware',version,BLUE,'chip')
badge('radiolib','RadioLib',libs['jgromes/RadioLib'],PURPLE,'wave')
badge('modbusmaster','ModbusMaster','2.0.1 + fort.1',GREEN,'wave')
badge('license','License','GPL-3.0-only',GREEN,'check')
badge('platformio','pioarduino','55.03.311',AMBER,'wave')
badge('arduino','Arduino ESP32','3.3.11',GREEN,'chip')
badge('board','Heltec','V3.4',PURPLE,'chip')
badge('freertos','FreeRTOS','2 cores',GREEN,'wave')
for name,key,label,icon,c in [
    ('ssd1306','adafruit/Adafruit SSD1306','SSD1306','display',BLUE),
    ('gfx','adafruit/Adafruit GFX Library','Adafruit GFX','display',GREEN),
    ('busio','adafruit/Adafruit BusIO','Adafruit BusIO','wave',AMBER),
    ('rtclib','adafruit/RTClib','RTClib','clock',PURPLE),
    ('arduinojson','bblanchon/ArduinoJson','ArduinoJson','code',BLUE)]:badge(name,label,libs[key],c,icon)

board_pins=(ROOT/'firmware/lib/FortMeter/src/HeltecBoardPins.h').read_text(encoding='utf-8')
pins={k:int(v) for k,v in re.findall(r'(PIN_[A-Z0-9_]+)\s*=\s*(\d+)',board_pins)}
def gpio(signal):
    return f"GPIO{pins['PIN_'+signal]}"

# JP3 pin numbers from the Heltec V3.2 reference schematic.
header_positions={5:16,6:17,7:18,40:9,41:8,42:7}
def jp3(signal):
    return f"{gpio(signal)} (JP3.{header_positions[pins['PIN_'+signal]]})"

# Logical board wiring. Perfboard positions are documented separately.
s=SVG(1740,970,'Heltec V3.4 to the RTC, passive buzzer and power meter')
s.heading('Heltec V3.4 · Rev.5 perfboard',
          f"UART1 uses {gpio('TX')} and {gpio('RX')}. {gpio('RS485_DE')} drives tied DE and /RE. The external modules share 3V3 and GND.")
s.text(45,123,f"JP3 reference: TX {jp3('TX')}, RX {jp3('RX')}, DIR {jp3('RS485_DE')}, "
              f"SDA {jp3('SDA')}, SCL {jp3('SCL')}, PWM {jp3('BUZZER')}.",16,MUTED)
s.rect(585,145,470,680,'#e5f1ef',BLUE)
s.text(820,192,'Heltec WiFi LoRa 32 V3.4',27,weight=700,anchor='middle')
s.text(820,223,'Onboard OLED, SX1262, USER and status LED',17,MUTED,anchor='middle')
s.text(820,260,'Power via USB-C or isolated 5 V DC',17,MUTED,anchor='middle')
for x,y,w,h,title in [(65,290,375,246,'DS3231 RTC · 0x68'),(65,595,375,218,'Passive buzzer module'),
                      (1190,290,240,375,'RS485 · 3V3'),(1510,290,185,375,'FORT')]:
    s.rect(x,y,w,h);s.text(x+24,y+40,title,23,weight=700)
for y,board,module,c in [(370,'3V3','VCC',RED),(410,'GND','GND',GRAY),(450,gpio('SDA')+' / SDA','SDA',BLUE),
                         (490,gpio('SCL')+' / SCL','SCL',GREEN),(676,'3V3','VCC',RED),
                         (724,gpio('BUZZER')+' / PWM','I/O',AMBER),(772,'GND','GND',GRAY)]:
    s.port(440,y,module,c);s.port(585,y,board,c,'left');s.wire([(440,y),(585,y)],c)
for y,board,module,c in [(370,'3V3','VCC',RED),(410,'GND','GND',GRAY),
                         (450,gpio('RX')+' / RX','RO → RX',BLUE),(490,gpio('TX')+' / TX','DI ← TX',GREEN)]:
    s.port(1055,y,board,c);s.port(1190,y,module,c,'left');s.wire([(1055,y),(1190,y)],c)
s.port(1055,557,gpio('RS485_DE')+' / DIR',PURPLE)
s.port(1190,545,'DE',PURPLE,'left');s.port(1190,590,'/RE',PURPLE,'left')
s.wire([(1055,557),(1115,557),(1115,545),(1190,545)],PURPLE)
s.wire([(1115,557),(1115,590),(1190,590)],PURPLE);s.dot(1115,557,PURPLE)
for y,source,meter,c in [(440,'A','58 / A',AMBER),(495,'B','59 / B',GREEN)]:
    s.port(1430,y,source,c);s.port(1510,y,meter,c,'left');s.wire([(1430,y),(1510,y)],c)
s.text(1190,705,'Manual: terminal 58 = A, terminal 59 = B.',16,AMBER)
s.text(1190,736,'70 / COM is a switch input common, not RS485 ground.',15,MUTED)
s.rect(65,865,1630,70)
s.text(90,900,'Repeated 3V3 and GND labels denote shared nets. Port positions are logical. Match the physical module labels to the Rev.5 pad table.',17,MUTED)
s.save('wiring-overview.svg')
# Same local electronics, alternate meter port from ADL400 V1.3 PDF page 9.
fort_parts=s.parts
s.parts=[part.replace('power meter','Acrel ADL400').replace('Fort schematic','Acrel ADL400 schematic').replace('>FORT<','>ACREL<').replace('>Power meter<','>ADL400 V1.3<').replace('58 / A','21 / A1').replace('59 / B','22 / B1').replace('Manual: terminal 58 = A, terminal 59 = B.','ADL400: terminal 21 = A1, terminal 22 = B1.').replace('70 / COM is a switch input common, not RS485 ground.','17 / 18 are pulse outputs. Do not connect them as RS485.') for part in fort_parts]
s.save('wiring-acrel-adl400.svg')
s.parts=[part.replace('power meter','Habuer').replace('Fort schematic','Habuer schematic').replace('>FORT<','>HABUER<').replace('>Power meter<','>Field reference<').replace('58 / A','A label').replace('59 / B','B label').replace('Manual: terminal 58 = A, terminal 59 = B.','Habuer: use the A and B labels on the installed meter.').replace('70 / COM is a switch input common, not RS485 ground.','Numeric terminal assignments were not supplied for this model.') for part in fort_parts]
s.save('wiring-habuer.svg')
s.parts=fort_parts


# Optional automatic-direction module.
s=SVG(1400,620,'Automatic-direction module alternative',f"Logical nets. Connect module TXD to {gpio('RX')} and RXD to {gpio('TX')}. Leave {gpio('RS485_DE')} unconnected.")
s.heading('Alternative module · automatic direction','Use only after selecting automatic direction in Meter setup. The confirmed installation uses the manual diagram.')
s.rect(45,160,340,320);s.text(70,200,'Heltec V3.4',25,weight=700)
s.rect(610,160,330,320);s.text(635,200,'4-pin TTL module',25,weight=700)
s.rect(1110,160,245,320);s.text(1135,200,'FORT meter',25,weight=700)
for y,left,right,color in [(250,'3V3','VCC',RED),(300,'GND','GND',GRAY),(350,gpio('RX')+' / RX','TXD → ESP RX',BLUE),(400,gpio('TX')+' / TX','RXD ← ESP TX',GREEN)]:
    s.port(385,y,left,color);s.port(610,y,right,color,'left');s.wire([(385,y),(610,y)],color)
for y,lab,target,color in [(290,'A+','58 / A',AMBER),(365,'B−','59 / B',GREEN)]:
    s.port(940,y,lab,color);s.port(1110,y,target,color,'left');s.wire([(940,y),(1110,y)],color)
s.text(70,450,gpio('RS485_DE')+': unconnected',18,PURPLE,600)
s.text(45,530,'Arrows show signal direction. Positions are logical ports. Follow the printed GPIO and module labels.',18,MUTED)
s.text(45,565,'Fort 70 / COM belongs to switch inputs. Do not connect it as RS485 ground.',18,MUTED)
s.save('rs485-auto.svg')

# Production diagnostics ownership and data isolation.
s=SVG(1400,760,'Main firmware diagnostic ownership','Logical RTOS ownership. Core1 alone drives UART and persistence. Tests never enter production energy records.')
s.heading('Diagnostics · one UART owner','Phone dashboard + USB console · same strict transport as production polling · bounded RAM')
for x,title,sub in [(45,'CORE 0','HTTP / UI / OLED / LoRa'),(535,'RTOS MAILBOXES','Commands and copied snapshots'),(1010,'CORE 1','UART / tracker / persistence')]:
    s.rect(x,160,345,160);s.text(x+22,200,title,23,weight=700);s.text(x+22,237,sub,16,MUTED)
s.wire([(390,220),(535,220)],BLUE);s.text(462,205,'16 lines',15,BLUE,anchor='middle')
s.wire([(880,220),(1010,220)],GREEN);s.text(945,205,'FC03 only',15,GREEN,anchor='middle')
s.rect(45,390,600,205);s.text(70,430,'OBSERVED EVIDENCE',21,weight=700)
for y,line in [(466,'32 timestamped UART events. Gaps stay explicit'),(501,'8 KiB diagnostic log. Export from the phone'),(536,'Core samples / heap / stack high-water')]:s.text(70,y,line,17,MUTED)
s.rect(745,390,610,205);s.text(770,430,'MAINTENANCE BOUNDARY',21,weight=700)
for y,line in [(466,'Interrupt active interval. Preserve completed records'),(501,'RAM-only test settings. No trial values in Tracker'),(536,'Resume restores board pins + saved production UART')]:s.text(770,y,line,17,MUTED)
s.wire([(1182,320),(1182,365),(1045,365),(1045,390)],GREEN)
s.wire([(535,280),(462,280),(462,365),(345,365),(345,390)],BLUE)
s.rect(45,645,1310,70);s.text(70,675,'UART-buffer timestamps are observations. Packet trails are schematic. No presence or power-good sensor exists.',16,MUTED)
s.save('diagnostic-flow.svg')

s=SVG(1400,650,'Tasks, queues and peripheral ownership')
s.heading('Task ownership and data flow','Commands and snapshots are copied through queues. I2C and filesystem operations use mutexes.')
for x,title,lines in [(55,'CORE 0 / UI · PRIORITY 1',['HTTP + browser API','USER / 35 ms debounce','OLED / passive buzzer PWM','Wi-Fi, SNTP and system clock']),(835,'CORE 1 / ACQUISITION · PRIORITY 2',['ModbusMaster / direction / scan','DS3231 / NTP + CT/PT + kWh','10 raw kWh checkpoints / WIB','CRC records / NVS + LittleFS'])]:
    s.rect(x,160,510,300);s.text(x+25,204,title,22,BLUE,700)
    for i,line in enumerate(lines):s.text(x+25,260+i*43,line,20)
s.wire([(565,250),(835,250)],PURPLE,4);s.text(700,228,'Command →',18,PURPLE,anchor='middle');s.text(700,277,'queue: 6 values',15,MUTED,anchor='middle')
s.wire([(835,380),(565,380)],GREEN,4);s.text(700,355,'← Snapshot',18,GREEN,anchor='middle');s.text(700,407,'queue: 1 value',15,MUTED,anchor='middle')
s.rect(55,500,1290,100);s.text(85,539,'2 s acquisition target  ·  2.5 s browser refresh  ·  8 s watchdog',21,weight=600)
s.text(85,575,'Yield while waiting: idle and system tasks must run. Target periods are not hard real-time deadlines.',18,MUTED)
s.save('architecture.svg')

s=SVG(1400,650,'OLED screen and button reference')
s.heading('OLED 128 × 64 · five pages + boot','Representative firmware screens, not hardware photographs. All sample values are simulated.')
screens=[('BOOT',['MIDEA ENGINEERING','ENERGY','[============      ]']),('MAIN',['MIDEA | ENERGY','128432.73','kWh | Fort','08:42:16 WIB       OK','IP 192.168.4.1']),('MORNING',['MORNING CAPTURES','2026-10-28 07:00','128400.000','07:00:01 saved']),('EVENING',['EVENING CAPTURES','2026-10-28 18:00','128480.000','18:00:01 saved']),('CONNECTIONS',['WI-FI / LORA','STA --','AP 192.168.4.1','LoRa OFF','Setup via dashboard']),('DIAGNOSTICS',['DIAGNOSTICS','CRC:0 T/O:2','Time:NTP FS:OK','ID:1 9600N','ALARM ENABLED'])]
for i,(title,lines) in enumerate(screens):
    x=45+i%3*450;y=145+i//3*230;s.rect(x,y,410,205);s.text(x+20,y+30,title,14,BLUE,700);s.rect(x+20,y+45,370,140,'#030b13',LINE,7)
    for j,line in enumerate(lines):s.text(x+35,y+70+j*23,line,16,color='#e2f4f0',mono=True)
s.text(45,634,'USER tap: next page  ·  Hold on capture page: next point  ·  Hold elsewhere: alarm mute',18,MUTED)
s.save('oled-pages.svg')

rows=[('P01','3V3','ESP32.3V3','rail.3V3'),('P02','GND','ESP32.GND','rail.GND'),
      ('P03','5V','EXTERNAL.5V','ESP32.5V'),('P04','GND','EXTERNAL.GND','rail.GND')]
for part in ['DS3231','RS485','BUZZER']:
    rows.extend([(part+'-P','3V3','rail.3V3',part+'.VCC'),(part+'-G','GND','rail.GND',part+'.GND')])
for sig in ['SDA','SCL']:
    rows.append(('RTC-'+sig,sig,'ESP32.GPIO'+str(pins['PIN_'+sig]),'DS3231.'+sig))
for label,sig in [('SDA','SDA'),('SCL','SCL'),('RESET','RST')]:
    rows.append(('OLED-'+label,label,'ESP32.GPIO'+str(pins['PIN_OLED_'+label]),'ONBOARD_OLED.'+sig))
rows.extend([
    ('R01','UART_RX','RS485.RO','ESP32.GPIO'+str(pins['PIN_RX'])),
    ('R02','UART_TX','ESP32.GPIO'+str(pins['PIN_TX']),'RS485.DI'),
    ('R03','RS485_DIR','ESP32.GPIO'+str(pins['PIN_RS485_DE']),'RS485.DE'),
    ('R04','RS485_DIR','ESP32.GPIO'+str(pins['PIN_RS485_DE']),'RS485./RE'),
    ('R05','RS485_A','RS485.A','FORT.58/A'),('R06','RS485_B','RS485.B','FORT.59/B'),
    ('BZ01','BUZZER_PWM','ESP32.GPIO'+str(pins['PIN_BUZZER']),'BUZZER.I/O'),
    ('U01','USER','ESP32.GPIO'+str(pins['PIN_USER']),'ONBOARD_USER.switch'),
    ('D01','LED','ESP32.GPIO'+str(pins['PIN_LED']),'ONBOARD_LED.anode'),
    ('V01','VEXT_CTRL','ESP32.GPIO'+str(pins['PIN_VEXT']),'ONBOARD_VEXT.control'),
])
stream=io.StringIO(newline='');writer=csv.writer(stream,lineterminator='\n');writer.writerow(['wire','net','from','to']);writer.writerows(rows)
write_generated(ROOT/'docs/wiring-netlist.csv',stream.getvalue())
write_generated(ROOT/'docs/wiring-acrel-adl400.csv',stream.getvalue().replace('FORT.58/A','ACREL.21/A1').replace('FORT.59/B','ACREL.22/B1'))
write_generated(ROOT/'docs/wiring-habuer.csv',stream.getvalue().replace('FORT.58/A','HABUER.A_label').replace('FORT.59/B','HABUER.B_label'))



s=SVG(1400,740,'UART1 RTU frame and transceiver direction',f"Timing is schematic. Hardware UART generates serial bits. {gpio('RS485_DE')} controls direction.")
s.heading('ModbusMaster transaction · manual direction',f"{gpio('RS485_DE')} drives DE and /RE. The UART generates serial bits and CRC is checked in software.")
labels=[('ID','01'),('FUNCTION','03'),('ADDR HI','00'),('ADDR LO','82'),('COUNT HI','00'),('COUNT LO','02'),('CRC LO','CRC[7:0]'),('CRC HI','CRC[15:8]')]
for i,(a,b) in enumerate(labels):
 x=45+i*164;s.rect(x,135,153,86);s.text(x+14,163,a,12,MUTED,600);s.text(x+14,199,b,22,BLUE,600,mono=True)
s.text(45,254,'Energy read request: 0x0082, two words. CRC covers the first six bytes. Low CRC byte is sent first.',18,MUTED)
s.text(45,327,gpio('RS485_DE'),18,PURPLE,600);s.text(45,353,'DE + /RE',15,MUTED)
s.wire([(190,355),(440,355),(440,305),(690,305),(690,355),(1345,355)],PURPLE,3)
s.text(275,389,'RX / idle',15,MUTED);s.text(508,289,'TX enabled',15,PURPLE);s.text(900,389,'RX enabled',15,MUTED)
s.text(45,447,'UART1',18,BLUE,600)
s.rect(440,416,250,54,'#e5f1ef',BLUE,5);s.text(565,449,'8 request bytes',18,BLUE,600,anchor='middle')
s.rect(825,416,445,54,'#eef6f2',GREEN,5);s.text(1047,449,'Response: ID / 03 / count / data / CRC',16,GREEN,anchor='middle')
for x,top,bottom in [(440,gpio('RS485_DE')+' HIGH','wait 100 µs before TX'),(690,'UART.flush()','LOW, then wait 100 µs')]:
 s.wire([(x,490),(x,515)],GRAY,1);s.text(x,542,top,16,anchor='middle');s.text(x,568,bottom,14,MUTED,anchor='middle')
s.rect(45,614,1300,88);s.text(70,645,'ModbusMaster reads the expected response length within 2000 ms. Complete replies do not wait for a software gap.',18)
s.text(70,678,'UART and I2C use hardware peripherals. GPIO direction switching and software CRC are not serial bit banging.',17,MUTED)
s.save('rtu-timing.svg')

s=SVG(1400,650,'Firmware startup sequence','After the ESP32-S3 ROM and bootloader transfer control to Arduino setup().')
s.heading('Startup sequence','After ROM / bootloader → setup() → core-0 UI loop + core-1 acquisition task')
steps=[('00','First OLED frame',['DE LOW + button pull-ups','I2C init + 180° rotation','Midea bitmap held 3 s']),('01','RTOS + loading',['Queues, I2C / FS mutexes','Boot artwork and loading screen','Configure buzzer PWM']),('02','LittleFS mount',['begin(false): no auto-format','Hold OK 5 s if mount failed','Manual format erases CSV']),('03','AP + HTTP + watchdog',['AP first, then saved Wi-Fi mode','Per-boot POST token','Start 8 s watchdog']),('04','Core 1 acquisition',['Load checked NVS records','Start UART1','Clock / ratio / energy / scan']),('05','Core 0 UI loop',['HTTP + queued commands','Buttons / OLED / startup tones','Publish/read copied state'])]
for i,(num,title,lines) in enumerate(steps):
 x=45+(i%3)*450;y=145+(i//3)*235;s.rect(x,y,410,205);s.text(x+22,y+34,num,15,BLUE,700);s.text(x+64,y+34,title,19,weight=600)
 for j,line in enumerate(lines):s.text(x+22,y+83+j*33,line,17,MUTED)
s.text(45,633,'No wait for a USB Serial host. Missing meter/RTC/OLED/storage is reported. Startup does not wait indefinitely.',18,MUTED)
s.save('boot-flow.svg')

s=SVG(1400,850,'Wi-Fi modes and recovery','AP and client share one radio. Core 1 persists settings and core 0 applies driver changes without blocking UART acquisition.')
s.heading('One local application · three Wi-Fi modes','The same dashboard, diagnostics and API are served through every active interface.')
for x,title,lines in [(45,'ACCESS POINT',['Unique AP: factory MAC suffix','Default: 192.168.4.1','Direct phone connection','Saved client credentials retained']), (495,'CLIENT + AP RECOVERY',['Join the configured 2.4 GHz SSID','DHCP address shown on OLED','AP stays on during connection','AP closes 15 s after DHCP succeeds']), (945,'ACCESS POINT + CLIENT',['Both interfaces remain available','One radio follows the router channel','AP subnet avoids LAN overlap','No internet service is required'])]:
 s.rect(x,140,410,245);s.text(x+22,180,title,21,BLUE,700)
 for i,line in enumerate(lines):s.text(x+22,225+i*38,line,17,MUTED)
s.rect(45,430,590,170);s.text(70,471,'CORE 1 / PREFERENCES',22,BLUE,700)
s.text(70,512,'Validate mode, SSID and key, then save the versioned CRC record.',16,MUTED)
s.text(70,552,'Failed save retains the active connection and reports an error.',16,MUTED)
s.wire([(635,515),(765,515)],PURPLE,4);s.text(700,495,'1-slot queue',15,PURPLE,anchor='middle')
s.rect(765,430,590,170);s.text(790,471,'CORE 0 / WI-FI DRIVER',22,BLUE,700)
s.text(790,512,'Apply after 8 s, then sample link state every 250 ms.',17,MUTED)
s.text(790,552,'UART acquisition continues independently on core 1.',17,MUTED)
s.rect(45,645,1310,155);s.text(70,687,'CLIENT FAILURE / RECOVERY',22,AMBER,700)
s.text(70,728,'Keep the AP while joining. Restore it after a lost link. Request another client attempt every 30 s.',19,MUTED)
s.text(70,767,'Read the current AP and client IP from the web panel or OLED after a transition.',19,MUTED)
s.save('network-modes.svg')

s=SVG(1400,860,'OLED network controls','Representative screens for the three physical buttons. Password is masked. No hardware acceptance is implied.')
s.heading('Network options on the OLED','PREV / NEXT selects or edits. OK confirms. Hold OK opens tools or returns to the menu.')
frames=[('OPTIONS',['NETWORK OPTIONS','> Wi-Fi mode','  Scan / select SSID','  AP IPv4 address','Hold OK: tools/back']),('MODE',['NETWORK OPTIONS','  AP only','> Client + AP recovery','  AP + client','Hold OK: tools/back']),('SSID SCAN',['NETWORK OPTIONS','1/8  -48 dBm','Plant WiFi','Secured: key needed','Hold OK: tools/back']),('PASSWORD',['NETWORK OPTIONS','Key: 12/63 characters','************','Choose: [a]','OK:add Hold:tools']),('PASSWORD TOOLS',['NETWORK OPTIONS','Save and connect','PREV/NEXT to choose','OK to confirm','Hold OK: tools/back']),('AP ADDRESS',['NETWORK OPTIONS','192.168.8.1','Edit octet 3 / 4','OK:next Hold:save','Hold OK: tools/back'])]
for i,(title,lines) in enumerate(frames):
 x=45+i%3*450;y=150+i//3*265;s.rect(x,y,410,225);s.text(x+20,y+30,title,14,BLUE,700);s.rect(x+20,y+48,370,155,'#08162e',LINE,9)
 for j,line in enumerate(lines):s.text(x+34,y+76+j*25,line,16,color='#d9e8ff',mono=True)
s.text(45,744,'Hold PREV / NEXT for faster character or IP editing. Save uses the same core 1 NVS queue as the web.',18,MUTED)
s.text(45,785,'Changing mode or AP IP applies after 8 s. The client link and actual AP address remain visible on the Network page.',17,MUTED)
s.save('oled-network.svg')

import json
animation=json.loads((ROOT/'firmware/assets/oled/idle.json').read_text(encoding='utf-8'));packets=(ROOT/'firmware/assets/oled/idle.rle').read_bytes()
s=SVG(1400,500,'OLED idle animation samples','Exact logical frames from the supplied artwork. Representative screen illustrations, not hardware photographs.')
s.heading('Idle animation · 772 frames / 128 × 64','The first physical button press wakes the monitoring page and is consumed before it can run a control action.')
for position,index in enumerate([0,250,500]):
 source=packets[animation['offsets'][index]:animation['offsets'][index+1]];raw=bytearray();at=0
 while at<len(source):
  token=source[at];at+=1
  if token<128:n=token+1;raw.extend(source[at:at+n]);at+=n
  else:raw.extend([source[at]]*(token-127));at+=1
 x=45+position*450;s.rect(x,145,410,245);s.text(x+22,180,'FRAME '+str(index),15,BLUE,700);s.rect(x+28,200,352,176,'#000000',LINE,8)
 path=[]
 for y in range(64):
  start=None
  for pixel in range(129):
   white=pixel<128 and raw[y*16+pixel//8]&(128>>(pixel%8))
   if white and start is None:start=pixel
   if not white and start is not None:
    length=pixel-start;path.append(f'M{start},{y}h{length}v1h-{length}z');start=None
 s.parts.append(f'<g transform="translate({x+31},202) scale(2.7)"><path d="{" ".join(path)}" fill="#ffffff"/></g>')
s.text(45,443,'Default idle: 60 s. Web setting: 10–3600 s, or disabled. Playback targets 42 ms and skips late frames.',18,MUTED)
s.save('oled-screensaver.svg')



# Exact logical pixels from the user-supplied LSB-first XBM, before mount rotation.
boot_source=(ROOT/'firmware/assets/oled/boot-logo.xbm').read_text(encoding='utf-8')
boot_bytes=bytes(int(value,16) for value in re.findall(r'0x([0-9a-fA-F]{2})',boot_source))
s=SVG(768,470,'Boot stage 0 artwork','Representative logical 128x64 rendering of the supplied bitmap. Actual display follows OLED_ROTATE_180. Not a hardware photograph.')
s.text(32,36,'Boot stage 0 · 3 seconds',24,weight=700)
s.rect(0,58,768,384,'#05080d','#05080d',0)
for y in range(64):
 for x in range(128):
  sx,sy=x-4,y+17
  if 0<=sx<120 and 0<=sy<90 and boot_bytes[sy*15+sx//8]&(1<<(sx%8)):
   s.parts.append(f'<rect x="{x*6}" y="{58+y*6}" width="6" height="6" fill="#e9f4ff"/>')
s.text(32,464,'Representative logical pixels · followed by the existing loading screen',14,MUTED)
s.save('oled-boot.svg')

# Primary cumulative-reading schedule. Values are representative, not a hardware test.
s=SVG(1400,650,'Daily cumulative kWh checkpoints','Configured WIB checkpoint schedule. Cumulative values are saved locally by the ESP32. Representative layout, not hardware evidence.')
s.heading('Daily kWh checkpoints · WIB','Store the cumulative meter reading at each point, then collect it later through local Wi-Fi.')
for y,title,times in [(170,'MORNING',['06:00','06:30','07:00','07:30','08:00']),(365,'EVENING',['17:00','17:30','18:00','18:30','19:00'])]:
    s.text(60,y,title,19,BLUE,700)
    s.wire([(95,y+66),(1305,y+66)],LINE,3)
    for i,label in enumerate(times):
        x=95+i*302.5;s.dot(x,y+66,BLUE,7);s.text(x,y+35,label,24,TEXT,600,anchor='middle');s.text(x,y+111,'saved kWh',17,MUTED,anchor='middle')
s.rect(45,555,1310,62);s.text(70,594,'DS3231 clock  →  validated FC03 read  →  NVS + LittleFS  →  phone / OLED / checkpoint CSV',19,BLUE,600)
s.save('checkpoint-schedule.svg')

# Bounded discovery and saved-device architecture, with no claim of automatic identity.
s=SVG(1400,650,'Meter discovery and saved-device architecture','Software data flow. Communication evidence is distinct from operator identity and production-profile acceptance.')
s.heading('Meter discovery · FC03 observations and named records','Core 1 owns UART, evidence and NVS. Core 0 serves queue copies through the local website.')
for x,title,lines in [(40,'Editable probe plan',['HEX PDU offsets','1–3 words · up to 8 queries']),(375,'Serial sweep',['Saved format or matrix','IDs · baud · parity · stops']),(710,'Strict transport',['ModbusMaster + CRC','No writes or echo stripping']),(1045,'Observed evidence',['Two matching replies','Raw frames · errors · timing'])]:
    s.rect(x,160,300,145);s.text(x+20,199,title,23,weight=700)
    for i,line in enumerate(lines):s.text(x+20,239+i*27,line,16,MUTED)
for x in (340,675,1010):s.wire([(x,230),(x+35,230)],BLUE,3)
for x,title,lines in [(40,'Operator declaration',['Name and model supplied by operator','Supported map + LCD verification']),(500,'Flash registry / core 1',['4 entries · alternating CRC banks','Reserve IDs before writing a new bank']),(960,'Production reader',['Explicit verified profile selection','Checkpoint source ID · schema 3'])]:
    s.rect(x,420,400,145);s.text(x+20,460,title,23,weight=700)
    for i,line in enumerate(lines):s.text(x+20,500+i*27,line,16,MUTED)
s.wire([(1195,305),(1195,355),(240,355),(240,420)],BLUE,3)
s.wire([(440,492),(500,492)],BLUE,3);s.wire([(900,492),(960,492)],BLUE,3)
s.text(45,622,'A valid reply confirms communication. Register meaning and manufacturer remain separate verification steps.',19,BLUE,600)
s.save('meter-discovery.svg')


s=SVG(1400,720,'WPA2-Enterprise trust and task ownership','Implementation diagram for PEAP with EAP-MSCHAPv2. Radio and RADIUS acceptance require authorized hardware tests.')
s.heading('WPA2-Enterprise · trust before credentials','Core 0 owns Wi-Fi/EAP. Core 1 persists configuration and continues RS485 acquisition.')
for x,title,lines in [(40,'Network login',['Public bundle, private CA or leaf pin','Username + password','Valid UTC from RTC or fresh NTP']),(510,'ESP32-S3 station',['Certificate and time check','PEAP tunnel / EAP-MSCHAPv2','Exact leaf match when pinned']),(980,'Corporate access point',['2.4 GHz + WPA2-Enterprise','802.1X exchange to RADIUS','DHCP after authentication'])]:
 s.rect(x,155,380,175);s.text(x+20,192,title,23,weight=700)
 for i,line in enumerate(lines):s.text(x+20,230+i*29,line,17,MUTED)
s.wire([(420,245),(510,245)]);s.wire([(890,245),(980,245)])
s.rect(980,420,380,160);s.text(1000,455,'RADIUS / identity service',23,weight=700);s.text(1000,495,'Certificate + account + device policy',17,MUTED);s.text(1000,530,'Network access is not guaranteed',17,MUTED)
s.wire([(1170,330),(1170,420)])
s.rect(40,420,850,160);s.text(60,455,'Independent local operation',23,weight=700);s.text(60,495,'Core 1: UART, Modbus validation, checkpoints and verified trust records',18,MUTED);s.text(60,530,'Recovery AP remains available during authentication failure',18,MUTED)
s.text(45,665,'Scan security labels do not identify the EAP method. Credentials are provisioned through the protected device AP.',18,BLUE)
s.save('enterprise-wifi.svg')

# Onboard connections from the Heltec V3.2 schematic.
radio_pins={k:int(v) for k,v in re.findall(r'LORA_([A-Z0-9_]+)\s*=\s*(\d+)\b(?!\.)',board_pins)}
s=SVG(1240,670,'Heltec onboard SX1262 connections')
s.heading('Onboard SX1262 · 915 MHz default','Radio and OLED are routed on the board. Fit a high-band antenna to the LoRa U.FL port.')
s.rect(55,150,325,430);s.text(85,195,'ESP32-S3',25,weight=700)
s.rect(825,150,350,430);s.text(855,195,'Onboard SX1262',25,weight=700)
radio_nets=[]
for index,(signal,pin) in enumerate(radio_pins.items()):
    y=240+index*47
    s.port(380,y,f'GPIO{pin}',BLUE);s.wire([(380,y),(825,y)],BLUE)
    s.port(825,y,signal,BLUE,'left')
    radio_nets.append((f'ESP32.GPIO{pin}',f'SX1262.{signal}'))
s.text(55,624,'DIO2 controls the RF switch. DIO3 powers the 1.8 V TCXO.',18,MUTED)
s.save('wiring-lora.svg')
radio_nets.extend([('SX1262.DIO2','RF_SWITCH.control'),('SX1262.DIO3','TCXO.1V8'),
                   ('SX1262.RF','LORA_UFL.antenna')])
radio_csv=io.StringIO();writer=csv.writer(radio_csv,lineterminator='\n')
writer.writerow(['from','to']);writer.writerows(radio_nets)
write_generated(ROOT/'docs/wiring-lora.csv',radio_csv.getvalue())
s=SVG(1400,690,'Half-duplex node and future gateway protocol','Protocol diagram. The separate ESP32-C3 gateway is not implemented or hardware-tested by this firmware.')
s.heading('Energy Station v1 · each node addresses one gateway','Raw LoRa with addressed HMAC-SHA256 frames. Several nodes can share a receiver and its radio time.')
s.rect(70,155,450,390);s.text(100,200,'ESP32-S3 meter node',26,weight=700);s.text(100,245,'UART → verified meter sample',20);s.text(100,290,'Core 1 → NVS + checkpoint files',20);s.text(100,335,'Core 0 → SX1262 link task',20);s.text(100,380,'Node ID + gateway ID + network ID',18,MUTED);s.text(100,425,'Local log survives a gateway outage',18,MUTED)
s.rect(890,155,440,390);s.text(920,200,'Future ESP32-C3 gateway',26,weight=700);s.text(920,245,'Same RF parameters and pairing key',18);s.text(920,290,'Authenticate → ACK / read-only poll',18);s.text(920,335,'Reassemble + CRC-check checkpoints',18);s.text(920,380,'Deduplicate before database storage',18,MUTED);s.text(920,425,'Separate firmware development',18,MUTED)
s.wire([(520,260),(890,260)],BLUE);s.text(705,240,'HELLO / sample / fragment →',17,BLUE,anchor='middle');s.wire([(890,365),(520,365)],GREEN);s.text(705,345,'← ACK / live or archive poll',17,GREEN,anchor='middle');s.text(70,605,'Retry retains the exact sequence and bytes. Only a matching authenticated ACK confirms the transmission.',19,MUTED);s.text(70,638,'Checkpoint transfer never deletes the local record. Missing readings remain missing across a restart.',19,MUTED)
s.save('lora-link.svg')
s=SVG(1600,900,'PTMP star with three meter stations and one office gateway','Logical topology for the S3 node contract and a separately developed C3 receiver. Not RF hardware acceptance evidence.')
s.heading('PTMP star · one shared receiver, separate station identities','Network 1 and gateway 1 are shared. Each panel has its own node address and pairing key.')
for y,node,meter in [(170,2,'Fort'),(370,3,'Acrel'),(570,4,'Habuer')]:
 s.rect(40,y,360,145);s.text(65,y+37,f'Panel station · node {node}',24,weight=700);s.text(65,y+78,f'{meter} → RS485 → ESP32-S3',18,MUTED);s.text(65,y+114,f'SX1262 · independent key K{node}',18,BLUE)
 s.wire([(400,y+72),(525,y+72)],BLUE,3)
s.wire([(525,242),(525,642)],BLUE,4);s.wire([(525,442),(650,442)],BLUE,4)
s.rect(650,310,420,270);s.text(675,352,'Office gateway · C3 + SX1262',23,weight=700);s.text(675,398,'Gateway ID 1 · Network ID 1',20,BLUE);s.text(675,444,'Per-node key / session / ACK routing',18,MUTED);s.text(675,485,'One radio owner and shared TX budget',18,MUTED);s.text(675,530,'Verified outbox + backend worker',18,MUTED)
s.wire([(1070,442),(1150,442)],GREEN,3)
s.rect(1150,310,410,270);s.text(1175,352,'Office Wi-Fi and backend',24,weight=700);s.text(1175,400,'Configured SSID + authentication',18,MUTED);s.text(1175,445,'HTTPS delivery with idempotent records',17,MUTED);s.text(1175,490,'Backend outage → retain local outbox',17,MUTED);s.text(1175,535,'Gateway firmware developed separately',17,BLUE)
s.rect(40,760,1520,95);s.text(65,797,'A node ID identifies a station, while its Modbus address identifies the meter on that station’s own cable.',20,MUTED);s.text(65,830,'All radios use the same carrier / PHY. One SX1262 cannot receive another node while it transmits.',20,BLUE)
s.save('lora-ptmp.svg')
s=SVG(1400,720,'Checkpoint persistence and restart recovery','Software recovery flow. Hardware power-cut validation and supply hold-up measurements are still required.')
s.heading('Power interruption · retain valid records','A completed checkpoint is immutable. No last-moment flash write is attempted after power has already failed.')
for x,title,lines in [(45,'Core 1 sample',['Active-clock request/response times','FC03 response + CRC acceptance','Explicit 446-byte schema-3 record']),(505,'Verified persistence',['NVS write + byte-for-byte readback','LittleFS staged write + readback','Validate before backup promotion']),(965,'Restart recovery',['Reject truncated or bad-CRC data','Compare NVS / final / backup / stage','Select valid day / revision / generation'])]:
 s.rect(x,170,390,225);s.text(x+20,215,title,25,weight=700)
 for i,line in enumerate(lines):s.text(x+20,263+i*40,line,17,MUTED)
s.wire([(435,275),(505,275)]);s.wire([(895,275),(965,275)])
s.rect(45,460,1310,165);s.text(75,505,'After restart',25,weight=700);s.text(75,545,'Break continuity, keep completed checkpoints, and mark elapsed capture windows as missed.',20,MUTED);s.text(75,582,'If saved meter configuration is invalid or missing beside old data, require verified settings before production resumes.',18,MUTED)
s.text(45,675,'Unfinished writes can still be lost. CRC detects corruption and does not repair it. Supply stability remains a hardware requirement.',17,BLUE)
s.save('power-recovery.svg')

print(f'Generated {len(list(ASSETS.rglob("*.svg")))} SVG assets for firmware {version}')

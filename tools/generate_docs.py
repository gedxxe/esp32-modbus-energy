"""Generate GitHub-safe local SVGs from the firmware configuration (stdlib only)."""
from pathlib import Path
from html import escape
import re
import csv
import io
import sys

ROOT=Path(__file__).resolve().parent.parent
ASSETS=ROOT/'docs/assets'
BG = '#f4f7fb'
PANEL = '#ffffff'
LINE = '#c6d1df'
TEXT = '#142338'
MUTED = '#46586c'
ACCENT = '#165ca6'
CORE_0 = NETWORK = ACCENT
CORE_1 = STORAGE = '#126655'
RADIO = '#64458e'
WARNING = '#854a13'
BLUE, GREEN, PURPLE, AMBER, RED, GRAY = ACCENT, STORAGE, RADIO, WARNING, WARNING, MUTED
BLUE_WASH = '#eaf3fc'
GREEN_WASH = '#eaf5f0'
OLED_OFF = '#06090e'
OLED_ON = '#ffffff'
SANS = 'Inter, Segoe UI, Roboto, Helvetica, Arial, sans-serif'
MONO = 'Cascadia Mono, Consolas, Liberation Mono, monospace'
version=re.search(r'FIRMWARE_VERSION\[\] = "([^"]+)"',(ROOT/'firmware/include/version.h').read_text(encoding='utf-8')).group(1)
ini=(ROOT/'firmware/platformio.ini').read_text(encoding='utf-8')
libs=dict(re.findall(r'^\s+([^\n]+)@([\d.]+)\s*$',ini,re.M))
def write_generated(path,contents):
    if '--check' in sys.argv:
        if not path.exists() or path.read_text(encoding='utf-8')!=contents:
            raise SystemExit(f'Stale generated asset: {path.relative_to(ROOT)}; run tools/generate_docs.py')
    else:
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(contents.encode('utf-8'))

class SVG:
    def __init__(self,w,h,title,desc='Logical diagram for Midea Energy Station.'):
        self.w=w;self.h=h;self.parts=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" role="img" aria-labelledby="title desc"><title id="title">{escape(title)}</title><desc id="desc">{escape(desc)}</desc>']
        self.rect(.75,.75,w-1.5,h-1.5,BG,LINE,16 if h>40 else 6)
    def rect(self,x,y,w,h,fill=PANEL,stroke=LINE,r=16):
        self.parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}" stroke-width="1.25"/>')
    def text(self,x,y,s,size=18,color=TEXT,weight=400,anchor='start',mono=False):
        label = str(s).replace('—', ' · ').replace('; ', '. ')
        self.parts.append(f'<text x="{x}" y="{y}" fill="{color}" font-family="{MONO if mono else SANS}" font-size="{size}" font-weight="{weight}" text-anchor="{anchor}">{escape(label)}</text>')
    def wire(self,points,color=BLUE,width=1.5,dash=False):
        self.parts.append(f'<polyline points="{" ".join(f"{x},{y}" for x,y in points)}" fill="none" stroke="{color}" stroke-width="{min(width, 1.5)}" stroke-linejoin="round" stroke-linecap="round"'+(' stroke-dasharray="7 6"' if dash else '')+'/>')
    def arrow(self, points, color=BLUE, dash=False):
        self.wire(points, color, dash=dash)
        x, y = points[-1]
        px, py = points[-2]
        length = ((x-px)**2 + (y-py)**2)**.5
        dx, dy = (x-px)/length, (y-py)/length
        self.wire([(round(x-10*dx+4*dy, 2), round(y-10*dy-4*dx, 2)), (x,y),
                   (round(x-10*dx-4*dy, 2), round(y-10*dy+4*dx, 2))], color)
    def dot(self,x,y,color=TEXT,r=4):
        self.parts.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{color}"/>')
    def port(self,x,y,label,color=TEXT,side='right'):
        self.dot(x,y,color,5);self.text(x+14 if side=='left' else x-14,y+6,label,17,color,anchor='start' if side=='left' else 'end',mono=True)
    def heading(self,title,sub):
        self.text(40,56,title,32,weight=700)
        self.text(40,88,sub,18,MUTED)
        self.wire([(40,104),(self.w-40,104)],LINE)
    def save(self,name):
        write_generated(ASSETS/name,'\n'.join(self.parts+['</svg>'])+'\n')

def badge(name,label,value,color,icon):
    left=42+len(label)*7;right=max(50,20+len(value)*7);w=left+right
    s=SVG(w,30,label+' '+value,'Pinned project metadata.');s.rect(left,1,right-1,28,color,color,5)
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
s.rect(585,145,470,680,BLUE_WASH,BLUE)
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
s.text(90,895,'Repeated 3V3 and GND labels denote shared nets. Logical port positions are not a board photograph.',17,MUTED)
s.text(90,920,'Match printed labels to the Rev.5 pad table. The passive buzzer module uses active-low PWM.',17,MUTED)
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
s.text(45,530,'Logical port positions are not a board photograph. Follow the printed GPIO and module labels.',18,MUTED)
s.text(45,565,'Fort 70 / COM belongs to switch inputs. Do not connect it as RS485 ground.',18,MUTED)
s.save('rs485-auto.svg')

# Production diagnostics ownership and data isolation.
s=SVG(1400,760,'Main firmware diagnostic ownership','Logical RTOS ownership. Core1 alone drives UART and persistence. Tests never enter production energy records.')
s.heading('Diagnostics · one UART owner','Phone dashboard + USB console · same strict transport as production polling · bounded RAM')
for x,title,sub in [(45,'CORE 0','HTTP / UI / OLED / LoRa'),(535,'RTOS MAILBOXES','Commands and copied snapshots'),(1010,'CORE 1','UART / tracker / persistence')]:
    s.rect(x,160,345,160);s.text(x+22,200,title,23,weight=700);s.text(x+22,237,sub,16,MUTED)
s.arrow([(390,220),(535,220)],BLUE);s.text(462,205,'16 lines',15,BLUE,anchor='middle')
s.arrow([(880,220),(1010,220)],GREEN);s.text(945,205,'FC03 only',15,GREEN,anchor='middle')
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
s.arrow([(565,250),(835,250)],CORE_0);s.text(700,228,'Command',18,CORE_0,anchor='middle');s.text(700,277,'queue: 6 values',15,MUTED,anchor='middle')
s.arrow([(835,380),(565,380)],CORE_1);s.text(700,355,'Snapshot',18,CORE_1,anchor='middle');s.text(700,407,'queue: 1 value',15,MUTED,anchor='middle')
s.rect(55,500,1290,100);s.text(85,539,'2 s acquisition target  ·  2.5 s browser refresh  ·  8 s watchdog',21,weight=600)
s.text(85,575,'Yield while waiting: idle and system tasks must run. Target periods are not hard real-time deadlines.',18,MUTED)
s.save('architecture.svg')

def oled_frame(s, x, y, label, lines, title=None):
    """Simulate the firmware's logical cursor positions on a 128 × 64 canvas."""
    s.rect(x,y,328,216)
    s.text(x+24,y+34,label,16,ACCENT,700)
    s.rect(x+24,y+48,280,144,OLED_OFF,LINE,8)
    s.parts.append(f'<svg x="{x+36}" y="{y+56}" width="256" height="128" viewBox="0 0 128 64">')
    if title:
        s.text(0,7,title,8,OLED_ON,mono=True)
        s.wire([(0,11),(127,11)],OLED_ON,1)
    for left,top,size,value in lines:
        s.text(left,min(top+7*size,63),value,8*size,OLED_ON,mono=True)
    if not title:
        s.wire([(105,19),(95,33),(106,33),(96,46)],OLED_ON,1)
        s.rect(10,53,108,6,'none',OLED_ON,0)
        s.rect(12,55,70,2,OLED_ON,OLED_ON,0)
    s.parts.append('</svg>')


def station_oled(sta, ap, lora):
    return [(0,16,1,'STA '+sta),(0,24,1,'AP  '+ap),(0,32,1,'LoRa '+lora),
            (0,56,1,'Setup via dashboard')]


s=SVG(1120,624,'OLED screen and button reference')
s.heading('OLED 128 × 64 · five power pages and loading','Representative firmware layouts. Display values and network states are simulated.')
screens=[
    ('Startup loading',None,[(15,7,1,'MIDEA ENGINEERING'),(18,24,2,'ENERGY')]),
    ('Main','MIDEA | ENERGY',[(0,16,2,'128432.73'),(0,32,1,'kWh | Fort'),
        (0,45,1,'08:42:16 WIB'),(98,45,1,'OK'),(0,56,1,'192.168.4.1')]),
    ('Morning','MORNING CAPTURES',[(0,16,1,'2026-10-28 07:00'),(0,29,2,'128400.000'),
        (0,49,1,'07:00:01 saved'),(0,57,1,'Fort')]),
    ('Evening','EVENING CAPTURES',[(0,16,1,'2026-10-28 18:00'),(0,29,2,'128480.000'),
        (0,49,1,'18:00:01 saved'),(0,57,1,'Fort')]),
    ('Connections','WI-FI / LORA',station_oled('--','192.168.4.1','OFF')),
    ('Diagnostics','DIAGNOSTICS',[(0,16,1,'CRC:0 T/O:2'),(0,24,1,'Time:NTP FS:OK'),
        (0,32,1,'ID:1 9600N'),(0,40,1,'ALARM ENABLED'),(0,48,1,'Fort')]),
]
for i,(label,title,lines) in enumerate(screens):
    oled_frame(s,40+i%3*356,120+i//3*232,label,lines,title)
s.text(40,603,'Tap USER to cycle pages. Hold on a capture page for the next point, or elsewhere to toggle alarm mute.',17,MUTED)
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
s.wire([(190,355),(440,355),(440,305),(730,305),(730,355),(1345,355)],PURPLE,3)
s.text(275,389,'RX / idle',15,MUTED);s.text(508,289,'TX enabled',15,PURPLE);s.text(900,389,'RX enabled',15,MUTED)
s.text(45,447,'UART1',18,BLUE,600)
s.rect(500,416,230,54,BLUE_WASH,BLUE,5);s.text(615,449,'8 request bytes',18,BLUE,600,anchor='middle')
s.rect(825,416,445,54,GREEN_WASH,GREEN,5);s.text(1047,449,'Response: ID / 03 / count / data / CRC',16,GREEN,anchor='middle')
for x,top,bottom in [(440,gpio('RS485_DE')+' HIGH','wait 100 µs before TX'),(730,'UART.flush()','LOW, then wait 100 µs')]:
 s.wire([(x,490),(x,515)],GRAY,1);s.text(x,542,top,16,anchor='middle');s.text(x,568,bottom,14,MUTED,anchor='middle')
s.rect(45,614,1300,88);s.text(70,645,'ModbusMaster reads the expected response length within 2000 ms. Complete replies do not wait for a software gap.',18)
s.text(70,678,'This sequence is schematic. See the direction waveform for the time axis in µs.',17,MUTED)
s.save('rtu-timing.svg')

s=SVG(1400,650,'Firmware startup sequence','After the ESP32-S3 ROM and bootloader transfer control to Arduino setup().')
s.heading('Startup sequence','After ROM / bootloader → setup() → core-0 UI loop + core-1 acquisition task')
steps=[('00','First OLED frame',['Buzzer held silent, then PWM setup','DE LOW and USER pull-up','OLED init and bitmap']),('01','RTOS + loading',['Queues and I²C / FS mutexes','Hold bitmap for 3 s','Show loading screen']),('02','LittleFS mount',['Auto-init only if all bytes are 0xFF','On failure, hold USER for 5 s to erase','Physical format erases LittleFS']),('03','AP + HTTP + watchdog',['AP first, then saved Wi-Fi mode','Per-boot POST token','Start 8 s watchdog']),('04','Core 1 acquisition',['Load checked NVS records','Start UART1','Clock / ratio / energy / scan']),('05','Core 0 UI loop',['HTTP + queued commands','USER / OLED / startup tones','Publish/read copied state'])]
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

s=SVG(1120,416,'OLED connection page states','Representative 128 × 64 connection page with simulated network information.')
s.heading('OLED connection page','Representative views of Wi-Fi addresses and wire-v1 LoRa status. Configure Wi-Fi and LoRa in the dashboard.')
frames=[('AP only','--','192.168.4.1','OFF'),
        ('Client · recovery AP closed','192.0.2.42','--','WAITING FOR ACK'),
        ('Dual · radio paired','192.0.2.42','192.168.4.1','PAIRED')]
for i,(label,sta,ap,lora) in enumerate(frames):
    oled_frame(s,40+i*356,128,label,station_oled(sta,ap,lora),'WI-FI / LORA')
s.text(40,384,'Tap USER until WI-FI / LORA appears. STA shows the client address once the station confirms GOT_IP.',17,MUTED)
s.save('oled-network.svg')

import json
animation=json.loads((ROOT/'firmware/assets/oled/idle.json').read_text(encoding='utf-8'));packets=(ROOT/'firmware/assets/oled/idle.rle').read_bytes()
s=SVG(1400,500,'OLED idle animation samples','Exact logical frames from the supplied artwork. Representative screen illustrations, not hardware photographs.')
s.heading(f"Idle animation · {len(animation['offsets'])-1} frames / 128 × 64",'Representative artwork. The first USER press wakes the screen and is consumed before running a control action.')
for position,index in enumerate([0,250,500]):
 source=packets[animation['offsets'][index]:animation['offsets'][index+1]];raw=bytearray();at=0
 while at<len(source):
  token=source[at];at+=1
  if token<128:n=token+1;raw.extend(source[at:at+n]);at+=n
  else:raw.extend([source[at]]*(token-127));at+=1
 x=45+position*450;s.rect(x,145,410,245);s.text(x+22,180,'FRAME '+str(index),15,BLUE,700);s.rect(x+26,198,356,180,OLED_OFF,LINE,8)
 path=[]
 for y in range(64):
  start=None
  for pixel in range(129):
   white=pixel<128 and raw[y*16+pixel//8]&(128>>(pixel%8))
   if white and start is None:start=pixel
   if not white and start is not None:
    length=pixel-start;path.append(f'M{start},{y}h{length}v1h-{length}z');start=None
 s.parts.append(f'<g transform="translate({x+31},202) scale(2.7)" shape-rendering="crispEdges"><path d="{" ".join(path)}" fill="{OLED_ON}"/></g>')
s.text(45,443,'Default idle: 60 s. Web setting: 10–3600 s, or disabled. Playback targets 42 ms and skips late frames.',18,MUTED)
s.save('oled-screensaver.svg')



# Exact logical pixels from the user-supplied LSB-first XBM, before mount rotation.
boot_source=(ROOT/'firmware/assets/oled/boot-logo.xbm').read_text(encoding='utf-8')
boot_bytes=bytes(int(value,16) for value in re.findall(r'0x([0-9a-fA-F]{2})',boot_source))
s=SVG(768,528,'Boot stage 0 artwork','Representative logical 128 × 64 rendering of the supplied bitmap. Actual rotation follows OLED_ROTATE_180.')
s.heading('Boot artwork · 3 seconds','Representative 128 × 64 bitmap shown before the loading animation.')
s.rect(64,128,640,320,OLED_OFF,LINE,8)
s.parts.append('<g transform="translate(64,128) scale(5)" shape-rendering="crispEdges">')
for y in range(64):
 for x in range(128):
  sx,sy=x-4,y+17
  if 0<=sx<120 and 0<=sy<90 and boot_bytes[sy*15+sx//8]&(1<<(sx%8)):
   s.parts.append(f'<rect x="{x}" y="{y}" width="1" height="1" fill="{OLED_ON}"/>')
s.parts.append('</g>')
s.text(64,488,'USER should remain released during a normal reset.',16,MUTED)
s.save('oled-boot.svg')

# Primary cumulative-reading schedule, using the configured minute offsets.
checkpoint_source = (ROOT/'firmware/include/checkpoint_log.h').read_text(encoding='utf-8')
checkpoint_minutes = [int(value) for value in re.search(r'CAPTURE_MINUTES\[CAPTURE_COUNT\]=\{([^}]+)\}',checkpoint_source)[1].split(',')]
s=SVG(1120,472,'Daily cumulative kWh checkpoints')
s.heading('Daily kWh checkpoints','One full day in WIB (UTC+7). The station records the accepted cumulative reading at each target.')
axis_x = 80
hour_pitch = 40
s.wire([(axis_x,184),(1040,184)],MUTED)
for hour in range(25):
    x=axis_x+hour*hour_pitch
    s.wire([(x,184),(x,196 if hour%3==0 else 190)],MUTED)
    if hour%3==0:
        s.text(x,219,f'{hour:02}:00',15,MUTED,anchor='middle',mono=True)
for i,minute in enumerate(checkpoint_minutes):
    x=axis_x+minute/60*hour_pitch
    color=ACCENT if i<5 else STORAGE
    s.wire([(x,159),(x,184)],color)
    s.dot(x,159,color,4)
s.text(1040,146,'Local time (h:min WIB)',16,MUTED,anchor='end')
for x,label,color,minutes in [(40,'Morning',ACCENT,checkpoint_minutes[:5]),(568,'Evening',STORAGE,checkpoint_minutes[5:])]:
    s.rect(x,248,512,104,PANEL,LINE,8)
    s.text(x+16,279,label,20,color,700)
    for i,minute in enumerate(minutes):
        s.text(x+16+i*98,322,f'{minute//60:02}:{minute%60:02}',18,TEXT,650,mono=True)
s.text(40,396,'Admit an accepted read started at or after the target and completed within 5 seconds of it.',17,TEXT,650)
s.text(40,426,'The DS3231 stores UTC. Missing points stay missed. Saved captures remain available through OLED, Wi-Fi and CSV.',16,MUTED)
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
s.text(1175,624,'Logical port positions are not a board photograph.',18,MUTED,anchor='end')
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

def panel(s, x, y, w, h, title, lines, color=ACCENT):
    s.rect(x,y,w,h)
    s.wire([(x+16,y+16),(x+40,y+16)],color)
    s.text(x+16,y+43,title,21,color,650)
    for i,line in enumerate(lines):
        s.text(x+16,y+72+i*24,line,16)


def strip(s, y, title, lines, color=ACCENT):
    panel(s,40,y,s.w-80,80+24*len(lines),title,lines,color)


s=SVG(1120,616,'Midea Energy Station system overview')
s.heading('Midea Energy Station','Heltec WiFi LoRa 32 V3.4 with one active Modbus RTU reader and local recording')
s.rect(424,120,328,376,BLUE_WASH,ACCENT)
s.text(448,151,'ESP32-S3 station',24,ACCENT,700)
panel(s,448,168,280,128,'Core 0',['HTTP, Wi-Fi and HTTPS worker','Onboard OLED and SX1262'],CORE_0)
panel(s,448,344,280,128,'Core 1',['UART, Preferences and tracker','Clock selection and recording'],CORE_1)
s.arrow([(564,296),(564,344)],CORE_0)
s.arrow([(608,344),(608,296)],CORE_1)
panel(s,40,216,296,128,'Selected Modbus meter',['Power meter or gas turbine meter','Station is the RTU master'])
panel(s,40,360,296,104,'RS485 transceiver',['A/B bus to 3.3 V UART logic'])
s.arrow([(188,344),(188,360)])
s.arrow([(336,408),(448,408)])
panel(s,800,120,280,104,'Local dashboard',['Browser over AP or client Wi-Fi'],NETWORK)
panel(s,800,232,280,104,'Website',['HTTPS uplink with provisioning'],NETWORK)
panel(s,800,344,280,104,'LoRa gateway',['Optional link via onboard SX1262'],RADIO)
for y,start,bend,color in [(172,200,776,NETWORK),(284,232,784,NETWORK),(396,264,768,RADIO)]:
    s.arrow([(728,start),(bend,start),(bend,y),(800,y)],color)
panel(s,448,512,280,80,'DS3231',[],CORE_1)
s.text(464,576,'External I²C bus · UTC',16)
s.arrow([(588,512),(588,472)],CORE_1)
s.text(800,488,'OLED and radio hardware are onboard.',16,MUTED)
s.save('system-overview.svg')

s=SVG(1120,552,'Core and lock ownership')
s.heading('Core ownership and handoffs','Core 1 owns acquisition and recording. Core 0 owns user-facing and network drivers.')
panel(s,40,128,320,272,'Core 0 · UI and connectivity',[
    'HTTP, Wi-Fi driver and SNTP','OLED bus · Wire1',
    f"Passive buzzer PWM · {gpio('BUZZER')}",'SX1262 · SPI and IRQ processing',
    f"Monochrome network LED · {gpio('LED')}"],CORE_0)
panel(s,760,128,320,272,'Core 1 · acquisition',[
    'UART1 and RS485 direction','Preferences and tracker mutation',
    'External DS3231 bus · Wire','Clock selection and capture admission',
    'Archive writes and recovery'],CORE_1)
for y,label,left,right,color in [
    (176,'Commands · 6 slots',360,760,CORE_0),(232,'SNTP sample · 1 slot',360,760,CORE_0),
    (288,'Snapshot · 1 slot',760,360,CORE_1),(344,'Saved network settings · 1 slot',760,360,CORE_1)]:
    s.text(560,y-10,label,17,color,650,anchor='middle')
    s.arrow([(left,y),(right,y)],color)
strip(s,416,'Shared mutexes',['The filesystem mutex serializes LittleFS access. The I²C mutex guards bus operations.'],STORAGE)
s.save('core-ownership.svg')


def crc16(frame):
    crc = 0xffff
    for byte in frame:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (0xa001 if crc & 1 else 0)
    return crc.to_bytes(2, 'little')


def frame_row(s, y, label, labels, values):
    s.text(40,y,label,19,ACCENT,700)
    for i,(name,value) in enumerate(zip(labels,values)):
        x = 40+i*116
        s.rect(x,y+16,112,72,BLUE_WASH if name.startswith('CRC') else PANEL,LINE,8)
        s.text(x+12,y+40,name,14,MUTED,600)
        s.text(x+12,y+70,f'{value:02X}',23,TEXT,700,mono=True)


s=SVG(1120,552,'Modbus RTU FC03 request and response')
s.heading('FC03 · read holding registers','Synthetic Fort example for slave 01, starting PDU address 0x0082, two words')
request=bytes.fromhex('01 03 00 82 00 02')
response=bytes.fromhex('01 03 04 00 01 E2 40')
frame_row(s,136,'Station → meter',('Address','Function','Start HI','Start LO','Count HI','Count LO','CRC LO','CRC HI'),request+crc16(request))
frame_row(s,264,'Meter → station',('Address','Function','Byte count','A','B','C','D','CRC LO','CRC HI'),response+crc16(response))
s.text(40,392,'00 01  |  E2 40  →  0x0001E240  →  UInt32 ABCD = 123456',21,TEXT,650,mono=True)
strip(s,416,'Frame acceptance',['Reject bad CRC, wrong address, function or length, and exception function 0x83.',
                             'CRC covers the preceding bytes. The low CRC byte is sent first.'],WARNING)
s.save('modbus-fc03-frame.svg')

s=SVG(1120,592,'RS485 direction switching on Rev.5')
s.heading('RS485 direction around an FC03 transaction','Illustrative waveform · varying frame lengths and peer response delay are compressed')
for x,label in [(232,'0'),(352,'100'),(600,'t₁'),(720,'t₁ + 100')]:
    s.wire([(x,164),(x,484)],LINE,dash=True)
    s.text(x,511,label,16,TEXT,anchor='middle',mono=True)
s.arrow([(184,488),(1064,488)],TEXT)
s.text(1072,512,'t (µs)',16,TEXT,anchor='end',mono=True)
for y,signal,name in [(214,'RS485_DE','DE + /RE'),(318,'TX','DI → driver'),(422,'RX','RO → station')]:
    s.text(40,y-8,gpio(signal),20,TEXT,700,mono=True)
    s.text(40,y+20,name,16,MUTED)
s.wire([(184,228),(232,228),(232,188),(600,188),(600,228),(1064,228)],RADIO)
s.text(392,178,'HIGH · transmit enabled',16,RADIO,650)
s.text(758,252,'LOW · receive enabled',16,RADIO,650)
s.wire([(184,296),(352,296),(352,336),(600,336),(600,296),(1064,296)],ACCENT)
s.rect(352,296,248,40,BLUE_WASH,ACCENT,4)
s.text(476,322,'Request bytes · UART TX',16,ACCENT,600,anchor='middle')
s.wire([(184,416),(232,416)],STORAGE)
s.wire([(232,416),(600,416)],LINE,dash=True)
s.wire([(600,416),(808,416),(808,456),(1032,456),(1032,416),(1064,416)],STORAGE)
s.rect(808,416,224,40,GREEN_WASH,STORAGE,4)
s.text(920,442,'Reply bytes · UART RX',16,STORAGE,600,anchor='middle')
for left,right,label in [(232,352,'100 µs'),(600,720,'100 µs')]:
    s.wire([(left,152),(right,152)],ACCENT)
    s.text((left+right)/2,144,label,16,ACCENT,700,anchor='middle',mono=True)
s.text(40,552,'t₁ is the end of TX flush. Firmware drives DIR low, then waits 100 µs before processing RX.',17,MUTED)
s.save('rs485-direction-timing.svg')

s=SVG(1120,576,'Energy decoding and atomic snapshot acceptance')
s.heading('From Modbus words to accepted kWh','The profile determines register addresses, required fields, numeric type and scaling.')
for x,title,lines in [
    (40,'FC03 registers',['CRC-valid responses','Profile-defined requests']),
    (304,'ABCD byte order',['High word, then low word','High byte first per word']),
    (568,'Typed decode',['UInt32 or IEEE754 Float32','Raw 32-bit energy retained']),
    (832,'Register scale',['Multiply by profile factor','Decode numerically in double'])]:
    panel(s,x,128,248,144,title,lines)
for x in (288,552,816):
    s.arrow([(x,196),(x+16,196)])
panel(s,72,320,456,128,'Secondary counter · Fort and ADL400',[
    'Apply PT × CT once for primary kWh.','Fort PT is a numerator / denominator.'],CORE_1)
panel(s,592,320,456,128,'Meter-reported total · direct energy',[
    'The scaled register already represents meter energy.','Use it directly without another CT/PT multiplier.'],CORE_1)
s.arrow([(956,272),(956,296),(300,296),(300,320)],CORE_1)
s.arrow([(820,296),(820,320)],CORE_1)
s.rect(40,472,1040,72,PANEL,LINE,8)
s.text(56,498,'Validation and atomic acceptance',18,CORE_1,700)
s.text(56,525,'Require every configured field to pass. A rejected candidate leaves the last accepted snapshot intact.',16)
s.arrow([(300,448),(300,472)],CORE_1)
s.arrow([(820,448),(820,472)],CORE_1)
s.save('energy-decode-pipeline.svg')

s=SVG(1120,648,'Immutable power meter profile matrix')
s.heading('Active-energy profile matrix','All eight energy descriptors read two FC03 words in ABCD order. Addresses are zero-based PDU offsets.')
profile_rows = [
    ('0','Fort','0x0082','UInt32','× 0.001','PT × CT','Yes'),
    ('1','ADL400 · legacy forward','0x000A','UInt32','× 0.01','PT × CT','No'),
    ('2','Habuer','0x0034','UInt32','× 0.1','Direct','Yes'),
    ('3','ACR10R-DxxTE','0x0047','Float32','× 1','Direct','Yes¹'),
    ('4','APM800/801/810','3000 (0x0BB8)','Float32','× 0.001','Direct','Yes¹'),
    ('5','ADL400 · total','0x0000','UInt32','× 0.01','PT × CT','Yes'),
    ('6','PM5100 · Delivered only','0x0A8B','Float32','× 1','Direct','No'),
    ('7','PM5110 · Delivered + Received','0x0A8F','Float32','× 1','Direct','Yes'),
]
s.rect(40,128,1040,424,PANEL,LINE,12)
s.rect(40,128,1040,48,BLUE_WASH,LINE,8)
columns=(56,112,472,664,776,880,984)
for x,label in zip(columns,('ID','Profile','Energy start','Type','Scale','Energy basis','Selectable')):
    s.text(x,158,label,16,ACCENT,700)
for i,row in enumerate(profile_rows):
    y=176+i*47
    s.wire([(40,y),(1080,y)],LINE)
    for j,(x,label) in enumerate(zip(columns,row)):
        s.text(x,y+30,label,16,MUTED if row[-1]=='No' else TEXT,600 if j==0 else 400,mono=j in (0,2,3))
s.text(40,588,'¹ ACR and APM require a verified saved-device binding before production.',16,WARNING)
s.text(40,616,'IDs 1 and 6 remain readable for archived data. ACR ABCD/kWh is a commissioning candidate.',16,MUTED)
s.save('meter-profile-matrix.svg')

s=SVG(1120,552,'Clock selection and RTC repair')
s.heading('DS3231-first clock selection','Core 1 selects the recording clock. The DS3231 stores UTC and the station displays WIB.')
panel(s,40,128,312,144,'1 · Is RTC usable?',['Valid oscillator and calendar','UTC protects retained WIB day'],CORE_1)
panel(s,404,128,312,144,'2 · Is SNTP usable?',['Sample age under 72 hours','Extrapolated UTC protects day'],NETWORK)
panel(s,768,128,312,144,'3 · No valid source',['Pause timed recording','Keep completed records'],WARNING)
s.arrow([(352,200),(404,200)])
s.arrow([(716,200),(768,200)])
s.text(378,188,'No',14,MUTED,anchor='middle')
s.text(742,188,'No',14,MUTED,anchor='middle')
panel(s,40,320,312,104,'Use RTC',['RTC wins when both are usable.'],CORE_1)
panel(s,404,320,312,104,'Use SNTP holdover',['Extrapolate from monotonic time.'],NETWORK)
panel(s,768,320,312,112,'Guarded RTC repair',['Present but invalid RTC only.','One automatic attempt per boot.'],WARNING)
for x in (196,560):
    s.arrow([(x,272),(x,320)])
    s.text(x+14,301,'Yes',14,MUTED)
s.arrow([(716,373),(768,373)],WARNING)
s.rect(40,448,1040,80,PANEL,LINE,8)
s.text(56,477,'Continuity breaks on source loss or change, reboot, counter reset, ratio change or excessive gap.',16,TEXT,650)
s.text(56,506,'A readable RTC that precedes retained records is protected from automatic repair.',16,MUTED)
s.save('clock-source.svg')

s=SVG(1120,592,'Checkpoint storage and recovery pipeline')
s.heading('Checkpoint persistence and recovery','Core 1 records accepted cumulative kWh with actual request and response timestamps.')
panel(s,40,144,280,152,'Accepted capture',['Core 1 encodes schema 3','446-byte record with CRC','Captured points are immutable'],CORE_1)
panel(s,416,128,264,120,'NVS checkpoint',['Write and verify exact bytes.'],STORAGE)
panel(s,416,264,264,120,'LittleFS staging',['Write, reopen and validate','under the filesystem lock.'],STORAGE)
panel(s,776,264,304,120,'Verified promotion',['Keep a valid backup. Quarantine','a corrupt canonical file.'],STORAGE)
s.arrow([(320,220),(368,220),(368,188),(416,188)],STORAGE)
s.arrow([(368,220),(368,324),(416,324)],STORAGE)
s.arrow([(680,324),(776,324)],STORAGE)
panel(s,40,416,552,144,'Recovery slots and restart',['Protect an unarchived day before rollover. Block rollover if',
    'both recovery slots are occupied. At boot compare valid NVS,',
    'canonical, backup and staged records.'],STORAGE)
panel(s,616,416,464,144,'Mount failure',['Boot initializes an entirely 0xFF partition only.','Other failures require explicit recovery.'],WARNING)
s.save('storage-pipeline.svg')

s=SVG(1120,552,'Wi-Fi connection attempt states')
s.heading('Wi-Fi attempt state machine','AP only skips station join. Client mode retains a recovery AP. Dual mode retains both interfaces.')
for x,title,lines in [(40,'Preparation',['Stage limit · 5 s','Clear prior link state']),
    (304,'Authentication',['Join the saved SSID','Personal, open or PEAP']),
    (568,'DHCP',['After association','Stage limit · 15 s']),
    (832,'Online',['Fresh matching GOT_IP','Client address confirmed'])]:
    panel(s,x,144,248,128,title,lines,NETWORK)
for x in (288,552,816):
    s.arrow([(x,208),(x+16,208)],NETWORK)
panel(s,40,328,600,144,'PEAP trust and leaf pinning',[
    'PEAP uses EAP-MSCHAPv2 inside the authenticated tunnel.',
    'Use the public bundle, custom CA, or an explicit leaf pin.',
    'Save and verify a first authenticated pin before marking online.'],NETWORK)
s.arrow([(488,272),(488,328)],NETWORK)
panel(s,664,328,416,144,'Failed attempt and retry',[
    'Retain stage error and driver reason in RAM.',
    'Retry after 30 s. Recovery AP stays available.'],WARNING)
s.wire([(164,296),(872,296)],WARNING,dash=True)
for x in (164,416,692):
    s.wire([(x,272),(x,296)],WARNING,dash=True)
s.arrow([(872,296),(872,328)],WARNING,dash=True)
s.text(40,512,'Overall join budget after preparation is 30 s for Personal or 60 s for Enterprise, including DHCP.',17,MUTED)
s.save('network-attempt-states.svg')

s=SVG(1120,616,'Website HTTPS worker, lease and delivery cursors')
s.heading('HTTPS uplink and delivery receipts','One worker handles the provisioned mode and profile binding against <website origin>.')
panel(s,40,128,288,120,'Heartbeat',['Reports station status','Receives gas live lease'],NETWORK)
panel(s,40,264,288,120,'Gas live sample',['Fresh sample + active lease','Ephemeral · outside outbox'],NETWORK)
panel(s,40,400,288,120,'Durable outbox sources',['Power checkpoints or','hourly gas capture archive'],STORAGE)
panel(s,424,248,264,152,'Shared HTTPS worker',['Power or gas payloads','Validate receipt or ACK','Back off on retryable errors'],NETWORK)
panel(s,784,128,296,120,'<website origin>',['Authenticated station binding','Returns receipt or denial'],NETWORK)
panel(s,784,400,296,120,'Durable ACK cursor',['Separate power and gas banks','Advance on verified receipt + save'],STORAGE)
s.arrow([(328,188),(376,188),(376,272),(424,272)],NETWORK)
s.arrow([(328,324),(424,324)],NETWORK)
s.arrow([(328,460),(376,460),(376,376),(424,376)],STORAGE)
s.arrow([(688,280),(736,280),(736,168),(784,168)],NETWORK)
s.arrow([(784,208),(760,208),(760,320),(688,320)],NETWORK)
s.arrow([(688,376),(736,376),(736,460),(784,460)],STORAGE)
s.text(40,560,'Rejections include credentials, binding, payload, event conflict or ACK mismatch.',17,WARNING,650)
s.text(40,587,'Transport and TLS failures, rate limits and upstream errors have separate status and retry paths.',16,MUTED)
s.save('iot-uplink.svg')

s=SVG(1120,520,'Gas hourly capture and retention')
s.heading('Gas hourly archive','Core 1 observes a whole-hour transition and schedules a fresh FC03 sample.')
panel(s,40,136,320,160,'Hour admission',['Start at or after the hour.','Finish within 5 s of the hour.','Request duration is at most 2 s.'],CORE_1)
panel(s,400,136,320,160,'CRC record and staging',['Keep actual timestamps and','gas readings in an immutable slot.','Read back LittleFS before promotion.'],STORAGE)
panel(s,760,136,320,160,'62-day retention ring',['24 slots per UTC day','Daily file indexed by day mod 62','HTTP/OLED present hours in WIB'],STORAGE)
s.arrow([(360,216),(400,216)],STORAGE)
s.arrow([(720,216),(760,216)],STORAGE)
strip(s,328,'Gas history follows its own data path',[
    'Hourly records can enter the gas HTTPS outbox or Adaptive-LoRa gas stream.',
    'Gas Nm³ and Nm³/h stay out of power checkpoints, power HTTPS payloads and power LoRa frames.'],STORAGE)
s.text(40,484,'Admission uses the valid active clock. Missed hours are never reconstructed from later samples.',16,MUTED)
s.save('gas-hourly-archive.svg')

s=SVG(1120,608,'Adaptive-LoRa v7 transaction')
s.heading('Adaptive-LoRa · durable delivery sequence','Station and gateway use the same provisioned RF profile.')
for x,title,sub in [(264,'Heltec station','SX1262 on core 0'),(856,'Adaptive gateway','Separate firmware')]:
    s.rect(x-160,128,320,72,PANEL,LINE,8)
    s.text(x,156,title,22,RADIO,700,anchor='middle')
    s.text(x,183,sub,16,MUTED,anchor='middle')
    s.wire([(x,200),(x,488)],LINE,dash=True)
for y,left,right,label in [(240,856,264,'Signed beacon'),
    (288,264,856,'Slot request'),(336,856,264,'Slot grant'),
    (384,264,856,'Encrypted DATA · queued durable record'),
    (432,856,264,'Signed bitmap · accepted slot')]:
    s.text(560,y-10,label,17,RADIO,650,anchor='middle')
    s.arrow([(left,y),(right,y)],RADIO)
panel(s,40,488,1040,104,'Core 1 verifies and saves the delivery cursor',[
    'An accepted bitmap advances the cursor. A missing or unknown result re-offers the same durable bytes.'],STORAGE)
s.save('adaptive-lora-sequence.svg')

s=SVG(1120,552,'Firmware build, verification and flash layout')
s.heading('From pinned Core to Heltec flash','The Heltec V3.4 build uses Arduino 3.3.11, ESP-IDF 5.5.5 and an 8 MB partition layout.')
for x,title,lines in [(40,'Setup Core',['tools/setup-core.py','pioarduino 6.1.19']),
    (304,'Pinned platform',['espressif32 55.03.311','heltec_v3 environment']),
    (568,'SDK cache',['Keyed by selected INI values','First build compiles the SDK']),
    (832,'Application build',['Verify web, OLED and fonts','Reuse SDK on matching key'])]:
    panel(s,x,128,248,136,title,lines)
for x in (288,552,816):
    s.arrow([(x,196),(x+16,196)])
s.text(40,312,'esptool · component offsets in flash bytes',20,ACCENT,700)
for x,address,filename in [(40,'0x0000','bootloader.bin'),(304,'0x8000','partitions.bin'),
    (568,'0xE000','boot_app0.bin'),(832,'0x10000','energy-station-app.bin')]:
    s.rect(x,336,248,96,PANEL,LINE,8)
    s.text(x+16,372,address,22,ACCENT,700,mono=True)
    s.text(x+16,403,filename,16,TEXT,mono=True)
s.text(40,480,'Use the app-only offset for updates when the installed layout and app0 boot slot match.',17,MUTED)
s.text(40,510,'Component offsets are listed in order. Distances between cards do not represent flash lengths.',17,MUTED)
s.save('build-pipeline.svg')

s=SVG(1120,728,'Symptom-first troubleshooting tree')
s.heading('Troubleshoot from the observed symptom','Follow the matching branch and collect evidence before substituting hardware or changing settings.')
panel(s,40,128,288,88,'What do you observe?',['Choose the first failing stage.'])
branches=[
    ('No meter reply','Check slave ID, baud, parity, stop bits and A/B. Compare RX evidence.'),
    ('CRC errors','Check framing settings, polarity and cable noise. Preserve the raw frame.'),
    ('Wrong kWh scale','Check the selected profile, CT/PT and active-energy basis against the LCD.'),
    ('Wi-Fi stays offline','Check attempt stage, driver reason, PEAP trust or DHCP and the recovery AP.'),
    ('Website rejects readings','Check device binding, last HTTP error, endpoint and clock state.'),
    ('LoRa does not pair','Check matching stack, addressing, keys and PHY. Look for a valid ACK.'),
    ('Error removing framework libs','Close tools holding framework files. Retry with the pinned isolated Core.'),
]
s.wire([(184,216),(184,544)],LINE)
for i,(symptom,action) in enumerate(branches):
    y=128+i*64
    if i==0:
        s.arrow([(328,160),(376,160)])
    else:
        s.arrow([(184,y+32),(376,y+32)])
    s.rect(376,y,704,58,PANEL,LINE,8)
    s.text(392,y+22,symptom,17,ACCENT,700)
    s.text(392,y+45,action,16)
strip(s,600,'Interpret serial silence carefully',[
    'UART silence does not prove the transceiver is absent, unpowered or damaged.'],WARNING)
s.save('troubleshooting-tree.svg')

import memory_docs
memory_docs.main()

print(f'Generated {len(list(ASSETS.rglob("*.svg")))} SVG assets for firmware {version}')

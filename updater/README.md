# updater

Firmware LDFU updater pro desky ESP32-S3 + SX1262. Celý protokol LDFU
(`docs/PROTOCOL.md` v repozitáři LDFU) běží v updateru. Webová stránka
<https://www.ldfu.eu/tool/>, <https://tools.meshcore.cz/ldfu> nebo jiný program
jen nahraje firmware a dá povel k aktualizaci.

| Deska (`<deska>` v názvu souboru) | Rádio | Displej | Flash, místo na firmwary |
|---|---|---|---|
| Heltec V4 (`heltec_v4`) | SX1262 + front end GC1109 / KCT8103L, ~28–30 dBm | OLED, PIN pro Bluetooth náhodný na displeji | 16 MB, LittleFS ~3,4 MB |
| Heltec V3 (`heltec_v3`) | SX1262, 22 dBm | OLED, PIN pro Bluetooth náhodný na displeji | 8 MB, LittleFS ~5,4 MB |
| XIAO ESP32-S3 + Wio-SX1262 (`xiao_s3_wio`) | SX1262, 22 dBm | žádný (OLED SSD1306 na D4/D5 se použije, když je připojený); PIN pro Bluetooth pevný, výchozí **123456** | 8 MB, LittleFS ~5,4 MB |

Zapojení podle variant `heltec_v4`, `heltec_v3` a `xiao_s3_wio` v MeshCore
(`src/board.h`). V3 a XIAO nemají zesilovač: dosah je kratší než u V4.

Stav: ovládání přes USB serial, Bluetooth LE nebo vlastní webovou stránku
přes Wi-Fi (od 1.1.0, z jakéhokoli zařízení s prohlížečem, i bez internetu), stav na displeji. Heltec V4,
Heltec V3 i XIAO ESP32-S3 + Wio-SX1262 (USB, Bluetooth, displej, aktualizace
firmwaru i bootloaderu rádiem).

## Hotové soubory

Vydání `updater-v<verze>` (Releases) obsahuje:

| Soubor | Kam |
|---|---|
| `ldfu-updater-<deska>-<verze>-merged.bin` | celý obraz na adresu **0x0** |
| `ldfu-updater-<deska>-<verze>-app.bin` | jen aplikace: aktualizace updateru bez USB (stránka updateru, tools) nebo esptool na 0x10000 |
| `SHA256SUMS.txt` | kontrolní součty |

Mimo tag má verze v názvu i commit (`1.0.0+g5325fbc`). Verze je
`LDFU_UPDATER_VERSION` v `platformio.ini`.

Nahrání bez instalace (Chrome nebo Edge):

1. Otevřít https://espressif.github.io/esptool-js/.
2. **Connect** a vybrat port desky. Když se nepřipojí: držet PRG (XIAO: BOOT),
   krátce stisknout RST, pustit PRG a znovu Connect.
3. Flash Address `0x0`, soubor `…-merged.bin` pro svou desku. **Erase Flash
   nemačkat.** Obraz nesahá na oblast LittleFS, takže firmwary uložené
   v updateru zůstanou.
4. **Program**, pak **Disconnect** a na desce **RST**.

`-app.bin` na 0x10000 přes esptool: po aktualizaci bez USB běží updater
z druhého oddílu, proto zároveň zapište 8 KiB `0xFF` na 0xE000 (otadata),
jinak naběhne dál stará verze. Tools.meshcore.cz/ldfu to dělá samo.

## Aktualizace updateru bez USB (od 1.1.0)

Stránka updateru (Nastavení → **Aktualizace updateru**) nebo
tools.meshcore.cz/ldfu přes Bluetooth / USB nahraje `…-app.bin` přímo do
updateru (`put ota`). Updater ho zapíše do druhého aplikačního oddílu (mají
ho všechny tři desky), zkontroluje CRC32, obraz ESP-IDF a značku desky
(soubor pro jinou desku nebo `merged.bin` odmítne) a restartuje se do nové
verze. Uložené firmwary, historie i nastavení zůstanou. Když se nahrávání
přeruší nebo soubor nesedí, běží dál stará verze. Přes domácí Wi-Fi /
hotspot stránka nabídne i stabilní verzi ze zvoleného zdroje (www.ldfu.eu nebo
tools.meshcore.cz), je-li novější. Od 1.2.2 na ni stránka upozorní: šipka ↑ na
záložce Nastavení, krátký pruh nahoře na záložce Aktualizace s tlačítkem
**Ukázat** (skočí na kartu) a karta Aktualizace updateru s modrým okrajem. Přes
vlastní Wi-Fi updateru není internet, tam stránka o nové verzi neví.
Displej ukazuje průběh („Aktualizace updateru“).

## Historie aktualizací (od 1.1.0)

Updater si pamatuje posledních 30 aktualizací repeaterů (LittleFS
`/hist.txt`): čas, repeater (ID, deska), firmware, výsledek, dobu a signál
oběma směry. Ukáže ji stránka updateru (Info) i tools. Čas posílají stránky
při připojení (`time`), přes domácí Wi-Fi ho updater vezme i z NTP; bez
času je u záznamu „čas neznámý“. Od 1.2.0 jde historii ze stránky
updateru stáhnout jako **CSV** (Info → Stáhnout CSV; oddělovač `;`, UTF-8).

## Tokeny uložené v updateru (od 1.2.0)

U repeateru, který chce token, zaškrtněte **Zapamatovat token v updateru pro
tento repeater** a updater si token uloží (NVS, max. 16). Pak ho použije
pokaždé, když repeater token chce a žádný nedostal: ze stránky updateru, z
tools / www.ldfu.eu i z jiného telefonu nebo počítače. Token z **Příkazu pro
repeater** si updater uloží jako token „pro všechny repeatery“ na 24 hodin
(když zná čas). Tokeny z updateru nikdy neodcházejí: stránka vidí jen, pro
který repeater jsou (Nastavení → Tokeny v updateru, smazat jeden nebo všechny).

## Build a nahrání

```sh
cd updater
pio run                          # build všech desek
pio run -e heltec_v3 -t upload   # nahrání do jedné desky přes USB (heltec_v4, heltec_v3, xiao_s3_wio)
pio device monitor               # konzole (115200)
```

## Co updater dělá

- Poslouchá beacony repeaterů. Pokud je nastavená jiná frekvence než výchozí
  869,525 MHz, střídá ji s výchozí po 4 s, plus až 4 další frekvence.
- Firmwary (z DFU balíčku `.zip`: obraz `.bin` a init paket `.dat`) ukládá do
  LittleFS, takže přežijí restart. Až 8 slotů, kolik se jich vejde, záleží na
  velikosti (LittleFS má na V4 asi 3,4 MB, na V3 a XIAO 5,4 MB; firmware
  repeateru 480–600 KB). Stejný
  obraz nahraný znovu přepíše svůj slot.
- Relace s repeaterem: START, čekání na mazání, okna po 16 blocích
  240 B s potvrzením, POLL při ztrátě potvrzení, FINISH. Před každým oknem
  krátké LBT. Obnovení přerušené relace, pokud beacon nabízí stejný obraz.
- Protokol v2 s bootloaderem LDFU 1.1.0 a novějším: token se nevysílá, START
  ho dokazuje HMAC-SHA256 s náhodným číslem z beaconu a nese SHA-256 obrazu,
  který repeater před spuštěním zkontroluje. S bootloaderem 1.0.x mluví
  updater protokolem v1 (token v START čitelně). Verzi pozná podle beaconu.
- Když se ztratí odpověď na START, updater ho opakuje až 30 s (repeater mezitím
  maže a neposlouchá).
- Výkon SX1262 22 dBm; na V4 front end v režimu plného PA (asi 28–30 dBm).
- Bluetooth LE pod jménem `LDFU-XXXX` (konec MAC adresy): stejné příkazy
  a události jako přes USB. Viz níže.
- Wi-Fi síť `LDFU-XXXX` s vlastní webovou stránkou na `http://192.168.111.1`
  (od 1.1.0): ovládání z jakéhokoli zařízení s prohlížečem, i bez internetu. Viz níže.
- Připojení k hotspotu telefonu nebo domácí Wi-Fi (od 1.1.0, až 3 uložené
  sítě, mDNS `ldfu-xxxx.local`): stránka je pak dostupná i přes tu síť
  (s heslem Wi-Fi updateru) a firmware stáhne rovnou z tools.meshcore.cz. Viz níže.
- Grafický displej (OLED 128×64):
  - po startu na 2 s logo LDFU s verzí (stisk PRG ho přeskočí);
  - stavový řádek: Bluetooth (inverzně = spojeno), USB (minutu po posledním
    příkazu přes USB), frekvence, výkon, počet uložených firmwarů;
  - až 5 slyšených repeaterů: deska (T114, RAK4631, XIAO, YomaMesh…), síla
    signálu sloupečky a v dBm, stáří, značka: ↻ přerušená aktualizace,
    ∅ bez firmwaru, ⚠ YomaMesh, klíč = chce token;
  - při párování PIN;
  - při aktualizaci deska a ID, firmware, procenta velkým písmem, rychlost
    a zbývající čas, fáze 1/3 Mazání – 2/3 Přenos – 3/3 Kontrola, signál oběma
    směry (↓ updater slyší repeater, ↑ repeater slyší updater);
  - výsledek: ✓ HOTOVO / ✗ CHYBA, doba a průměrná rychlost, důvod v nastaveném jazyce. Po 2 minutách bez aktivity zhasne, rozsvítí ho tlačítko
  PRG (nebo nový repeater, párování, aktualizace). Stiskem PRG zmizí výsledek
  aktualizace. Neúspěšné párování ukáže na 8 s „SELHALO“.

## Bluetooth

- Jedna služba GATT, `bb94e30a-b875-44d0-ada4-d4a6aff70f5a`:
  - RX `bb94e30b-…` (write): příkazy, řádky zakončené `\n`, lze je dělit do
    více zápisů;
  - TX `bb94e30c-…` (notify): odpovědi a události, každý řádek zakončený
    `\n`, rozdělený podle MTU.
- Spojení vyžaduje **spárování s PINem** (6 číslic), zadává se v telefonu
  nebo PC:
  - Heltec V4 a V3: náhodný PIN na displeji, jeden pro celé spojení (pošle ho
    i přes USB jako událost `pin`);
  - XIAO: pevný PIN, výchozí `123456`, změna příkazem `ble pin <6 číslic>`
    (přes USB nebo spárované Bluetooth; webová stránka ho ukáže v nastavení).
  Spárované zařízení se pak připojuje bez PINu.
- Párování začne prohlížeč prvním zápisem příkazu (updater sám o párování
  nežádá, jinak by vedle prohlížeče začal párovat i systém a obojí selhalo).
  Neúspěšné párování spojení neukončí, prohlížeč může zkusit znovu se stejným
  PINem. Stav párování (`ble` se `state` `pairing`, `paired`, `pairing
  failed`) jde do Bluetooth i před spárováním, PIN nikdy. Jinak bez spárování
  updater příkazy ignoruje a nic neposílá; nespárované spojení po 90 s ukončí.
- Najednou jedno spojení Bluetooth. Odpovědi a události jdou do USB
  i Bluetooth zároveň.
- `ble forget` smaže všechna spárovaná zařízení.

## Wi-Fi a webová stránka v updateru (od 1.1.0)

Ovládání z jakéhokoli telefonu, tabletu nebo počítače s prohlížečem (Android,
iPhone/iPad, Windows, macOS, Linux), bez instalace a bez internetu, tedy i
v terénu. Funguje i tam, kde chybí Web Serial a Web Bluetooth (iPhone, iPad,
Safari, Firefox).

- Updater otevře Wi-Fi síť `LDFU-XXXX` (stejné jméno jako Bluetooth, WPA2,
  kanál 6, nejvýš 4 zařízení). Stránka je na **`http://192.168.111.1`**
  (jakákoli jiná adresa na ni přesměruje).
- Stránka je součástí firmwaru updateru (`web/index.html`, při buildu ji
  `tools/embed_web.py` zabalí gzipem do `src/web_page.h`). Nahoře má záložky
  (adresa si záložku pamatuje: `#update`, `#firmware`, `#settings`, `#info`):
  - **Aktualizace:** repeatery v dosahu, aktualizace firmwaru nebo bootloaderu
    ze slotu s tokenem (stejné kontroly a upozornění jako
    tools.meshcore.cz/ldfu), průběh a přerušení. Když v updateru chybí firmware
    pro desku repeateru, karta odkáže do záložky Firmwary. Od 1.2.0 karta
    pod výběrem firmwaru ukáže **odhad doby aktualizace** (i v potvrzení):
    podle posledních úspěšných aktualizací v historii (medián rychlosti),
    jinak podle protokolu (asi 45 kbps a mazání); při slabém signálu je
    delší a karta to řekne. Pod repeatery
    **Příkaz pro repeater** (od 1.1.0): stránka vytvoří náhodný token
    a příkaz `start ldfu ota <MHz> <token>` (frekvence podle updateru)
    s tlačítkem Kopírovat. Když se odpověď repeateru ztratí, token už správce
    má; po zkopírování zůstane uložený v tomto prohlížeči (i po obnovení
    stránky) a sám se vyplňuje u repeaterů, které token vyžadují, dokud
    aktualizace s ním neproběhne úspěšně, nejdéle 24 hodin (od 1.2.0, dřív
    30 minut). Vyžaduje firmware repeateru v1.19.0.04 a novější (starší
    odpoví `ERR: bad frequency`). **Nový token** se od 1.2.2 nejdřív zeptá,
    když je zobrazený token už zkopírovaný (repeater může čekat právě na něj);
    nezkopírovaný token vymění hned.
  - **Firmwary:** uložené firmwary (smazání, volné místo) a návod, jak firmware
    do updateru dostat: odpojit se od Wi-Fi updateru, otevřít
    tools.meshcore.cz/ldfu, připojit updater přes Bluetooth nebo USB a firmware
    tam uložit; pak zpět na Wi-Fi updateru. Přes vlastní síť `LDFU-XXXX`
    stránka nic z internetu nestahuje; přes hotspot nebo domácí Wi-Fi
    stáhne firmware rovnou z tools.meshcore.cz (viz níže). Pro pokročilé nahrání .zip ze zařízení (DFU zip firmwaru nebo
    radio zip bootloaderu LDFU, stažený na tools.meshcore.cz/ldfu; stránka zip
    rozbalí a nahraje `put` / `w` / `end`).
  - **Nastavení:** frekvence a výkon, Wi-Fi (režim, heslo), Bluetooth (PIN na
    XIAO, zapomenout spárovaná zařízení), vypnutí updateru.
  - **Info:** verze, deska, rádio, baterie, místo pro firmwary, Wi-Fi, záznam
    komunikace.
- Stránka posílá stejné příkazy jako USB a Bluetooth přes WebSocket `/ws`
  (jeden příkaz na zprávu) a dostává stejné JSON řádky.
- Updater v DHCP nenabízí bránu a nemá DNS server: zařízení
  dostane jen adresu v síti 192.168.111.0/24. Telefon může ukázat „bez
  připojení k internetu“, to je v pořádku.
  - Android: dotaz „Síť nemá přístup k internetu, zachovat připojení?“ je
    potřeba potvrdit, jinak prohlížeč na 192.168.111.1 nevidí. Internet pak
    v prohlížeči nejde (prohlížeč na Androidu používá jen jednu síť), stránka
    updateru ho ale nepotřebuje.
  - iPhone a počítač mívají vedle stránky updateru i internet (mobilní data,
    kabel nebo jiná síť).
- **Heslo:**
  - Heltec V4 a V3 (s displejem): náhodné, 10 znaků (malá písmena a číslice
    bez l, o, 0, 1), vytvoří se jednou a zůstane; displej ho ukazuje i s QR
    kódem pro připojení (menu → Připojit telefon).
  - XIAO (bez displeje): výchozí **`1234567890`**. Doporučujeme ho změnit na
    stránce updateru (Nastavení → Vlastní heslo); dokud platí výchozí, stránka
    na to upozorňuje.
  - Příkazy: `wifi pass <heslo>` vlastní heslo, `wifi pass new` nové náhodné,
    `wifi pass default` zpět na výchozí (s displejem nové náhodné). `wifi`
    heslo vypíše. Po změně se všechna zařízení odpojí.
- **Kdy je Wi-Fi zapnutá** (`wifi mode`, zůstane po restartu):

  | Režim | Po startu |
  |---|---|
  | `auto` (výchozí) | zapnutá 15 minut, pak se vypne |
  | `on` | zapnutá pořád |
  | `off` | vypnutá |

  V menu na displeji (Wi-Fi: ZAP, Připojit telefon), na XIAO bez displeje
  podržením tlačítka 2 s, nebo příkazem `wifi on` se zapne v každém režimu.
  Mimo režim `on` se vypne po 15 minutách bez připojeného zařízení a bez
  otevřené stránky; připojené zařízení nebo otevřená stránka ji drží zapnutou
  a během aktualizace se nevypne.
- Ve stavovém řádku displeje ikona Wi-Fi (inverzně = připojené zařízení).

## Hotspot nebo domácí Wi-Fi (od 1.1.0)

Updater se může vedle své sítě `LDFU-XXXX` připojit i k jiné Wi-Fi: k hotspotu
telefonu nebo k domácí síti. Telefon (nebo počítač) v té síti má zároveň
internet i stránku updateru, takže firmware a bootloader stáhne rovnou
z tools.meshcore.cz a uloží do updateru, bez přepojování sítí a bez
Bluetooth.

- **Nastavení → Wi-Fi sítě** na stránce updateru: Hledat sítě, vybrat (nebo
  napsat název), heslo, Uložit a připojit. Až **3 sítě**, updater se připojí
  k první dostupné (zkouší je postupně, každou asi 15 s; když žádná nejde,
  zkusí to znovu za minutu, ne však, když je někdo připojený přímo k Wi-Fi
  updateru). Podporované jsou otevřené sítě a WPA/WPA2 s heslem (WPA3
  zatím neověřené), firemní (802.1X, např. eduroam) ne.
- **Adresa stránky** v té síti: IP adresa, kterou updater dostal (displej:
  menu → **Wi-Fi sit**, i s QR kódem; stránka: Nastavení a Info), nebo
  **`http://ldfu-xxxx.local`** (mDNS, `xxxx` = konec jména `LDFU-XXXX` malými
  písmeny; funguje na iPhonu, Macu, Windows 10/11 a Linuxu, Android ho
  v prohlížeči často nenajde – tam použijte IP adresu).
- **Heslo:** přes jinou síť než `LDFU-XXXX` stránka nejdřív chce **heslo
  Wi-Fi updateru** (to z displeje, na XIAO výchozí nebo vlastní). Prohlížeč si
  ho pamatuje. Přes vlastní síť updateru heslo nechce (kdo je v ní, heslo zná).
  Bez hesla updater stránce neposílá nic a nepřijme od ní žádný příkaz;
  WebSocket přijme jen stránku updateru (kontrola `Origin`).
- **Firmwary:** přes jinou síť záložka nabízí výběr desky (8 dlaždic; desky
  repeaterů v dosahu nahoře se štítkem „v dosahu“, „✓ FW uložen“; poslední
  volba se pamatuje, jinak deska jediného repeateru v dosahu) a pro ni
  **Stáhnout firmware do updateru** (MeshCore Czech s LDFU; T114 s displejem
  i bez) a **Stáhnout bootloader do updateru** (radio zip LDFU) z
  tools.meshcore.cz: stránka soubor stáhne, zkontroluje velikost a SHA-256,
  rozbalí a uloží do updateru. Karta repeateru bez
  firmwaru nabídne „Stáhnout z tools“. Přes vlastní síť updateru zůstává
  návod (tools.meshcore.cz/ldfu přes Bluetooth nebo USB) a nahrání .zip.
- **Novější verze uložených souborů** (od 1.2.0): přes jinou síť stránka
  porovná uložené soubory s nabídkou webu (verze z názvu souboru). Firmware
  repeateru se počítá jen ze stejné řady (MeshCore Czech `-meshcz-` pro `cz`,
  MeshCore + LDFU `-ldfu.N` pro `ldfu`) a pro stejnou desku, bootloader pro
  stejnou desku; jen novější verze (ručně uložený test build zůstane). U
  souboru je „novější na …: verze“ a pod seznamem tlačítko **Nahradit
  novějšími**: každý soubor stáhne a zkontroluje (velikost, SHA-256), uloží
  a starý smaže; když se oba nevejdou, smaže starý až po úspěšném stažení,
  těsně před uložením nového. Hodí se před výjezdem: updater na domácí Wi-Fi,
  jedno tlačítko.
- Vlastní síť updateru zůstává zapnutá, ale přesune se na kanál připojené sítě
  (ESP32 má jedno rádio); zařízení na ní se při připojení na chvíli odpojí.
- Aby updater zůstal v síti trvale, nastavte **Wi-Fi po startu na „vždy
  zapnutá“** (`wifi mode on`); v režimu `auto` se Wi-Fi vypne po 15 minutách
  bez zařízení a bez otevřené stránky.
- Hesla uložených sítí zůstávají v updateru (NVS), nikam se neposílají
  (`wifi_sta` ukazuje jen názvy).

## Jazyk (od 1.2.0)

Displej i stránka v updateru mluví **anglicky, česky, slovensky, německy nebo
polsky**, jedním společným
nastavením (uložené v updateru, změna na displeji se hned projeví na stránce
a naopak).

- **Nový updater** začne anglicky a při prvním startu se zeptá: na displeji
  výběr jazyka (krátký stisk = další, podržet 1 s = vybrat), na stránce karta
  **Language · Jazyk**. Kdo nevybere, zůstane angličtina a otázka přijde při
  dalším startu znovu.
- **Updater aktualizovaný z 1.1.x** zůstane česky a na nic se neptá.
- **Změna jazyka:** menu → **Jazyk / Language** (krátký stisk = další jazyk,
  podržet = OK), na stránce výběr jazyka vpravo nahoře (EN, CZ, SK, DE, PL),
  nebo příkaz `lang en|cs|sk|de|pl`.
- Na displeji je text bez diakritiky (vestavěné písmo), stránka ji má.
  Zprávy protokolu (příkazy, JSON události) zůstávají anglicky.
- Se starším updaterem (1.1.x) přepíná výběr jazyka jen stránku v tomto
  prohlížeči.

Texty displeje jsou v `src/texts.h` (řádek na text, sloupec na jazyk). Build
hlídá, že se každý text vejde na své místo na displeji, nemá diakritiku a že
mají všechny jazyky stejné `%` formáty.

## Zdroj firmwaru: www.ldfu.eu nebo tools.meshcore.cz (od 1.2.0)

Nastavení `site` určuje, odkud stránka v updateru stahuje firmware repeaterů,
bootloader LDFU a novou verzi updateru a na který web odkazuje (návody,
nápověda):

| `site` | Web | Firmware repeaterů |
| --- | --- | --- |
| `ldfu` | www.ldfu.eu (webový nástroj www.ldfu.eu/tool) | MeshCore + LDFU |
| `cz` | tools.meshcore.cz (tools.meshcore.cz/ldfu) | MeshCore Czech |

- **Nový updater** (nahraný načisto) začne s `ldfu`.
- **Updater aktualizovaný ze starší verze** (1.1.x) zůstane na
  `cz`: přišel z tools.meshcore.cz.
- Web, který updater nahraje, nastaví svůj zdroj sám (www.ldfu.eu `site ldfu`,
  tools.meshcore.cz `site cz`).
- Změna: stránka v updateru → **Nastavení → Zdroj firmwaru**, nebo příkaz
  `site ldfu|cz`. Uloží se v updateru; displej se nemění.
- Kde tento návod píše tools.meshcore.cz, platí to pro `cz`; s `ldfu` je to
  www.ldfu.eu. Seznamy a soubory www.ldfu.eu jsou v `/files/<část>/`
  (firmware, bootloader, updater); když www.ldfu.eu nejde, stránka zkusí
  záložní adresu téhož webu, od 1.2.1 i pro jeden soubor, jehož stahování se
  přeruší. Updater 1.2.0 stahoval z ldfu.eu (bez www).
- Odkaz na nápovědu (záložka Info) otevře od 1.2.1 návody v jazyce stránky
  a funguje, i když www.ldfu.eu ještě neodpovídá.

## Obrazovky displeje (Heltec V4)

Snímky vykreslil přímo kód displeje updateru 1.2.0 (`src/display.cpp`), pixel po
pixelu jako na OLED 128×64; repeatery, heslo a adresy jsou ukázkové. Text na
displeji je česky nebo anglicky podle nastavení jazyka, bez diakritiky
(vestavěné písmo); anglické snímky jsou v anglické části. Heltec V3 ukazuje
totéž, XIAO displej nemá (volitelný OLED na D4/D5 ano).

- **Stavový řádek:** Bluetooth (inverzně = spojeno), USB (minutu po příkazu),
  frekvence, výkon, Wi-Fi (inverzně = připojené zařízení), počet uložených
  firmwarů.
- **Repeatery:** deska, síla signálu, dBm, před kolika sekundami byl slyšet
  a značka: klíč = vyžaduje token, kruhová šipka = přerušený přenos jde
  obnovit, přeškrtnutý kruh = repeater nemá platný firmware, trojúhelník =
  YomaMesh (upozornění na Cold Boot).
- **Aktualizace:** deska a ID repeateru, firmware (prvních 21 znaků názvu),
  procenta, rychlost a zbývající čas, fáze, signál oběma směry (↓ repeater
  slyšený updaterem, ↑ updater slyšený repeaterem). Výsledek zůstane minutu
  nebo do stisku.

| Po startu (2 s, stisk PRG přeskočí) | Repeatery v dosahu |
|---|---|
| ![Po startu (2 s, stisk PRG přeskočí)](docs/display/01-start.png) | ![Repeatery v dosahu](docs/display/02-repeaters.png) |

| 1/3 Mazání paměti repeateru | 2/3 Přenos dat |
|---|---|
| ![1/3 Mazání paměti repeateru](docs/display/03-erase.png) | ![2/3 Přenos dat](docs/display/04-transfer.png) |

| 3/3 Kontrola obrazu | Hotovo |
|---|---|
| ![3/3 Kontrola obrazu](docs/display/05-check.png) | ![Hotovo](docs/display/06-done.png) |

| Menu | Menu posunuté dolů |
|---|---|
| ![Menu](docs/display/07-menu.png) | ![Menu posunuté dolů](docs/display/08-menu-scrolled.png) |

| Baterie a info | Připojit telefon 1/2: Wi-Fi updateru |
|---|---|
| ![Baterie a info](docs/display/09-info.png) | ![Připojit telefon 1/2: Wi-Fi updateru](docs/display/10-phone-wifi.png) |

| Připojit telefon 2/2: stránka | Wi-Fi síť (hotspot, domácí Wi-Fi) |
|---|---|
| ![Připojit telefon 2/2: stránka](docs/display/11-phone-page.png) | ![Wi-Fi síť (hotspot, domácí Wi-Fi)](docs/display/12-network.png) |

| Párování Bluetooth | Aktualizace updateru bez USB |
|---|---|
| ![Párování Bluetooth](docs/display/13-bluetooth-pin.png) | ![Aktualizace updateru bez USB](docs/display/14-updater-update.png) |

| Jazyk / Language (menu; nový updater i při prvním startu) | |
|---|---|
| ![Jazyk / Language](docs/display/15-language.png) | |

## Menu na displeji, baterie a vypnutí (od 1.1.0)

Ovládá se jedním tlačítkem (PRG; XIAO s připojeným OLED tlačítkem sady Wio):

| Kde | Krátký stisk | Podržet 1 s |
|---|---|---|
| zhasnutý displej | rozsvítí | rozsvítí |
| klidová obrazovka | otevře menu | otevře menu |
| menu | další položka (dokola) | vybrat |
| otázka (vypnout, zapomenout) | zpět do menu | potvrdit |
| výběr jazyka | další jazyk | vybrat |
| QR kódy | druhý / první QR kód | zavřít |

Menu se zavře po 20 s bez stisku (QR kódy po 2 minutách), během aktualizace
repeateru se neotevře. V záhlaví napětí baterie. Položky:

1. **Wi-Fi: ZAP / VYP** (se zbývajícími minutami) – zapne nebo vypne Wi-Fi.
2. **Připojit telefon** – zapne Wi-Fi a ukáže dva QR kódy: 1/2 připojení
   k síti (název a heslo i textem), 2/2 otevření stránky
   `http://192.168.111.1` (adresa i textem).
3. **Sit: <název> / pripojuji / nepripojeno / zadna** – připojení
   k hotspotu nebo domácí Wi-Fi: název, signál, QR kód a adresa stránky
   v té síti; bez připojení stav a jméno `ldfu-xxxx.local`.
4. **Po startu: auto / vzdy / vyp** – režim Wi-Fi (`wifi mode`).
5. **Výkon: 22 / 14 / 5 dBm** – výkon SX1262 dokola (`power`).
6. **Jazyk / Language** – jazyk displeje i stránky (`lang`, od 1.2.0).
7. **Baterie a info** – napětí a procenta, verze a deska, odkaz na projekt
   (github.com/mesh-cz), Bluetooth, Wi-Fi, firmwary a volné místo.
8. **BT: zapomenout** – po potvrzení smaže spárovaná zařízení (`ble forget`).
9. **Vypnout (uspat)** – po potvrzení vypnutí.
10. **Zpět**.

Bez displeje (XIAO) menu není: podržení tlačítka 2 s zapne nebo vypne Wi-Fi.

**Baterie** (Heltec V4 a V3, jako v MeshCore): dělič na GPIO1, měření zapíná
GPIO37 (u V3 se polarita pozná při startu), násobič 5,42. XIAO baterii neměří.

**Vypnutí** (menu, příkaz `off`, tlačítko na stránce): updater vypne Wi-Fi,
uspí SX1262, vypne front end (V4), LED a displej (Vext) a přejde do deep
sleep bez probuzení. **Znovu ho zapne tlačítko RST**; uložené firmwary
i nastavení zůstanou. Při **slabé baterii** (pod 3,30 V stabilně 30 s) se
vypne sám, na displeji „Slaba baterie“.

## Příkazy (USB serial, 115200, jeden na řádek)

Odpovědi a události jsou JSON, jeden objekt na řádek, typ v poli `ev`.

| Příkaz | Význam | Odpověď |
|---|---|---|
| `info` | stav, nastavení, počet uložených firmwarů a volné místo | `info` |
| `fw` | uložené firmwary | `fw`…, `fw_end` |
| `freq <Hz>` | nastavená frekvence | `info` |
| `extra <Hz,Hz,...>` / `extra none` | další frekvence ke skenování | `info` |
| `power <dBm>` | výkon SX1262, -9 až 22 | `info` |
| `lna on\|off` | LNA při příjmu (jen KCT8103L, V4.3) | `info` |
| `list`, `clear` | slyšené repeatery | `beacon`…, `list_end` |
| `put dat <size>` | začátek nahrávání init paketu (vždy první) | `put` |
| `put bin <size> [název]` | začátek nahrávání obrazu aplikace, název max. 99 znaků | `put` |
| `put bl <size> [název]` | totéž pro LDFU bootloader (max. 40 KiB); repeater musí mít LDFU 1.0.1 nebo novější | `put` |
| `w <offset> <base64>` | data, max. 512 B na řádek | `w` |
| `end <crc32 hex>` | konec nahrávání, kontrola CRC32; po obrazu uloží obojí do slotu | `end` (u obrazu se `slot`) |
| `rm <slot>` | smazat uložený firmware | `fw`…, `fw_end` |
| `flash <id hex> <slot> [token hex]` | aktualizovat repeater slyšený v beaconu firmwarem ze slotu | `progress`…, `done` |
| `abort` | přerušit běžící aktualizaci | `done` |
| `ble` / `ble forget` | stav Bluetooth / smazat spárovaná zařízení | `ble` |
| `ble pin <6 číslic>` | pevný PIN pro párování (jen desky bez displeje, XIAO) | `ble` |
| `wifi` | stav Wi-Fi | `wifi` |
| `wifi on\|off` | zapnout (vypne se po 15 min bez zařízení) / vypnout | `wifi` |
| `wifi mode auto\|on\|off` | Wi-Fi po startu: 15 minut / vždy / vypnutá | `wifi` |
| `wifi pass <heslo>` / `new` / `default` | vlastní heslo (8–63 znaků bez mezer, uvozovek a `\`) / nové náhodné / výchozí (XIAO `1234567890`) | `wifi` |
| `wifi scan` | hledat sítě v okolí | `wifi_scan` `running`, `wifi_net`…, `wifi_scan` `done` |
| `wifi net` | uložené sítě a připojení | `wifi_sta` |
| `wifi net add <název> [heslo]` | uložit síť a připojit se (max. 3; mezera jako `%20`, `%` jako `%25`; bez hesla otevřená síť; stejný název = nové heslo) | `wifi_sta` |
| `wifi net rm <1-3>` | zapomenout uloženou síť | `wifi_sta` |
| `off` | vypnout (deep sleep), znovu zapne tlačítko RST | `off` |
| `put ota <size> [název]` | aktualizace updateru: jeho `…-app.bin`, pak `w` a `end`; po kontrole restart do nové verze | `put`, `w`…, `end` (`kind` `ota`), `ota` |
| `time <unix>` | aktuální čas (pro historii) | `time` |
| `history` / `history clear` | historie aktualizací (nejnovější první) / smazat | `hist`…, `hist_end` |
| `lang` / `lang en\|cs\|sk\|de\|pl` | jazyk displeje a stránky (od 1.2.0), uloží se | `info` |
| `site` / `site ldfu\|cz` | zdroj firmwaru stránky: www.ldfu.eu nebo tools.meshcore.cz (od 1.2.0), uloží se | `info` |
| `token` | tokeny uložené v updateru, jen pro koho jsou (od 1.2.0) | `token`…, `token_end` |
| `token set <id\|any> <token hex>` | uložit token pro repeater, nebo pro všechny (`any`, platí 24 h); stejné ID = nový token | `token`…, `token_end` |
| `token rm <id\|any>` / `token clear` | smazat jeden / všechny | `token`…, `token_end` |

Událost `info`: mj. `ver`, `board` (`heltec_v4`, `heltec_v3`, `xiao_s3_wio`),
`fem` (`GC1109`, `KCT8103L`, `none`), `pin` (pevný PIN, nebo `display`).
Událost `ble`: `name`, `connected`, `bonds`, `pin`.
Událost `wifi`: `on`, `mode`, `ssid`, `pass`, `ip`, `stations` (zařízení
v síti), `clients` (otevřené stránky), `off_in` (sekund do vypnutí, 0 = nevypne
se), `has_default` (deska má výchozí heslo, tj. bez displeje), `default` (heslo
je pořád výchozí); hned za ní přijde `wifi_sta`. Událost `wifi_sta`:
`state` (`off` Wi-Fi vypnutá, `none` žádná uložená síť, `connecting`, `up`,
`failed` žádná nejde, další pokus za minutu), `ssid`, `ip`, `rssi`, `host`
(`ldfu-xxxx.local`), `max`, `nets` (`ssid`, `fail`: `notfound`, `auth`,
`other` nebo prázdné). `wifi_net`: `ssid`, `rssi`, `ch`, `open`, `ent`
(firemní síť). Přes WebSocket z jiné sítě než `LDFU-XXXX` musí stránka
nejdřív poslat `auth <heslo Wi-Fi updateru>` (odpověď `auth`: `ok`, `own` =
přes vlastní síť updateru; bez něj na každý příkaz `{"ev":"auth","need":true}`).
`info` má navíc `wifi` (`on`, `mode`) a `battery` (`mv`, `pct`; 0 a -1 =
neměří se nebo není připojená). Událost `off`: `reason` (`menu`, `command`,
`battery`), `battery_mv` – updater se právě vypíná.
`info` má od 1.1.0 i `ota` a `hist` (`true`: updater umí aktualizaci bez USB
a historii) a `time` (Unix čas, 0 = neznámý). Událost `ota`: `state`
`restart`. Událost `hist` (a `hist_add` po každé aktualizaci): `t` (Unix,
0 = neznámý), `id`, `board`, `name`, `type` (`app`, `bl`), `size`, `ok`,
`msg`, `secs`, `rssi`, `rrssi`; `hist_end`: `count`, `time`.
`info` má od 1.2.0 i `lang` (`en`, `cs`, `sk`, `de`, `pl`), `lang_set`
(`false`: jazyk ještě nikdo nevybral, displej i stránka se ptají) a `langs`
(`en,cs,sk,de,pl`); od 1.2.0 i `site` (`ldfu`, `cz`) a
`tokens` (`true`: updater ukládá tokeny; `flash` bez tokenu pak použije uložený).
Událost `token`: `id` (8 hex číslic nebo `any`), `at` (Unix čas uložení, 0 =
neznámý); `token_end`: `count`, `max`.

Událost `fw`: `slot`, `size`, `crc`, `dat` (délka init paketu), `name`,
`type` (`app` aplikace, `bl` bootloader).
`fw_end`: `count`, `slots`, `free` (volné bajty v LittleFS).

Události bez příkazu: `hello` (start, `ver`, `board`), `beacon` (slyšený repeater;
`proto` = verze protokolu jeho bootloaderu, 1 nebo 2),
`progress` (fáze `start`, `erase`, `data`, `finish`), `done` (`ok`, `msg`),
`pin` (PIN pro párování Bluetooth), `ble` (`state`: `pairing`, `paired`,
`pairing failed`, `disconnected`), `error` (`msg`).

## Licence

MIT. Používá [RadioLib](https://github.com/jgromes/RadioLib) (MIT),
[NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) (Apache-2.0)
a [Adafruit SSD1306](https://github.com/adafruit/Adafruit_SSD1306) + GFX (BSD).
Zapojení rádia, front endu a displeje podle variant `heltec_v4`, `heltec_v3`
a `xiao_s3_wio` v MeshCore. Wi-Fi, webový server a QR kód z ESP-IDF
(Arduino-ESP32, Apache-2.0).

---

# updater (EN)

LDFU updater firmware for ESP32-S3 + SX1262 boards: **Heltec V4**
(`heltec_v4`, front end ~28-30 dBm), **Heltec V3** (`heltec_v3`, 22 dBm) and
**XIAO ESP32-S3 + Wio-SX1262** (`xiao_s3_wio`, 22 dBm, no display). The whole
LDFU protocol runs in the updater; the web page (or any program) uploads the
firmware and starts the update over USB serial or Bluetooth LE with the
commands above (JSON events, one per line). Bluetooth: one GATT service (RX
write, TX notify, same text lines), pairing with a 6-digit passkey: random and
shown on the OLED of the Heltecs, fixed on the XIAO (default 123456, command
`ble pin`). The browser starts pairing with its first write; a failed pairing
keeps the link for another try. The graphic OLED shows a logo
after the start, a status line (Bluetooth, USB, frequency, power, stored
firmwares), the repeaters heard (board, signal bars, age, marks), the passkey,
the update progress (percent, rate, time left, phase, signal both ways) and the
result. Build with `pio run` (all boards), upload with
`pio run -e <board> -t upload`.

With LDFU bootloader 1.1.0 and newer the updater speaks protocol version 2:
the token never goes on the air, START proves it with HMAC-SHA256 and a
random number from the beacon and carries the SHA-256 of the image, which the
repeater checks before it starts it. With bootloader 1.0.x it speaks
version 1 (the token in clear in START); the beacon tells which.

Since 1.1.0 the updater also opens the Wi-Fi network `LDFU-XXXX` (WPA2) with
its own web page at `http://192.168.111.1` (built into the firmware from
`web/index.html`): control from any phone, tablet or computer with a browser,
nothing to install, no internet needed (also where Web Serial and Web
Bluetooth are missing, e.g. iPhone). Tabs: Update (repeaters in range,
updates from a slot with a token, progress; a repeater with no firmware for
its board in the updater points to the Firmware tab; since 1.1.0 a
"Command for the repeater" card makes a random token and the command
`start ldfu ota <MHz> <token>` to copy, so a lost answer from the repeater
does not matter: repeater firmware v1.19.0.04 and newer; once copied, the
token is kept in that browser and fills in until an update with it succeeds,
at most 24 hours, since 1.2.0; since 1.2.2 **New token** asks first when the
token shown was already copied), Firmware (stored
firmwares and how to store more: leave the updater's Wi-Fi, open
tools.meshcore.cz/ldfu, connect the updater over Bluetooth or USB and store the
firmware there; over its own network `LDFU-XXXX` the page downloads nothing, over a
hotspot or home Wi-Fi it downloads firmware from tools.meshcore.cz; advanced: a .zip from the
device, downloaded at tools.meshcore.cz/ldfu), Settings (radio, Wi-Fi, Bluetooth, power off), Info (versions,
battery, log). The page uses the same commands over the WebSocket `/ws`
(`put` / `w` / `end` to store firmware). No gateway in DHCP and no DNS
server: a device gets only an address on 192.168.111.0/24. On Android confirm
"keep the connection" to the network with no internet, else the browser cannot
reach 192.168.111.1; the browser then has no internet there, the page does not
need it. An iPhone or a computer usually keeps its internet alongside. The
password is random on the Heltecs (10 characters, made once; shown with a QR
code on the display) and `1234567890` on the XIAO (no display) until you set
your own on the page or with `wifi pass`; `wifi pass default` goes back, `wifi`
shows it. Mode `wifi mode auto|on|off`: on for 15 minutes after the start
(default), always, or off; the display menu, holding the button for 2 s on
boards without a display, or `wifi on` turns it on in any mode, and outside
mode `on` it turns off after 15 minutes with no device on the network and no
page open.

The updater can also join a phone's hotspot or home Wi-Fi (up to
3 saved networks; Settings > Wi-Fi networks on the page, `wifi scan`,
`wifi net add <name> [password]` with `%20` for a space, `wifi net rm <n>`)
while its own network stays up (on that network's channel). A phone or
computer there has the internet and the updater's page at the same time: open
it at the address on the display (menu > Wi-Fi sit, with a QR code) or at
`http://ldfu-xxxx.local` (mDNS; Android browsers often do not resolve it, use
the IP address). Through another network the page first asks for the
updater's Wi-Fi password (`auth <password>` over the WebSocket; nothing is
sent to it or accepted from it before; only the updater's own page may open
the WebSocket, `Origin` check); through the updater's own network it does not.
The Firmware tab then offers a board picker (boards of repeaters in range
first) and, for the board chosen, Download firmware / Download bootloader to
the updater from tools.meshcore.cz (download, size and SHA-256 check, unpack,
store). Set Wi-Fi after the start to always on (`wifi mode on`)
to keep the updater on the network. Event `wifi_sta`: `state`
(`off`, `none`, `connecting`, `up`, `failed`), `ssid`, `ip`, `rssi`, `host`,
`max`, `nets` (`ssid`, `fail`); saved passwords are never sent.

Updater update without USB (1.1.0+): the updater's page (Settings > Updater
update) or tools.meshcore.cz/ldfu over Bluetooth / USB uploads the
`-app.bin` straight into the updater (`put ota <size>`, `w`, `end`). It goes
into the second application partition; after the CRC32, the ESP-IDF image
check and the board mark (another board's file or a `merged.bin` is refused)
the updater restarts into it. Stored firmwares, history and settings stay; a
broken upload leaves the old version running. Through home Wi-Fi / a hotspot
the page also offers the stable version from the chosen source when it is
newer; since 1.2.2 it points to it: an arrow ↑ on the Settings tab, a short
notice at the top of the Update tab with **Show** (jumps to the card) and the
Updater update card outlined in blue. On the updater's own Wi-Fi there is no
internet, so the page cannot know. Writing the `-app.bin` with
esptool at 0x10000 afterwards also needs 8 KiB of `0xFF` at 0xE000 (otadata).
Update history (1.1.0+): the last 30 repeater updates (`history`, `hist`
events: time, repeater, firmware, result, duration, signal); the pages send
the time (`time <unix>`), on a joined network NTP sets it too. Since
1.2.0 the page downloads it as CSV (Info > Download CSV; `;` separated,
UTF-8).

The page also (1.2.0+): shows an estimate of the update duration on the
repeater card and in the confirmation (the median speed of the last successful
updates in the history, else about 45 kbps plus the erase; longer with a weak
signal); and, through another network, compares the stored files with the
site's offer (version from the file name; repeater firmware only of the same
series, `-meshcz-` for `cz`, `-ldfu.N` for `ldfu`, and board; the bootloader
by board; newer only). Stored files with a newer version are marked and
**Replace with newer** downloads and checks each one (size, SHA-256), stores
it and deletes the old one; without room for both the old one is deleted only
after a successful download, just before the new one is stored.

Tokens kept in the updater (1.2.0+, `token`, NVS, 16): tick **Keep the
token in the updater for this repeater** on its card, and the updater uses the
token whenever that repeater asks for one and none came (the updater's page,
tools / www.ldfu.eu, another phone or computer). The token of **Command for the
repeater** is kept for any repeater for 24 h. Tokens never leave the updater:
the page sees only whom they are for (Settings > Tokens in the updater).

Display menu (one button: short press = next item, held 1 s = choose): Wi-Fi
on/off, connect a phone (QR to join the network, then QR to open the page),
another network (hotspot, home Wi-Fi: name, address, QR of the page there),
Wi-Fi after the start, power 22/14/5 dBm, language, battery and info, forget
Bluetooth devices, power off. Battery voltage on the Heltec V4 and V3 (GPIO1, GPIO37
switches the divider, x5.42). Power off (menu, `off`, the page): deep sleep
with Wi-Fi, radio, front end and display off; the RST button starts it again.
Below 3.30 V for 30 s it powers off by itself.

Language (1.2.0+): the display and the updater's page speak **English,
Czech, Slovak, German or Polish**, one setting for both (kept in the updater; a change on the display
shows on the page at once and the other way round). A new updater starts in
English and asks at its first start: on the display (short press = next,
held 1 s = choose) and on the page (card **Language · Jazyk**). An updater
updated from 1.1.x keeps Czech and does not ask. Change it in the menu
(**Language**: short press = next, held = OK), with the language picker at
the top of the page (EN, CZ, SK, DE, PL), or with `lang en|cs|sk|de|pl` (answer `info`, which has `lang`, `lang_set` = false
until someone chooses, and `langs`). The display text has no diacritics (the
built-in font); the protocol (commands, JSON events) stays English. With an
older updater (1.1.x) the picker switches only the page in that browser. The
display texts are in `src/texts.h` (a line a text, a column a language); the
build checks that each fits its place on the display, is plain ASCII and has
the same `%` formats in every language.

Firmware source (1.2.0+): the setting `site` says where the updater's page
downloads repeater firmware, the LDFU bootloader and a new updater version
from, and which web it links to: `ldfu` = www.ldfu.eu (web tool www.ldfu.eu/tool,
MeshCore + LDFU), `cz` = tools.meshcore.cz (tools.meshcore.cz/ldfu, MeshCore
Czech). A new (fully flashed) updater starts with `ldfu`; one updated from an
older version (1.1.x) keeps `cz`. The web that flashes the
updater sets its own source; change it on the page (**Settings → Firmware
source**) or with `site ldfu|cz` (answer `info`, which has `site`). Where this
text says tools.meshcore.cz, that is `cz`; with `ldfu` it is www.ldfu.eu (lists
and files under `/files/<part>/`; when www.ldfu.eu cannot be reached the page
tries a backup address of the same website, since 1.2.1 also for a single file
whose download breaks off; updater 1.2.0 used ldfu.eu without www). Since 1.2.1
the help link (Info tab) opens the guides in the page's language and works even
before www.ldfu.eu answers.

## Display screens (Heltec V4)

Drawn by the updater's own display code of 1.2.0 (`src/display.cpp`), pixel by
pixel as on the 128×64 OLED; the repeaters, password and addresses are examples.
Shown in English here (the Czech section shows them in Czech), without
diacritics (the built-in font). The Heltec V3 shows the same; the XIAO has no
display (an optional OLED on D4/D5 works).

- **Status line:** Bluetooth (inverted = connected), USB (a minute after a
  command), frequency, power, Wi-Fi (inverted = a device is connected), stored
  firmwares.
- **Repeaters:** board, signal bars, dBm, seconds since heard and a mark: key =
  token required, round arrow = an interrupted transfer can be resumed, crossed
  circle = no valid firmware on the repeater, triangle = YomaMesh (Cold Boot
  warning).
- **Update:** board and ID of the repeater, firmware (first 21 characters of its name), percent, rate and
  time left, phase, signal both ways (↓ the repeater as the updater hears it,
  ↑ the updater as the repeater hears it). The result stays for a minute or
  until a press.

| After the start (2 s, PRG skips it) | Repeaters in range |
|---|---|
| ![After the start (2 s, PRG skips it)](docs/display/en/01-start.png) | ![Repeaters in range](docs/display/en/02-repeaters.png) |

| 1/3 Repeater erasing its memory | 2/3 Data transfer |
|---|---|
| ![1/3 Repeater erasing its memory](docs/display/en/03-erase.png) | ![2/3 Data transfer](docs/display/en/04-transfer.png) |

| 3/3 Image check | Done |
|---|---|
| ![3/3 Image check](docs/display/en/05-check.png) | ![Done](docs/display/en/06-done.png) |

| Menu | Menu scrolled down |
|---|---|
| ![Menu](docs/display/en/07-menu.png) | ![Menu scrolled down](docs/display/en/08-menu-scrolled.png) |

| Battery and info | Connect a phone 1/2: the updater's Wi-Fi |
|---|---|
| ![Battery and info](docs/display/en/09-info.png) | ![Connect a phone 1/2: the updater's Wi-Fi](docs/display/en/10-phone-wifi.png) |

| Connect a phone 2/2: the page | Wi-Fi network (hotspot, home Wi-Fi) |
|---|---|
| ![Connect a phone 2/2: the page](docs/display/en/11-phone-page.png) | ![Wi-Fi network (hotspot, home Wi-Fi)](docs/display/en/12-network.png) |

| Bluetooth pairing | Updater update without USB |
|---|---|
| ![Bluetooth pairing](docs/display/en/13-bluetooth-pin.png) | ![Updater update without USB](docs/display/en/14-updater-update.png) |

| Language (menu; a new updater also at its first start) | |
|---|---|
| ![Language](docs/display/en/15-language.png) | |

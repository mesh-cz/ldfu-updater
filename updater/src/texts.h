// LDFU updater: every text of the display, one row each:
//   X(name, max, English, Czech, Slovak, German, Polish)
// max: the most characters the place on the screen takes (6 px a character at
// size 1, 12 px at size 2; 21 a full line). A % format counts as one character:
// max is lower by what longer values need (a %s name, a 3-digit %d). The
// build stops (lang.cpp) when a text is longer than max, has a character
// outside ASCII (the display font has no diacritics: German ae/oe/ue/ss) or
// when the languages differ in their % formats. A new language: one more
// column here, in lang.h (lang::Id, LDFU_LANG_COLS) and in lang.cpp (codes,
// names).
#pragma once

#define LDFU_TEXTS(X) \
  /* board number without a known name */ \
  X(BOARD_N,          8,  "board %u", "deska %u", "doska %u", "Board %u", "plytka %u") \
  X(NO_NAME,         21,  "(no name)", "(bez nazvu)", "(bez nazvu)", "(ohne Namen)", "(bez nazwy)") \
  /* Bluetooth pairing */ \
  X(PAIR_TITLE,      19,  "Bluetooth pairing", "Parovani Bluetooth", "Parovanie Bluetooth", "Bluetooth-Kopplung", "Parowanie Bluetooth") \
  X(PAIR_PIN,        21,  "PIN for phone/PC:", "PIN do telefonu/PC:", "PIN do telefonu/PC:", "PIN fuer Handy/PC:", "PIN dla telefonu/PC:") \
  X(PAIR_FAILED,      8,  "FAILED", "SELHALO", "ZLYHALO", "FEHLER", "BLAD") \
  X(PAIR_FAIL1,      21,  "Wrong PIN or", "Spatny PIN nebo", "Nespravny PIN alebo", "Falscher PIN oder", "Zly PIN lub") \
  X(PAIR_FAIL2,      21,  "cancelled. Try again.", "zruseno. Zkus znovu.", "zrusene. Skus znova.", "abgebrochen. Erneut.", "anulowano. Sprobuj.") \
  /* menu items (20 characters next to the scroll bar) */ \
  X(IT_WIFI_OFF,     20,  "Wi-Fi: OFF", "Wi-Fi: VYP", "Wi-Fi: VYP", "WLAN: AUS", "Wi-Fi: WYL") \
  X(IT_WIFI_ON_MIN,  19,  "Wi-Fi: ON    %lu min", "Wi-Fi: ZAP   %lu min", "Wi-Fi: ZAP   %lu min", "WLAN: AN     %lu min", "Wi-Fi: WL    %lu min") \
  X(IT_WIFI_ON,      20,  "Wi-Fi: ON", "Wi-Fi: ZAP", "Wi-Fi: ZAP", "WLAN: AN", "Wi-Fi: WL") \
  X(IT_CONNECT,      20,  "Connect a phone", "Pripojit telefon", "Pripojit telefon", "Handy verbinden", "Polacz telefon") \
  X(IT_NET_UP,       20,  "Network: %s", "Sit: %s", "Siet: %s", "Netz: %s", "Siec: %s") \
  X(IT_NET_JOINING,  20,  "Network: joining", "Sit: pripojuji", "Siet: pripajam", "Netz: verbinde", "Siec: laczenie") \
  X(IT_NET_FAILED,   20,  "Network: failed", "Sit: nepripojeno", "Siet: nepripojene", "Netz: Fehler", "Siec: niepolaczono") \
  X(IT_NET_NONE,     20,  "Network: none", "Sit: zadna", "Siet: ziadna", "Netz: keins", "Siec: brak") \
  X(IT_NET_WIFI_OFF, 20,  "Network: Wi-Fi OFF", "Sit: Wi-Fi VYP", "Siet: Wi-Fi VYP", "Netz: WLAN AUS", "Siec: Wi-Fi WYL") \
  X(IT_MODE,         17,  "At start: %s", "Po startu: %s", "Po starte: %s", "Beim Start: %s", "Po starcie: %s") \
  X(MODE_ON,          6,  "on", "vzdy", "vzdy", "immer", "zawsze") \
  X(MODE_OFF,         6,  "off", "vyp", "vyp", "aus", "wyl") \
  X(MODE_AUTO,        6,  "auto", "auto", "auto", "auto", "auto") \
  X(IT_POWER,        19,  "Power: %d dBm", "Vykon: %d dBm", "Vykon: %d dBm", "Leistung: %d dBm", "Moc: %d dBm") \
  X(IT_LANG,         20,  "Language", "Jazyk / Language", "Jazyk / Language", "Sprache / Language", "Jezyk / Language") \
  X(IT_INFO,         20,  "Battery and info", "Baterie a info", "Bateria a info", "Akku und Info", "Bateria i info") \
  X(IT_FORGET,       20,  "BT: forget devices", "BT: zapomenout", "BT: zabudnut", "BT: vergessen", "BT: zapomnij") \
  X(IT_OFF,          20,  "Power off (sleep)", "Vypnout (uspat)", "Vypnut (uspat)", "Ausschalten (Ruhe)", "Wylacz (uspij)") \
  X(IT_BACK,         20,  "Back", "Zpet", "Spat", "Zurueck", "Wstecz") \
  /* connect a phone: next to a QR code (10 or 11 characters) */ \
  X(C1_TITLE,        10,  "1/2 Wi-Fi", "1/2 Wi-Fi", "1/2 Wi-Fi", "1/2 WLAN", "1/2 Wi-Fi") \
  X(PASSWORD,        10,  "Password:", "Heslo:", "Heslo:", "Passwort:", "Haslo:") \
  X(HINT_NEXT,       10,  "Short=next", "Kratce=dal", "Kratko=dal", "Kurz=vor", "Klik=dalej") \
  X(HINT_CLOSE,      10,  "Hold=close", "Drz=zavrit", "Drz=zavri", "Lang=zu", "Dlugo=zamk") \
  X(C2_TITLE,        11,  "2/2 Page", "2/2 Stranka", "2/2 Stranka", "2/2 Seite", "2/2 Strona") \
  X(C2_L1,           11,  "Scan it or", "Naskenuj,", "Naskenuj", "QR scannen", "Zeskanuj") \
  X(C2_L2,           11,  "type the", "nebo zadej", "alebo zadaj", "oder URL", "lub wpisz") \
  X(C2_L3,           11,  "address:", "adresu:", "adresu:", "eingeben:", "adres:") \
  /* another network (hotspot, home Wi-Fi) */ \
  X(NET_TITLE,       11,  "Wi-Fi net", "Wi-Fi sit", "Wi-Fi siet", "WLAN-Netz", "Siec Wi-Fi") \
  X(NET_PASS1,       11,  "Password as", "Heslo jako", "Heslo ako", "Passwort =", "Haslo jak") \
  X(NET_PASS2,       11,  "Wi-Fi LDFU", "Wi-Fi LDFU", "Wi-Fi LDFU", "WLAN LDFU", "Wi-Fi LDFU") \
  X(NET_JOINING,     21,  "Joining:", "Pripojuji k:", "Pripajam k:", "Verbinde mit:", "Lacze z:") \
  X(NET_FAILED1,     21,  "Not joined, trying", "Nepripojeno, zkusim", "Nepripojene, skusim", "Nicht verbunden,", "Nie polaczono,") \
  X(NET_FAILED2,     21,  "again shortly.", "znovu za chvili.", "znova o chvilu.", "neuer Versuch bald.", "ponowie za chwile.") \
  X(NET_NONE1,       21,  "No saved network.", "Zadna ulozena sit.", "Ziadna ulozena siet.", "Kein Netz hinterlegt.", "Brak zapisanej sieci.") \
  X(NET_NONE2,       21,  "Add one on the page,", "Pridej ji na strance", "Pridaj ju na stranke", "Auf der Seite unter", "Dodaj ja na stronie,") \
  X(NET_NONE3,       21,  "Settings tab.", "updateru: Nastaveni.", "updatera: Nastavenia.", "Einstellungen hinzu.", "karta Ustawienia.") \
  X(NET_WIFI_OFF,    21,  "Wi-Fi is off.", "Wi-Fi je vypnuta.", "Wi-Fi je vypnute.", "WLAN ist aus.", "Wi-Fi wylaczone.") \
  X(PRESS_BACK,      21,  "Press = back", "Stisk = zpet", "Stlac = spat", "Druecken = zurueck", "Nacisnij = wstecz") \
  /* battery and info */ \
  X(INFO_BATT,       18,  "Battery %u.%02u V  %d %%", "Baterie %u.%02u V  %d %%", "Bateria %u.%02u V  %d %%", "Akku %u.%02u V  %d %%", "Bateria %u.%02u V  %d %%") \
  X(INFO_NO_BATT,    21,  "Battery: none", "Baterie: neni", "Bateria: nie je", "Akku: keiner", "Bateria: brak") \
  X(INFO_NOT_READ,   21,  "Battery: not read", "Baterie: nemeri", "Bateria: nemeria", "Akku: nicht gemessen", "Bateria: brak pomiaru") \
  X(INFO_BT,         13,  "BT %s  %d pair.", "BT %s  %d sp.", "BT %s  %d sp.", "BT %s  %d gek.", "BT %s  %d sp.") \
  X(INFO_WIFI_OFF,   21,  "Wi-Fi off", "Wi-Fi vypnuta", "Wi-Fi vypnute", "WLAN aus", "Wi-Fi wylaczone") \
  X(INFO_WIFI_MIN,   20,  "Wi-Fi %d dev.  %lu min", "Wi-Fi %d zar.  %lu min", "Wi-Fi %d zar.  %lu min", "WLAN %d Ger.  %lu min", "Wi-Fi %d urz.  %lu min") \
  X(INFO_WIFI,       21,  "Wi-Fi %d dev.", "Wi-Fi %d zar.", "Wi-Fi %d zar.", "WLAN %d Ger.", "Wi-Fi %d urz.") \
  X(INFO_FW,         21,  "FW %d/%d  free %lu.%lu MB", "FW %d/%d  volno %lu.%lu MB", "FW %d/%d  volne %lu.%lu MB", "FW %d/%d  frei %lu.%lu MB", "FW %d/%d  wolne %lu.%lu MB") \
  /* questions: power off, forget Bluetooth devices */ \
  X(ASK_BACK,        21,  "Short = back", "Kratce = zpet", "Kratko = spat", "Kurz = zurueck", "Krotko = wstecz") \
  X(OFF1,            21,  "The updater sleeps", "Updater se uspi", "Updater sa uspi", "Der Updater schlaeft", "Updater zasnie") \
  X(OFF2,            21,  "(Wi-Fi, Bluetooth,", "(Wi-Fi, Bluetooth,", "(Wi-Fi, Bluetooth,", "(WLAN, Bluetooth,", "(Wi-Fi, Bluetooth,") \
  X(OFF3,            21,  "radio, display off).", "radio i displej vyp.)", "radio, displej vyp.)", "Funk, Display aus).", "radio i ekran wyl.)") \
  X(OFF_YES,         20,  "Hold 1 s = POWER OFF", "Podrz 1 s = VYPNOUT", "Podrz 1 s = VYPNUT", "Halte 1 s = AUS", "Trzymaj 1 s = WYLACZ") \
  X(FORGET1,         21,  "Deletes all paired", "Smaze vsechna", "Zmaze vsetky", "Loescht alle", "Usuwa wszystkie") \
  X(FORGET2,         21,  "devices (browsers,", "sparovana zarizeni", "sparovane zariadenia", "gekoppelten Geraete", "sparowane urzadzenia") \
  X(FORGET3,         21,  "PCs).", "(prohlizece, PC).", "(prehliadace, PC).", "(Browser, PCs).", "(przegladarki, PC).") \
  X(FORGET_YES,      20,  "Hold 1 s = DELETE", "Podrz 1 s = SMAZAT", "Podrz 1 s = ZMAZAT", "Halte 1 s = LOESCHEN", "Trzymaj 1 s = USUN") \
  /* language (the first start asks too): one line under the list */ \
  X(LANG_HINT,       21,  "Short=next  Hold=OK", "Kratce=dalsi Drz=OK", "Kratko=dalej Drz=OK", "Kurz=weiter Lang=OK", "Klik=dalej Dlugo=OK") \
  /* repeaters heard */ \
  X(IDLE_NONE,       21,  "No repeater yet.", "Zadny repeater.", "Ziadny repeater.", "Noch kein Repeater.", "Brak repeatera.") \
  X(IDLE_HINT,       21,  "On the repeater run", "Na repeateru zadej", "Na repeateri zadaj", "Auf dem Repeater:", "Na repeaterze wpisz") \
  /* an update */ \
  X(RES_DONE,         8,  "DONE", "HOTOVO", "HOTOVO", "FERTIG", "GOTOWE") \
  X(RES_ERROR,        8,  "ERROR", "CHYBA", "CHYBA", "FEHLER", "BLAD") \
  X(LEFT,            19,  "left %lu:%02lu", "zbyva %lu:%02lu", "zostava %lu:%02lu", "noch %lu:%02lu", "zostalo %lu:%02lu") \
  X(ST_ERASE,        20,  "1/3 Erasing ~%lu s", "1/3 Mazani ~%lu s", "1/3 Mazanie ~%lu s", "1/3 Loeschen ~%lu s", "1/3 Kasowanie ~%lu s") \
  X(ST_DATA,         21,  "2/3 Sending data", "2/3 Prenos dat", "2/3 Prenos dat", "2/3 Datenuebertragung", "2/3 Przesyl danych") \
  X(ST_FINISH,       21,  "3/3 Checking image", "3/3 Kontrola obrazu", "3/3 Kontrola obrazu", "3/3 Abbild pruefen", "3/3 Kontrola obrazu") \
  X(ST_CONNECT,      21,  "Connecting...", "Spojeni...", "Spojenie...", "Verbinde...", "Laczenie...") \
  X(OTA_NAME,        21,  "Updater firmware", "Firmware updateru", "Firmver updatera", "Updater-Firmware", "Firmware updatera") \
  X(OTA_STAGE,       21,  "Updating the updater", "Aktualizace updateru", "Aktualizacia updatera", "Updater-Update", "Aktualizacja updatera") \
  /* power off */ \
  X(OFF_LOW,         21,  "Low battery", "Slaba baterie", "Slaba bateria", "Akku schwach", "Slaba bateria") \
  X(OFF_NOW,         21,  "Powering off...", "Vypinam...", "Vypinam...", "Schalte aus...", "Wylaczanie...") \
  X(OFF_TURN_ON,     21,  "Turn on with button", "Zapnete tlacitkem", "Zapnite tlacidlom", "Einschalten: Taste", "Wlacz przyciskiem") \
  X(OFF_NEXT_PRG,    14,  "(next to PRG)", "(vedle PRG)", "(vedla PRG)", "(neben PRG)", "(obok PRG)") \
  X(OFF_CHARGE,      21,  "Charge the battery.", "Nabijte baterii.", "Nabite bateriu.", "Akku aufladen.", "Naladuj baterie.") \
  X(OFF_DARK1,       21,  "Display goes dark", "Displej za 3 s", "Displej o 3 s", "Display aus", "Ekran zgasnie") \
  X(OFF_DARK2,       21,  "in 3 s.", "zhasne.", "zhasne.", "in 3 s.", "za 3 s.") \
  /* results of an update (2 lines after a success, 3 after an error) */ \
  X(R_ACCEPTED,      42,  "Firmware accepted, the repeater starts.", "Firmware prijat, repeater startuje.", "Firmver prijaty, repeater startuje.", "Firmware angenommen, Repeater startet.", "Firmware przyjety, repeater startuje.") \
  X(R_SILENT,        42,  "Repeater is silent: probably updated.", "Repeater mlci, nejspis aktualizovan.", "Repeater mlci, asi aktualizovany.", "Repeater still, wohl aktualisiert.", "Repeater milczy, zapewne gotowy.") \
  X(R_REJECTED,      63,  "Repeater rejected the image (it still beacons).", "Repeater neprijal obraz (stale vysila beacon).", "Repeater neprijal obraz (stale vysiela beacon).", "Repeater lehnte das Abbild ab (sendet noch Beacon).", "Repeater odrzucil obraz (nadal nadaje beacon).") \
  X(R_CANCELLED,     63,  "Cancelled.", "Zruseno.", "Zrusene.", "Abgebrochen.", "Anulowano.") \
  X(R_NO_START,      63,  "Repeater does not answer (START).", "Repeater neodpovida (START).", "Repeater neodpoveda (START).", "Repeater antwortet nicht (START).", "Repeater nie odpowiada (START).") \
  X(R_NO_ERASE,      63,  "No answer after the erase.", "Repeater neodpovida po mazani.", "Repeater neodpoveda po mazani.", "Keine Antwort nach dem Loeschen.", "Brak odpowiedzi po kasowaniu.") \
  X(R_LOST,          63,  "Connection lost (60 s without an ack).", "Spojeni ztraceno (60 s bez potvrzeni).", "Spojenie stratene (60 s bez potvrdenia).", "Verbindung verloren (60 s ohne Bestaetigung).", "Polaczenie utracone (60 s bez potwierdzenia).") \
  X(R_BAD_TOKEN,     63,  "Wrong token.", "Spatny token.", "Nespravny token.", "Falscher Token.", "Zly token.") \
  X(R_BAD_CRC,       63,  "Image CRC error.", "Chyba CRC obrazu.", "Chyba CRC obrazu.", "CRC-Fehler im Abbild.", "Blad CRC obrazu.") \
  X(R_INVALID,       63,  "Invalid image for this board.", "Neplatny obraz pro tuto desku.", "Neplatny obraz pre tuto dosku.", "Ungueltiges Abbild fuer dieses Board.", "Nieprawidlowy obraz dla tej plytki.") \
  X(R_TOO_LARGE,     63,  "Firmware is too large.", "Firmware je moc velky.", "Firmver je prilis velky.", "Firmware ist zu gross.", "Firmware jest za duzy.") \
  X(R_NO_FW,         63,  "Firmware is not in the updater.", "Firmware neni v updateru.", "Firmver nie je v updateri.", "Firmware ist nicht im Updater.", "Brak firmware w updaterze.") \
  X(R_RESTART,       42,  "Written, the updater restarts.", "Zapsano, updater se restartuje.", "Zapisane, updater sa restartuje.", "Geschrieben, Updater startet neu.", "Zapisano, updater sie restartuje.") \
  X(R_FILE_CRC,      63,  "File CRC error.", "Chyba CRC souboru.", "Chyba CRC suboru.", "CRC-Fehler der Datei.", "Blad CRC pliku.") \
  X(R_FILE_PART,     63,  "The file is incomplete.", "Soubor neprisel cely.", "Subor neprisiel cely.", "Datei unvollstaendig.", "Plik jest niekompletny.") \
  X(R_NOT_UPDATER,   63,  "Not an updater for this board.", "Soubor neni updater pro tuto desku.", "Subor nie je updater pre tuto dosku.", "Keine Updater-Datei fuer dieses Board.", "Plik nie jest updaterem dla tej plytki.") \
  X(R_NOT_APP,       63,  "Wrong file: use the -app.bin.", "Spatny soubor: pouzijte -app.bin.", "Nespravny subor: pouzite -app.bin.", "Falsche Datei: -app.bin verwenden.", "Zly plik: uzyj -app.bin.")

> **Historická studie přímého řízení motorů.** Aktuální varianta zachovává Mega
> a spíná jeho napájení přes relé. Použij [aktuální zapojení 07](07-esp32-rele-pred-mega.md).
> Původní měnič Mega neseřizuj podle této studie na 5 V.

# Návrh softwarové architektury a webového rozhraní

> **Historický návrh, před zahájením implementace.** Arduino ukázky
> (`Preferences`, `ESPAsyncWebServer`, `ledcSetup`) se v novém projektu nepoužívají.
> Platí nový [návrh ESP-IDF a plán vývoje](06-plan-esp-idf-a-web.md),
> [aktuální zapojení](02-hardware-a-zapojeni-esp32s3.md) a [README firmware](../firmware/README.md).
> Frekvence 50 Hz níže není ověřená shoda s původním Mega; první sestavení
> má nastavitelných 490 Hz. Skutečné Fio a časový rozvrh jsou další etapa.

Tento dokument definuje softwarovou architekturu firmware pro **ESP32-S3**, popisuje stavový automat řízení, asynchronní komunikaci s Fio bankou, ukládání konfigurace do paměti NVS a návrh moderního responzivního webového rozhraní.

---

## 1. Celková softwarová architektura (FreeRTOS)

Procesor ESP32-S3 disponuje dvěma jádry **Xtensa LX7** taktovanými na $240\text{ MHz}$. Pro maximální stabilitu a vyloučení vlivu síťových prodlev na plynulost chodu motorů rozdělíme zátěž mezi obě jádra:

```mermaid
flowchart TD
    subgraph Core 0: Síťové služby a integrace
        WiFi[Wi-Fi spojení / Auto-reconnect]
        NTP[NTP Synchronizace reálného času]
        WebSrv[Async Web Server + WebSockets]
        FioTask[Fio API Poller Task<br/>Každých 45-60 s HTTPS dotaz]
    end

    subgraph Core 1: Deterministické řízení motorů
        StateEngine[Stavový automat betlému<br/>IDLE / PERIODIC / DONATION]
        MotorCtrl[Motor Sequencer<br/>Odpočty pro 8 motorů]
        LEDC[Hardwarové LEDC PWM generátory<br/>8 kanálů @ 50 Hz]
    end

    subgraph Paměť NVS (Flash)
        Prefs[(Preferences NVS<br/>Konfigurace motorů, token, časy)]
    end

    FioTask -->|Předání nového daru přes Queue| StateEngine
    WebSrv <-->|Čtení a zápis nastavení| Prefs
    Prefs -->|Načtení při startu| MotorCtrl
    StateEngine --> MotorCtrl
    MotorCtrl --> LEDC
    MotorCtrl -.->|Živá telemetrie přes WebSockets| WebSrv
```

### 1.1 Rozdělení úloh mezi jádra:
* **Jádro 0 (Networking & Cloud):**
  * **Wi-Fi Manager:** automatické připojení na místní Wi-Fi. Pokud síť není dostupná, spustí vlastní přístupový bod (AP `Betlem-AP`) s captive portálem pro zadání přihlašovacích údajů.
  * **NTP klient:** stahuje přesný reálný čas z internetu (`pool.ntp.org`), což umožňuje např. noční klidový režim (betlém se netočí v noci).
  * **Asynchronní webový server (`ESPAsyncWebServer`):** obsluhuje HTML5/JS aplikaci a poskytuje WebSocket kanál pro živý přenos stavů motorů do prohlížeče.
  * **Úloha `fioPollerTask`:** samostatné vlákno FreeRTOS, které se každých 45–60 s dotazuje Fio API.
* **Jádro 1 (Real-time Motor Control):**
  * Zcela oddělené od sítě.
  * Každou sekundu aktualizuje stavové registry motorů, přepíná fáze a nastavuje hardwarové registry PWM periférie LEDC.

---

## 2. Režimy provozu a stavový automat

Původní firmware běžel nepřetržitě v nekonečné smyčce. Nové řešení zavádí 4 provozní režimy:

```mermaid
stateDiagram-v2
    [*] --> Standby: Zapnutí systému
    Standby --> PeriodicDemo: Uplynul interval (např. 15 min) v otevírací době
    PeriodicDemo --> Standby: Konec ukázky (např. po 20 s)
    
    Standby --> DonationRun: Zjištěn nový dar z Fio API
    PeriodicDemo --> DonationRun: Zjištěn nový dar (přerušení ukázky)
    DonationRun --> Standby: Vyčerpán čas daru (např. 120 s)
    
    Standby --> ManualMode: Požadavek z Web UI (testování)
    ManualMode --> Standby: Ukončení manuálního testu
```

1. **`STANDBY` (Klidový režim):**
   * Všechny motory jsou zastaveny.
   * Scéna je volitelně decentně nasvícena LED páskem.
   * Odpočítává se čas do další periodické ukázky.
2. **`PERIODIC_DEMO` (Krátká ukázka pro kolemjdoucí):**
   * Spouští se automaticky jednou za nastavený interval (např. každých 15 minut na 20 sekund).
   * Běží pouze v nastavených otevíracích hodinách (např. 09:00 – 19:00). Mimo tuto dobu je systém v nočním klidu.
3. **`DONATION_RUN` (Odměna za příspěvek):**
   * Má nejvyšší prioritu. Pokud běží běžná ukázka, okamžitě ji přepne do režimu daru.
   * Spustí plný pohyb scény na delší dobu (např. 2 až 5 minut podle výše daru).
   * Na webovém rozhraní se zobrazí poděkování dárci.
4. **`MANUAL_OVERRIDE` (Servisní režim z Web UI):**
   * Umožňuje z telefonu jednotlivě roztočit kterýkoli z 8 motorů pro kontrolu mechaniky a nastavení převodů.

---

## 3. Ukládání konfigurace do paměti NVS (`Preferences`)

Původní kód ukládal parametry na pevnou adresu v EEPROM mikrokontroléru ATmega2560. ESP32-S3 využívá moderní subsystém **Preferences (NVS - Non-Volatile Storage)** integrovaný v flash paměti.

### Ukládané parametry:
```cpp
#include <Preferences.h>
Preferences prefs;

// Ukázka inicializace a uložení
void ulozNastaveniMotoru(byte m, byte p1, byte r1, byte s1, byte c1, byte p2, byte r2, byte s2, byte c2) {
    prefs.begin("motors", false);
    char klic[16];
    snprintf(klic, sizeof(klic), "m%d_cfg", m);
    uint32_t val1 = ((uint32_t)p1 << 24) | ((uint32_t)r1 << 16) | ((uint32_t)s1 << 8) | c1;
    uint32_t val2 = ((uint32_t)p2 << 24) | ((uint32_t)r2 << 16) | ((uint32_t)s2 << 8) | c2;
    prefs.putUInt((String(klic) + "A").c_str(), val1);
    prefs.putUInt((String(klic) + "B").c_str(), val2);
    prefs.end();
}
```

Ukládají se také:
* `fio_token` (řetězec 64 znaků)
* `demo_interval_min` (např. 15 minut)
* `demo_duration_sec` (např. 25 sekund)
* `donation_base_sec` (např. 120 sekund)
* `night_start_hour` a `night_end_hour` (např. 20 a 8)

---

## 4. Implementace klíčových částí firmware

### 4.1 Nastavení nízkofrekvenčního PWM (LEDC)
```cpp
#define PWM_FREQ 50          // 50 Hz nízká frekvence pro motory JGB37
#define PWM_RES  8           // 8-bitové rozlišení (0 až 255)

const byte pwmPins[8] = {4, 7, 10, 13, 16, 21, 1, 41};

void setupPWM() {
    for (int i = 0; i < 8; i++) {
        // Alokace hardwarového LEDC kanálu 0..7
        ledcSetup(i, PWM_FREQ, PWM_RES);
        ledcAttachPin(pwmPins[i], i);
        ledcWrite(i, 0); // Vypnuto
    }
}

void nastavRychlost(int motorId, int rychlostProcenta) {
    if (rychlostProcenta <= 0) {
        ledcWrite(motorId, 0);
    } else {
        // Mapování 0-99 % na střídu 80-255 (MIN_PWM = 80 pro rozběh)
        int duty = map(rychlostProcenta, 1, 99, 80, 255);
        ledcWrite(motorId, duty);
    }
}
```

### 4.2 Dotazování Fio API přes HTTPS (`fioPollerTask`)
```cpp
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

void fioPollerTask(void *pvParameters) {
    const char* token = "VAS_64_MISTNY_FIO_TOKEN";
    String url = "https://fioapi.fio.cz/ib_api/rest/last/" + String(token) + "/transactions.json";
    
    WiFiClientSecure client;
    client.setInsecure(); // Pro jednoduchost, nebo lze nahrát kořenový certifikát Fio banky

    while (true) {
        if (WiFi.status() == WL_CONNECTED) {
            HTTPClient https;
            if (https.begin(client, url)) {
                int httpCode = https.GET();
                if (httpCode == HTTP_CODE_OK) {
                    String payload = https.getString();
                    DynamicJsonDocument doc(8192);
                    DeserializationError err = deserializeJson(doc, payload);
                    
                    if (!err) {
                        JsonArray trans = doc["accountStatement"]["transactionList"]["transaction"].as<JsonArray>();
                        for (JsonObject t : trans) {
                            float objem = t["column1"]["value"].as<float>();
                            if (objem > 0) {
                                String darce = t["column10"]["value"].as<String>();
                                String zprava = t["column16"]["value"].as<String>();
                                
                                Serial.printf("Prijat dar %.2f Kc od: %s\n", objem, darce.c_str());
                                
                                // Odeslání požadavku na roztočení betlému do Core 1
                                aktivujBehZaDar(objem, darce, zprava);
                            }
                        }
                    }
                }
                https.end();
            }
        }
        // Zákonná minimální pauza je 30 s, bezpečně volíme 50 sekund
        vTaskDelay(pdMS_TO_TICKS(50000));
    }
}
```

---

## 5. Návrh moderního responzivního Webového rozhraní (Web UI)

Webové rozhraní je uloženo přímo ve flash paměti ESP32-S3 (v souborovém systému **LittleFS**). Využívá moderní minimalistický design s HTML5, CSS (Tailwind nebo čisté CSS) a JavaScriptem, který funguje okamžitě na jakémkoli smartphonu, tabletu i počítači.

### 5.1 Hlavní obrazovka (Dashboard)
* **Karta aktuálního stavu:**
  * Velký indikátor: `KLIDOVÝ STAV` / `UKÁZKA (zbývá 14 s)` / `DAR OD: Jan Novák (zbývá 108 s)`.
  * Celkový počet odbavených ukázek a celková vybraná částka v daný den.
* **Živý stav všech 8 motorů:**
  * 8 vizuálních ukazatelů (jeden pro každý motor).
  * Zobrazení: název scény (např. *Kovář*, *Mlýnské kolo*, *Pastýři*, *Anděl*), směr rotace, střída a odpočet fází v sekundách (aktualizováno v reálném čase přes WebSockets).
* **Rychlé ovládání:**
  * Tlačítko `Spustit ukázku hned` (pro obsluhu betlému).
  * Tlačítko `Okamžitý Stop` (bezpečnostní zastavení).
  * Tlačítko `Simulovat dar 50 Kč` (pro otestování chování bez nutnosti posílat reálné peníze na účet).

### 5.2 Obrazovka konfigurace motorů
* Místo složitého vyklikávání na displeji má uživatel pro každý motor přehledný formulář:
  * **Fáze 1:** Posuvník Pauza ($0–99\text{ s}$), posuvník Rychlost ($0–99\text{ \%}$), přepínač Směr ($<$, $>$, $-$), posuvník Čas běhu ($0–99\text{ s}$).
  * **Fáze 2:** Posuvník Pauza, Rychlost, Směr, Čas běhu.
  * Tlačítko `Otestovat tento motor` (roztočí motor na 5 sekund pro ověření).
  * Tlačítko `Uložit do paměti`.

### 5.3 Obrazovka nastavení systému a Fio banky
* **Pole pro Fio API Token** (skrytý řetězec s možností zobrazení).
* **Tlačítko „Test spojení s Fio bankou“:** okamžitě ověří platnost tokenu a vypíše zůstatek účtu a poslední transakci.
* **Časový harmonogram ukázek:**
  * Perioda automatické ukázky (např. každých $15\text{ minut}$).
  * Doba trvání ukázky (např. $20\text{ sekund}$).
  * Nastavení nočního klidu (od kdy do kdy se betlém automaticky nespouští).
* **Konfigurace odměny za dar:**
  * Přepínač: Fixní doba vs. Dynamická doba podle výše daru.
  * Přepočítací koeficient (např. 1 Kč = 2 sekundy chodu).

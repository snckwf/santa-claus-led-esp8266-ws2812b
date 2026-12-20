/*
  ============================================================================
  Babbo Natale luminoso 50 cm - firmware
  Progetto : Babbo Natale luminoso 50 cm - www.emgi.it
  Ultima modifica: 20/12/2026
  Scheda   : Wemos D1 mini (ESP8266)   FQBN: esp8266:esp8266:d1_mini
             Flash 4MB (FS:2MB OTA:~1019KB) - impostazione predefinita
  Librerie : NeoPixelBus by Makuna, PubSubClient, ArduinoJson 7, LittleFS, ArduinoOTA,
             ESP8266WebServer, ESP8266mDNS (del core)
  PAGINA WEB: http://<IP>/ e http://babbo-natale.local/  (porta 80, nessun login: rete di casa)
             GET /api/stato (JSON)   POST /api/set (JSON con i campi da cambiare)
  ----------------------------------------------------------------------------
  COLLEGAMENTI
   D1 mini RX (GPIO3) -> 74HCT125 1A (pin 2); 1OE (pin 1) a GND; VCC (pin 14) +5 V; GND (pin 7)
                         1Y (pin 3) -> resistenza 330 ohm -> DIN del LED 1
                         ingressi non usati 2A/3A/4A (pin 5, 9, 12) a GND, 2OE/3OE/4OE (pin 4, 10, 13) a +5 V
   D1 mini D5 (GPIO14) -> pulsante momentaneo -> GND   (INPUT_PULLUP interno)
   D1 mini D4 (GPIO2)  -> TX di debug (Serial1, 115200) - solo se DEBUG_SERIALE = 1
   D1 mini 5V          -> +5 V dall'alimentatore 230 V -> 5 V 4 A nello scarpone, condensatore 1000 uF tra +5 V e GND
   GND comune tra alimentatore, D1 mini, 74HCT125 e LED.
  ----------------------------------------------------------------------------
  PERCHE' GPIO3 (RX): con il metodo DMA (I2S) di NeoPixelBus i dati dei LED escono
  in hardware SOLO da GPIO3. Il WiFi non interrompe piu' la trasmissione (niente
  sfarfallio, nessun interrupt disattivato). La seriale UART0 non si usa in ricezione
  (il pin e' occupato): niente Serial.begin(); il debug va su Serial1 (GPIO2, solo TX).
  Per caricare via USB non serve scollegare nulla (il 74HCT125 ha ingresso ad alta impedenza).
  ----------------------------------------------------------------------------
  SEMPRE ACCESO: niente on/off. I comandi OFF (Home Assistant, pagina web) sono ignorati e la luce
            resta ON. Luminosita', colore e zone restano regolabili.
  CICLO AUTOMATICO: all'accensione (e a ogni riavvio) gli effetti si alternano in ordine, CICLO_MS (10 s)
            ciascuno, all'infinito; a ogni cambio lo stato dell'effetto riparte da zero.
  PULSANTE: ogni pressione esce dal ciclo e passa all'effetto successivo, che resta fisso; dopo l'ultimo
            effetto si torna a "Ciclo automatico". L'effetto scelto NON viene salvato.
  LIMITE DI CORRENTE: la luminosita' 100 % corrisponde all'80 % del bianco pieno
            (49 LED x 60 mA x 0,8 = 2,35 A max) -> alimentatore 5 V 4 A con margine.
  ============================================================================
*/

#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <NeoPixelBus.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include "secrets.h"
#include "pagina_web.h"

// ------------------------------- CONFIGURAZIONE ------------------------------
#define FW_VERSION       "1.3.0"
#define DEVICE_ID        "babbo_natale"            // topic e unique_id
#define DEVICE_NAME      "Babbo Natale"
#define DEVICE_MODEL     "Babbo Natale 50 cm WS2812B"
#define HOSTNAME         "babbo-natale"            // rete e OTA
#define DISCOVERY_PREFIX "homeassistant"

#define DEBUG_SERIALE    0      // 1 = messaggi su Serial1 (GPIO2/D4, 115200); il LED blu del D1 mini lampeggia

const uint16_t NUM_LEDS        = 49;
const uint8_t  PIN_PULSANTE    = 14;    // D5
const uint8_t  LIMITE_BIANCO   = 204;   // 80 % di 255: tetto di luminosita' (limite di corrente)

const uint32_t FRAME_MS          = 20;     // 50 fotogrammi/s per gli effetti
const uint32_t SALVA_RITARDO_MS  = 10000;  // salva lo stato 10 s dopo l'ultima modifica
const uint32_t DIAG_MS           = 60000;  // diagnostica ogni 60 s
const uint32_t MQTT_RIPROVA_MS   = 5000;
const uint32_t WIFI_RIPROVA_MS   = 30000;
const uint32_t DEBOUNCE_MS       = 25;
const uint32_t FRAME_VELOCE_MS   = 10;     // strobo e crescendo: 100 fotogrammi/s (lampi da 30 ms, 15 Hz)
const uint32_t CICLO_MS          = 10000;  // "Ciclo automatico": durata di ogni effetto

// --- Effetto "Dal basso all'alto" (v1.2.0) ---
const uint16_t SALITA_ALTEZZA_MM = 500;    // dagli scarponi (0) al pompon
const uint16_t SALITA_SFUMA_MM   = 40;     // larghezza del bordo sfumato del fronte
const uint32_t SALITA_SU_MS      = 3000;   // il fronte sale in 3 s
const uint32_t SALITA_PIENO_MS   = 2000;   // tutto acceso in cima
const uint32_t SALITA_GIU_MS     = 3000;   // si spegne dal basso verso l'alto
const uint32_t SALITA_BUIO_MS    = 500;    // pausa al buio prima di ripartire

// --- Effetto "Strobo casuale" (v1.2.0) ---
const uint16_t STROBO_LAMPO_MIN_MS = 30,  STROBO_LAMPO_MAX_MS = 50;    // durata di un lampo
const uint16_t STROBO_PAUSA_MIN_MS = 40,  STROBO_PAUSA_MAX_MS = 250;   // intervallo tra due scatti
const uint8_t  STROBO_LED_MIN      = 1,   STROBO_LED_MAX      = 4;     // LED per scatto

// --- Effetto "Crescendo" (v1.2.0) ---
const uint32_t CRESC_TESTA_MS  = 5000;     // a. solo barba + viso + cappello (LED 30-49)
const uint32_t CRESC_LAMPO_MS  = 6000;     // b. bordi (LED 1-29) lampeggiano sempre piu' veloci, testa fissa
const float    CRESC_HZ_INIZIO = 1.0f;     //    frequenza all'inizio della fase b
const float    CRESC_HZ_FINE   = 15.0f;    //    frequenza alla fine della fase b
const uint32_t CRESC_TUTTO_MS  = 5000;     // c. tutto acceso fisso, poi riparte da a.

// Altezza di ogni LED in mm da sotto gli scarponi (indice 0 = LED 1), dalle posizioni reali di staffe e clip
// calcolate sul modello montato (vedi la guida di montaggio). Correggere qui dopo il montaggio, misurando i LED col metro.
const uint16_t ALTEZZA_LED[49] PROGMEM = {
   73,  88,  94,  73,  86,                 // 1- 5 risvolto scarpone dx
   70,  85,  94,  85,                      // 6- 9 risvolto scarpone sx
  141, 146, 156, 158, 159, 162, 161, 156, 166, 152, 153, // 10-20 bordo inferiore
  271, 260,                                // 21-22 bordo frontale sx
  279, 304,                                // 23-24 polsino sx
  356, 361, 369,                           // 25-27 bordo frontale dx + colletto
  285, 238,                                // 28-29 polsino dx
  355, 338, 320, 322, 322, 355, 378, 378, 393, // 30-38 barba + baffi
  447, 464, 446,                           // 39-41 testa (dietro il viso)
  451, 434, 424, 415, 386, 396, 426, 431   // 42-49 risvolto cappello + sopracciglia
};

// Zone dei LED (indice 0 = LED 1 della catena, ordine della scheda progetto)
//  LED  1- 5 risvolto scarpone dx    LED  6- 9 risvolto scarpone sx   LED 10-20 bordo inferiore
//  LED 21-22 bordo frontale sx       LED 23-24 polsino sx             LED 25-27 bordo frontale dx + colletto
//  LED 28-29 polsino dx              LED 30-38 barba + baffi          LED 39-41 testa (dietro il viso)
//  LED 42-49 risvolto cappello + sopracciglia
const uint16_t BORDI_DA = 0,  BORDI_A = 28;     // zona "Bordi"  (LED 1-29)
const uint16_t BARBA_DA = 29, BARBA_A = 37;     // barba + baffi  (LED 30-38)
const uint16_t TESTA_DA = 38, TESTA_A = 40;     // testa          (LED 39-41)
const uint16_t CAPP_DA  = 41, CAPP_A  = 48;     // zona "Cappello" (LED 42-49)
// zona "Barba" per Home Assistant = barba + baffi + testa (LED 30-41)

enum Zona : uint8_t { Z_BORDI = 0, Z_BARBA = 1, Z_CAPPELLO = 2, N_ZONE = 3 };
const char* const ZONA_ID[N_ZONE]   = { "zona_bordi", "zona_barba", "zona_cappello" };
const char* const ZONA_NOME[N_ZONE] = { "Zona bordi", "Zona barba e viso", "Zona cappello" };

const char* const EFFETTI[] = { "Statico", "Fuoco del camino", "Respiro", "Arcobaleno",
                                "Scintillio", "Neve", "Barba bianca",
                                "Dal basso all'alto", "Strobo casuale", "Crescendo" };
// ordine del ciclo automatico e del pulsante (l'effetto non e' piu' salvato in /stato.json)
enum Effetto : uint8_t { E_STATICO, E_FUOCO, E_RESPIRO, E_ARCOBALENO, E_SCINTILLIO, E_NEVE, E_BARBA,
                         E_SALITA, E_STROBO, E_CRESCENDO, N_EFFETTI };
// voce in piu' nella lista di Home Assistant e della pagina web (non e' un effetto: alterna gli altri)
const char* const NOME_CICLO = "Ciclo automatico";

// ------------------------------- TOPIC MQTT ----------------------------------
const char* T_STATUS     = DEVICE_ID "/status";
const char* T_LUCE_STATO = DEVICE_ID "/luce/state";
const char* T_LUCE_SET   = DEVICE_ID "/luce/set";
const char* T_DIAG       = DEVICE_ID "/diag";
const char* T_HA_STATUS  = DISCOVERY_PREFIX "/status";

// ------------------------------- DEBUG ---------------------------------------
#if DEBUG_SERIALE
  #define DBG(...)   Serial1.printf(__VA_ARGS__)
#else
  #define DBG(...)   do {} while (0)
#endif

// ------------------------------- OGGETTI -------------------------------------
// Metodo DMA: il pin passato e' ignorato, l'uscita e' sempre GPIO3 (RX).
NeoPixelBus<NeoGrbFeature, NeoEsp8266Dma800KbpsMethod> strip(NUM_LEDS);
WiFiClient   wifiClient;
PubSubClient mqtt(wifiClient);
ESP8266WebServer web(80);

// ------------------------------- STATO ---------------------------------------
// sempre acceso: nessun campo on/off. effetto = effetto mostrato ora (anche durante il ciclo)
struct Stato {
  uint8_t r = 255, g = 40, b = 20;      // colore (rosso natalizio)
  uint8_t luminosita  = 255;            // 0-255 come Home Assistant (255 = 80 % reale)
  uint8_t effetto     = E_STATICO;      // non salvato
  bool    ciclo       = true;           // "Ciclo automatico" attivo (non salvato: all'avvio sempre true)
  bool    zona[N_ZONE] = { true, true, true };
} st;

uint32_t inizioPasso         = 0;       // ciclo: istante in cui e' partito l'effetto corrente
bool     salvataggioPendente = false;
uint32_t ultimaModifica      = 0;
bool     ridisegna           = true;    // per l'effetto statico: ridisegna solo se cambia qualcosa

uint32_t ultimoFrame = 0, ultimaDiag = 0, ultimoMqttTent = 0, ultimoWifiTent = 0;
bool     otaAvviato = false, wifiEraConnesso = false;
uint64_t uptimeMs = 0; uint32_t uptimeUltimo = 0;

// variabili degli effetti
uint8_t  fuocoAtt[NUM_LEDS], fuocoObj[NUM_LEDS];
float    scintilla[NUM_LEDS];
struct Fiocco { float pos; float vel; bool attivo; };
Fiocco   fiocchi[6];

// ------------------------------- UTILITA' ------------------------------------
Zona zonaDelLed(uint16_t i) {
  if (i <= BORDI_A) return Z_BORDI;
  if (i <= TESTA_A) return Z_BARBA;
  return Z_CAPPELLO;
}

// indice dell'effetto; N_EFFETTI = "Ciclo automatico"; 255 = sconosciuto
uint8_t indiceEffetto(const char* nome) {
  for (uint8_t i = 0; i < N_EFFETTI; i++) if (strcmp(nome, EFFETTI[i]) == 0) return i;
  if (strcmp(nome, NOME_CICLO) == 0) return N_EFFETTI;
  return 255;
}

// voce selezionata in HA / pagina web: "Ciclo automatico" oppure il nome dell'effetto fisso
const char* modalita() { return st.ciclo ? NOME_CICLO : EFFETTI[st.effetto]; }

// avvia il ciclo dal primo effetto
void avviaCiclo() {
  st.ciclo = true;
  st.effetto = E_STATICO;
  inizioPasso = millis();
}

// effetto fisso (esce dal ciclo)
void effettoFisso(uint8_t e) {
  st.ciclo = false;
  st.effetto = e;
}

// scala un canale per luminosita' utente e tetto dell'80 %
inline uint8_t scala(uint16_t v, uint8_t lum) {
  return (uint8_t)((uint32_t)v * lum * LIMITE_BIANCO / (255UL * 255UL));
}

RgbColor ruota(uint8_t pos) {               // ruota dei colori 0-255
  pos = 255 - pos;
  if (pos < 85)  return RgbColor(255 - pos * 3, 0, pos * 3);
  if (pos < 170) { pos -= 85; return RgbColor(0, pos * 3, 255 - pos * 3); }
  pos -= 170;    return RgbColor(pos * 3, 255 - pos * 3, 0);
}

void segnaModifica(bool salva) {
  if (salva) {                          // solo colore, luminosita' e zone vanno in flash
    salvataggioPendente = true;
    ultimaModifica = millis();
  }
  ridisegna = true;
}

// ------------------------------- SALVATAGGIO ---------------------------------
void caricaStato() {
  File f = LittleFS.open("/stato.json", "r");
  if (!f) { DBG("Nessuno stato salvato, uso i valori iniziali\n"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, f) == DeserializationError::Ok) {
    // "on" ed "eff" dei file vecchi (firmware precedenti) sono ignorati: sempre acceso, sempre in ciclo
    st.r          = doc["r"]   | st.r;
    st.g          = doc["g"]   | st.g;
    st.b          = doc["b"]   | st.b;
    st.luminosita = doc["bri"] | st.luminosita;
    for (uint8_t z = 0; z < N_ZONE; z++) st.zona[z] = doc["zone"][z] | true;
    if (st.luminosita == 0) st.luminosita = 1;
    DBG("Stato caricato\n");
  }
  f.close();
}

void salvaStato() {
  JsonDocument doc;
  doc["r"] = st.r; doc["g"] = st.g; doc["b"] = st.b;
  doc["bri"] = st.luminosita;
  JsonArray z = doc["zone"].to<JsonArray>();
  for (uint8_t i = 0; i < N_ZONE; i++) z.add(st.zona[i]);
  File f = LittleFS.open("/stato.json", "w");
  if (f) { serializeJson(doc, f); f.close(); DBG("Stato salvato\n"); }
  salvataggioPendente = false;
}

// ------------------------------- MQTT: STATO ---------------------------------
void pubblicaStato() {
  if (!mqtt.connected()) return;
  JsonDocument doc;
  doc["state"]      = "ON";                       // sempre acceso
  doc["brightness"] = st.luminosita;
  doc["color_mode"] = "rgb";
  JsonObject c = doc["color"].to<JsonObject>();
  c["r"] = st.r; c["g"] = st.g; c["b"] = st.b;
  doc["effect"]     = modalita();                 // voce scelta in HA ("Ciclo automatico" o effetto fisso)
  doc["effetto_corrente"] = EFFETTI[st.effetto];  // effetto mostrato ora (cambia ogni 10 s nel ciclo)
  doc["ciclo"]      = st.ciclo;
  char buf[320];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  mqtt.publish(T_LUCE_STATO, (const uint8_t*)buf, n, true);

  for (uint8_t z = 0; z < N_ZONE; z++) {
    char t[64];
    snprintf(t, sizeof(t), DEVICE_ID "/%s/state", ZONA_ID[z]);
    mqtt.publish(t, st.zona[z] ? "ON" : "OFF", true);
  }
}

void pubblicaDiag() {
  if (!mqtt.connected()) return;
  JsonDocument doc;
  doc["rssi"]   = WiFi.RSSI();
  doc["uptime"] = (uint32_t)(uptimeMs / 1000ULL);
  doc["ip"]     = WiFi.localIP().toString();
  char buf[128];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  mqtt.publish(T_DIAG, (const uint8_t*)buf, n, false);
}

// ------------------------------- MQTT: DISCOVERY -----------------------------
void aggiungiDevice(JsonDocument& doc) {
  JsonObject d = doc["device"].to<JsonObject>();
  d["identifiers"][0] = String(DEVICE_ID "_") + String(ESP.getChipId(), HEX);
  d["name"]           = DEVICE_NAME;
  d["model"]          = DEVICE_MODEL;
  d["manufacturer"]   = "Massi";
  d["sw_version"]     = FW_VERSION;
  doc["availability_topic"] = T_STATUS;
}

void inviaConfig(const char* componente, const char* oggetto, JsonDocument& doc) {
  char topic[96];
  snprintf(topic, sizeof(topic), DISCOVERY_PREFIX "/%s/" DEVICE_ID "/%s/config", componente, oggetto);
  String out;
  serializeJson(doc, out);
  bool ok = mqtt.publish(topic, (const uint8_t*)out.c_str(), out.length(), true);
  DBG("Discovery %s (%u byte): %s\n", topic, out.length(), ok ? "ok" : "ERRORE");
  (void)ok;
}

void pubblicaDiscovery() {
  // Luce principale (schema JSON)
  {
    JsonDocument doc;
    doc["name"]          = nullptr;                    // l'entita' prende il nome del dispositivo
    doc["unique_id"]     = DEVICE_ID "_luce";
    doc["object_id"]     = DEVICE_ID;
    doc["schema"]        = "json";
    doc["command_topic"] = T_LUCE_SET;
    doc["state_topic"]   = T_LUCE_STATO;
    doc["brightness"]    = true;
    doc["supported_color_modes"][0] = "rgb";
    doc["effect"]        = true;
    JsonArray el = doc["effect_list"].to<JsonArray>();
    el.add(NOME_CICLO);                                       // prima voce: il ciclo automatico
    for (uint8_t i = 0; i < N_EFFETTI; i++) el.add(EFFETTI[i]);
    doc["icon"] = "mdi:pine-tree";
    aggiungiDevice(doc);
    inviaConfig("light", "luce", doc);
  }
  // Effetto mostrato ora (utile durante il ciclo, quando la luce dice "Ciclo automatico")
  {
    JsonDocument doc;
    doc["name"]           = "Effetto in corso";
    doc["unique_id"]      = DEVICE_ID "_effetto_corrente";
    doc["state_topic"]    = T_LUCE_STATO;
    doc["value_template"] = "{{ value_json.effetto_corrente }}";
    doc["icon"]           = "mdi:animation-play";
    aggiungiDevice(doc);
    inviaConfig("sensor", "effetto_corrente", doc);
  }
  // Zone (interruttori)
  for (uint8_t z = 0; z < N_ZONE; z++) {
    JsonDocument doc;
    char t[64];
    doc["name"]      = ZONA_NOME[z];
    doc["unique_id"] = String(DEVICE_ID "_") + ZONA_ID[z];
    snprintf(t, sizeof(t), DEVICE_ID "/%s/set", ZONA_ID[z]);   doc["command_topic"] = t;
    snprintf(t, sizeof(t), DEVICE_ID "/%s/state", ZONA_ID[z]); doc["state_topic"]   = t;
    doc["icon"]            = "mdi:led-strip-variant";
    doc["entity_category"] = "config";
    aggiungiDevice(doc);
    inviaConfig("switch", ZONA_ID[z], doc);
  }
  // Diagnostica
  struct Sens { const char* id; const char* nome; const char* tpl; const char* unita; const char* classe; const char* sc; const char* icona; };
  const Sens sens[] = {
    { "rssi",   "Segnale WiFi", "{{ value_json.rssi }}",   "dBm", "signal_strength", "measurement",      "mdi:wifi" },
    { "uptime", "Uptime",       "{{ value_json.uptime }}", "s",   "duration",        "total_increasing", "mdi:timer-outline" },
    { "ip",     "Indirizzo IP", "{{ value_json.ip }}",     nullptr, nullptr,          nullptr,            "mdi:ip-network" },
  };
  for (const Sens& s : sens) {
    JsonDocument doc;
    doc["name"]            = s.nome;
    doc["unique_id"]       = String(DEVICE_ID "_") + s.id;
    doc["state_topic"]     = T_DIAG;
    doc["value_template"]  = s.tpl;
    doc["entity_category"] = "diagnostic";
    doc["icon"]            = s.icona;
    if (s.unita)  doc["unit_of_measurement"] = s.unita;
    if (s.classe) doc["device_class"]        = s.classe;
    if (s.sc)     doc["state_class"]         = s.sc;
    aggiungiDevice(doc);
    inviaConfig("sensor", s.id, doc);
  }
}

// ------------------------------- COMANDI (comuni a MQTT, pagina web, pulsante) -
// Applica un comando luce nel formato JSON di Home Assistant:
//   {"state":"ON","brightness":1-255,"color":{"r":..,"g":..,"b":..},"effect":"Neve"}
// Sempre acceso: "state" (ON o OFF) e' ignorato. "effect":"Ciclo automatico" avvia il ciclo,
// un altro effetto lo tiene fisso. Restituisce true se e' cambiato qualcosa da salvare (colore,
// luminosita'). Non pubblica: lo fa chi chiama con fineComando().
bool applicaLuce(JsonVariantConst doc) {
  bool salva = false;
  if (doc["brightness"].is<int>()) {
    int v = doc["brightness"];
    st.luminosita = (uint8_t)constrain(v, 1, 255);
    salva = true;
  }
  bool haEffetto = false;
  if (doc["effect"].is<const char*>()) {
    uint8_t e = indiceEffetto(doc["effect"]);
    if (e == N_EFFETTI)     { if (!st.ciclo) avviaCiclo(); haEffetto = true; }
    else if (e < N_EFFETTI) { effettoFisso(e); haEffetto = true; }
  }
  if (doc["color"].is<JsonObjectConst>()) {
    st.r = doc["color"]["r"] | st.r;
    st.g = doc["color"]["g"] | st.g;
    st.b = doc["color"]["b"] | st.b;
    salva = true;
    // effetto fisso che non usa il colore: torna a "Statico" (nel ciclo il colore vale per gli effetti che lo usano)
    if (!haEffetto && !st.ciclo && (st.effetto == E_FUOCO || st.effetto == E_ARCOBALENO ||
                                    st.effetto == E_NEVE  || st.effetto == E_BARBA)) st.effetto = E_STATICO;
  }
  return salva;
}

void impostaZona(uint8_t z, bool on) {
  if (z < N_ZONE) st.zona[z] = on;
}

// dopo ogni comando: ridisegna, salvataggio ritardato (10 s) se serve, stato su MQTT (HA allineato,
// anche quando HA ha mandato OFF: torna subito ON)
void fineComando(bool salva) {
  segnaModifica(salva);
  pubblicaStato();
}

void comandoLuce(const uint8_t* payload, unsigned int len) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len) != DeserializationError::Ok) { DBG("JSON non valido\n"); return; }
  fineComando(applicaLuce(doc.as<JsonVariantConst>()));
}

void callbackMqtt(char* topic, byte* payload, unsigned int len) {
  DBG("MQTT <- %s\n", topic);
  if (strcmp(topic, T_LUCE_SET) == 0) { comandoLuce(payload, len); return; }

  if (strcmp(topic, T_HA_STATUS) == 0) {            // Home Assistant riavviato: ripubblica tutto
    if (len == 6 && memcmp(payload, "online", 6) == 0) { pubblicaDiscovery(); pubblicaStato(); pubblicaDiag(); }
    return;
  }
  for (uint8_t z = 0; z < N_ZONE; z++) {
    char t[64];
    snprintf(t, sizeof(t), DEVICE_ID "/%s/set", ZONA_ID[z]);
    if (strcmp(topic, t) == 0) {
      impostaZona(z, len == 2 && memcmp(payload, "ON", 2) == 0);
      fineComando(true);
      return;
    }
  }
}

// ------------------------------- PAGINA WEB ----------------------------------
// Nessun login (rete di casa). Tutte le risposte sono immediate: niente attese nel loop.
void webPagina() {
  web.sendHeader("Cache-Control", "no-cache");
  web.send_P(200, "text/html; charset=utf-8", PAGINA_HTML);
}

void webStato() {
  JsonDocument doc;
  doc["acceso"]     = true;                                  // sempre acceso (campo tenuto per compatibilita')
  char hex[8];
  snprintf(hex, sizeof(hex), "#%02x%02x%02x", st.r, st.g, st.b);
  doc["colore"]     = hex;
  doc["luminosita"] = (st.luminosita * 100 + 127) / 255;     // 1-100 %
  doc["brightness"] = st.luminosita;                         // 1-255 come HA
  doc["effetto"]    = EFFETTI[st.effetto];                   // effetto mostrato ora
  doc["ciclo"]      = st.ciclo;                              // true = "Ciclo automatico" attivo
  doc["modalita"]   = modalita();                            // voce scelta: "Ciclo automatico" o effetto fisso
  if (st.ciclo) {
    uint32_t trascorso = (uint32_t)(millis() - inizioPasso);
    if (trascorso > CICLO_MS) trascorso = CICLO_MS;
    doc["prossimo_cambio_s"] = (CICLO_MS - trascorso + 999) / 1000;   // secondi al prossimo effetto
  }
  JsonArray el = doc["effetti"].to<JsonArray>();
  el.add(NOME_CICLO);
  for (uint8_t i = 0; i < N_EFFETTI; i++) el.add(EFFETTI[i]);
  JsonArray zz = doc["zone"].to<JsonArray>();
  for (uint8_t z = 0; z < N_ZONE; z++) {
    JsonObject o = zz.add<JsonObject>();
    o["id"] = ZONA_ID[z]; o["nome"] = ZONA_NOME[z]; o["on"] = st.zona[z];
  }
  doc["rssi"]     = WiFi.RSSI();
  doc["uptime"]   = (uint32_t)(uptimeMs / 1000ULL);
  doc["ip"]       = WiFi.localIP().toString();
  doc["host"]     = HOSTNAME;
  doc["versione"] = FW_VERSION;
  doc["mqtt"]     = mqtt.connected();
  doc["limite"]   = LIMITE_BIANCO * 100 / 255;               // tetto del bianco in %
  String out;
  serializeJson(doc, out);
  web.sendHeader("Cache-Control", "no-cache");
  web.send(200, "application/json", out);
}

// POST /api/set - campi facoltativi:
//   "colore": "#rrggbb"         (oppure "color":{"r","g","b"})
//   "luminosita": 1-100 (%)     (oppure "brightness": 1-255)
//   "effetto": "Neve" o "Ciclo automatico"   (oppure "effect")
//   "zone": {"zona_bordi":true, "zona_barba":false, "zona_cappello":true}
//   "acceso"/"state" sono accettati ma ignorati: sempre acceso
void webSet() {
  if (!web.hasArg("plain")) { web.send(400, "application/json", "{\"errore\":\"corpo JSON mancante\"}"); return; }
  JsonDocument in;
  if (deserializeJson(in, web.arg("plain")) != DeserializationError::Ok) {
    web.send(400, "application/json", "{\"errore\":\"JSON non valido\"}"); return;
  }
  // traduce i campi della pagina nel formato di Home Assistant e usa la stessa funzione di MQTT
  JsonDocument cmd;
  if (in["luminosita"].is<int>()) {
    int p = constrain(in["luminosita"].as<int>(), 1, 100);
    cmd["brightness"] = constrain((p * 255 + 50) / 100, 1, 255);
  }
  if (in["brightness"].is<int>())       cmd["brightness"] = in["brightness"];
  if (in["effetto"].is<const char*>())  cmd["effect"] = in["effetto"];
  if (in["effect"].is<const char*>())   cmd["effect"] = in["effect"];
  if (in["colore"].is<const char*>()) {
    const char* h = in["colore"];
    if (h[0] == '#' && strlen(h) == 7) {
      uint32_t v = strtoul(h + 1, nullptr, 16);
      JsonObject c = cmd["color"].to<JsonObject>();
      c["r"] = (v >> 16) & 0xFF; c["g"] = (v >> 8) & 0xFF; c["b"] = v & 0xFF;
    }
  }
  if (in["color"].is<JsonObject>())     cmd["color"] = in["color"];
  if (cmd["effect"].is<const char*>() && indiceEffetto(cmd["effect"]) > N_EFFETTI) {
    web.send(400, "application/json", "{\"errore\":\"effetto sconosciuto\"}"); return;
  }

  bool salva = applicaLuce(cmd.as<JsonVariantConst>());
  if (in["zone"].is<JsonObject>()) {
    for (uint8_t z = 0; z < N_ZONE; z++)
      if (in["zone"][ZONA_ID[z]].is<bool>()) { impostaZona(z, in["zone"][ZONA_ID[z]].as<bool>()); salva = true; }
  }
  fineComando(salva);
  DBG("Web: comando applicato\n");
  webStato();                                                // risponde con lo stato aggiornato
}

void webNonTrovato() {
  web.send(404, "text/plain; charset=utf-8", "Pagina non trovata");
}

void avviaWeb() {
  web.on("/", HTTP_GET, webPagina);
  web.on("/api/stato", HTTP_GET, webStato);
  web.on("/api/set", HTTP_POST, webSet);
  web.onNotFound(webNonTrovato);
  web.begin();
}

// ------------------------------- CONNESSIONI ---------------------------------
void gestisciWifi() {
  uint32_t ora = millis();
  bool conn = WiFi.status() == WL_CONNECTED;
  if (conn && !wifiEraConnesso) {
    DBG("WiFi connesso, IP %s, RSSI %d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    if (!otaAvviato) {
      ArduinoOTA.begin();                         // avvia anche mDNS: babbo-natale.local
      MDNS.addService("http", "tcp", 80);         // la pagina web compare anche come servizio http
      otaAvviato = true;
    }
    ultimoMqttTent = 0;
  }
  if (!conn && wifiEraConnesso) { DBG("WiFi perso\n"); ultimoWifiTent = ora; }
  wifiEraConnesso = conn;

  if (!conn && ora - ultimoWifiTent >= WIFI_RIPROVA_MS) {   // l'auto-riconnessione non basta: riparti
    ultimoWifiTent = ora;
    DBG("Riprovo il WiFi\n");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
}

void gestisciMqtt() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) { mqtt.loop(); return; }
  uint32_t ora = millis();
  if (ultimoMqttTent != 0 && ora - ultimoMqttTent < MQTT_RIPROVA_MS) return;
  ultimoMqttTent = ora;
  String clientId = String(DEVICE_ID "_") + String(ESP.getChipId(), HEX);
  DBG("Connessione MQTT a %s... ", MQTT_HOST);
  if (mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS, T_STATUS, 0, true, "offline")) {
    DBG("ok\n");
    mqtt.publish(T_STATUS, "online", true);
    mqtt.subscribe(T_LUCE_SET);
    mqtt.subscribe(T_HA_STATUS);
    for (uint8_t z = 0; z < N_ZONE; z++) {
      char t[64];
      snprintf(t, sizeof(t), DEVICE_ID "/%s/set", ZONA_ID[z]);
      mqtt.subscribe(t);
    }
    pubblicaDiscovery();
    pubblicaStato();
    pubblicaDiag();
  } else {
    DBG("errore %d\n", mqtt.state());
  }
}

// ------------------------------- PULSANTE ------------------------------------
bool     pulsStabile = false, pulsGrezzo = false;
uint32_t pulsCambio = 0;

// ogni pressione: dal ciclo -> effetto successivo a quello mostrato, fisso; da effetto fisso -> il successivo;
// dopo l'ultimo effetto (Crescendo) -> "Ciclo automatico" dal primo effetto. Il pulsante non spegne.
void pressione() {
  if (!st.ciclo && st.effetto == N_EFFETTI - 1) avviaCiclo();
  else effettoFisso((st.effetto + 1) % N_EFFETTI);
  DBG("Pulsante: %s\n", modalita());
  fineComando(false);                          // l'effetto non si salva
}

void gestisciPulsante() {
  uint32_t ora = millis();
  bool grezzo = digitalRead(PIN_PULSANTE) == LOW;
  if (grezzo != pulsGrezzo) { pulsGrezzo = grezzo; pulsCambio = ora; }

  if (ora - pulsCambio >= DEBOUNCE_MS && grezzo != pulsStabile) {
    pulsStabile = grezzo;
    if (pulsStabile) pressione();              // agisce subito alla pressione (debounce 25 ms)
  }
}

// ------------------------------- CICLO AUTOMATICO ----------------------------
void gestisciCiclo() {
  if (!st.ciclo) return;
  uint32_t ora = millis();
  if (ora - inizioPasso < CICLO_MS) return;
  inizioPasso = ora;
  st.effetto = (st.effetto + 1) % N_EFFETTI;   // all'infinito, in ordine
  DBG("Ciclo: %s\n", EFFETTI[st.effetto]);
  ridisegna = true;                            // niente scrittura in flash
  pubblicaStato();                             // HA e "Effetto in corso" allineati
}

// ------------------------------- EFFETTI -------------------------------------
void effStatico(RgbColor* px) {
  for (uint16_t i = 0; i < NUM_LEDS; i++) px[i] = RgbColor(st.r, st.g, st.b);
}

void effFuoco(RgbColor* px) {
  for (uint16_t i = 0; i < NUM_LEDS; i++) {
    if (random(100) < 12) fuocoObj[i] = random(70, 256);            // nuova fiammata
    int d = (int)fuocoObj[i] - fuocoAtt[i];
    fuocoAtt[i] += d / 4 + (d > 0 ? 1 : (d < 0 ? -1 : 0));          // avvicinamento morbido
    uint8_t h = fuocoAtt[i];
    uint8_t g = (uint16_t)h * h / 255 * 90 / 255;                     // rosso -> arancio -> giallo
    uint8_t b = h > 235 ? (h - 235) : 0;
    px[i] = RgbColor(h, g, b);
  }
}

void effRespiro(RgbColor* px, uint32_t t) {
  float f = 0.08f + 0.92f * (0.5f - 0.5f * cosf(2.0f * PI * (t % 4000) / 4000.0f));
  RgbColor c((uint8_t)(st.r * f), (uint8_t)(st.g * f), (uint8_t)(st.b * f));
  for (uint16_t i = 0; i < NUM_LEDS; i++) px[i] = c;
}

void effArcobaleno(RgbColor* px, uint32_t t) {
  uint8_t base = t / 20;
  for (uint16_t i = 0; i < NUM_LEDS; i++) px[i] = ruota(base + i * 256 / NUM_LEDS);
}

void effScintillio(RgbColor* px) {
  RgbColor fondo(st.r / 4, st.g / 4, st.b / 4);
  for (uint16_t i = 0; i < NUM_LEDS; i++) {
    if (scintilla[i] < 0.02f && random(1000) < 15) scintilla[i] = 1.0f;
    scintilla[i] *= 0.90f;
    px[i] = RgbColor::LinearBlend(fondo, RgbColor(255, 255, 255), scintilla[i]);
  }
}

void effNeve(RgbColor* px) {
  // la catena va dai piedi (LED 1) al cappello (LED 49): la neve "cade" verso indici piu' bassi
  for (uint16_t i = 0; i < NUM_LEDS; i++) px[i] = RgbColor(0, 4, 16);
  for (Fiocco& f : fiocchi) {
    if (!f.attivo) {
      if (random(100) < 3) { f.attivo = true; f.pos = NUM_LEDS - 1; f.vel = random(10, 30) / 100.0f; }
      continue;
    }
    f.pos -= f.vel;
    if (f.pos < -1) { f.attivo = false; continue; }
    for (int k = -1; k <= 1; k++) {
      int j = (int)roundf(f.pos) + k;
      if (j < 0 || j >= NUM_LEDS) continue;
      float v = 1.0f - fabsf(f.pos - j);
      if (v <= 0) continue;
      px[j] = RgbColor::LinearBlend(px[j], RgbColor(255, 255, 255), v);
    }
  }
}

void effBarbaBianca(RgbColor* px) {
  const RgbColor caldo(255, 170, 90);    // bianco caldo
  for (uint16_t i = 0; i < NUM_LEDS; i++)
    px[i] = (i <= BARBA_A) ? caldo : RgbColor(0, 0, 0);   // bordi (1-29) + barba (30-38) accesi
}

// colore scelto; il bianco puro diventa bianco caldo (come "Barba bianca")
RgbColor coloreCaldo() {
  if (st.r == 255 && st.g == 255 && st.b == 255) return RgbColor(255, 170, 90);
  return RgbColor(st.r, st.g, st.b);
}

inline uint16_t altezzaLed(uint16_t i) { return pgm_read_word(&ALTEZZA_LED[i]); }

// "Dal basso all'alto": fronte sfumato che sale, tutto acceso, spegnimento dal basso, breve buio
void effSalita(RgbColor* px, uint32_t t) {
  const uint32_t ciclo = SALITA_SU_MS + SALITA_PIENO_MS + SALITA_GIU_MS + SALITA_BUIO_MS;
  t %= ciclo;
  const float corsa = SALITA_ALTEZZA_MM + SALITA_SFUMA_MM;     // il fronte parte sotto 0 e supera la cima
  const RgbColor c = coloreCaldo(), nero(0, 0, 0);
  for (uint16_t i = 0; i < NUM_LEDS; i++) {
    float h = altezzaLed(i), liv;
    if (t < SALITA_SU_MS) {                                     // sale: acceso sotto il fronte
      float f = corsa * t / SALITA_SU_MS;
      liv = (f - h) / SALITA_SFUMA_MM;
    } else if (t < SALITA_SU_MS + SALITA_PIENO_MS) {
      liv = 1.0f;
    } else if (t < SALITA_SU_MS + SALITA_PIENO_MS + SALITA_GIU_MS) { // si spegne dal basso
      float g = corsa * (t - SALITA_SU_MS - SALITA_PIENO_MS) / SALITA_GIU_MS;
      liv = (h + SALITA_SFUMA_MM - g) / SALITA_SFUMA_MM;
    } else {
      liv = 0.0f;
    }
    liv = constrain(liv, 0.0f, 1.0f);
    px[i] = RgbColor::LinearBlend(nero, c, liv);
  }
}

// "Strobo casuale": lampi brevi su 1-4 LED a caso (solo zone accese), il resto spento
uint32_t stroboFine[NUM_LEDS];
uint32_t stroboProssimo = 0;
void effStrobo(RgbColor* px, uint32_t ora, bool riparti) {
  if (riparti) { for (uint16_t i = 0; i < NUM_LEDS; i++) stroboFine[i] = ora; stroboProssimo = ora; }
  if ((int32_t)(ora - stroboProssimo) >= 0) {
    uint8_t n = random(STROBO_LED_MIN, STROBO_LED_MAX + 1);
    for (uint8_t k = 0, tent = 0; k < n && tent < 20; tent++) {
      uint16_t i = random(NUM_LEDS);
      if (!st.zona[zonaDelLed(i)]) continue;                    // zona spenta: scegli un altro LED
      stroboFine[i] = ora + random(STROBO_LAMPO_MIN_MS, STROBO_LAMPO_MAX_MS + 1);
      k++;
    }
    stroboProssimo = ora + random(STROBO_PAUSA_MIN_MS, STROBO_PAUSA_MAX_MS + 1);
  }
  const RgbColor c(st.r, st.g, st.b);                           // bianco puro = bianco freddo pieno
  for (uint16_t i = 0; i < NUM_LEDS; i++)
    px[i] = ((int32_t)(stroboFine[i] - ora) > 0) ? c : RgbColor(0, 0, 0);
}

// "Crescendo": a. testa (LED 30-49) fissa -> b. bordi lampeggiano da 1 a 15 Hz con testa fissa -> c. tutto fisso
void effCrescendo(RgbColor* px, uint32_t t) {
  const bool testa = st.zona[Z_BARBA] || st.zona[Z_CAPPELLO];
  const uint32_t dA = testa ? CRESC_TESTA_MS : 0;               // zone spente: si salta la loro fase
  const uint32_t dB = st.zona[Z_BORDI] ? CRESC_LAMPO_MS : 0;
  const uint32_t ciclo = dA + dB + CRESC_TUTTO_MS;
  t %= ciclo;
  bool bordiAccesi;
  if (t < dA) {
    bordiAccesi = false;
  } else if (t < dA + dB) {
    float s = (t - dA) / 1000.0f, T = dB / 1000.0f;
    float giri = CRESC_HZ_INIZIO * s + (CRESC_HZ_FINE - CRESC_HZ_INIZIO) * s * s / (2.0f * T);  // fase integrata
    bordiAccesi = (giri - floorf(giri)) < 0.5f;
  } else {
    bordiAccesi = true;
  }
  const RgbColor c = coloreCaldo();
  for (uint16_t i = 0; i < NUM_LEDS; i++)
    px[i] = (i > BORDI_A || bordiAccesi) ? c : RgbColor(0, 0, 0);
}

// azzera lo stato interno degli effetti animati: ogni effetto riparte pulito
void resetEffetti() {
  for (uint16_t i = 0; i < NUM_LEDS; i++) { fuocoAtt[i] = 100; fuocoObj[i] = 100; scintilla[i] = 0; }
  for (Fiocco& f : fiocchi) f.attivo = false;
}

void aggiornaLed() {
  static uint8_t  effPrec = 255;
  static uint32_t inizioEff = 0;
  uint32_t ora = millis();
  bool veloce = st.effetto == E_STROBO || st.effetto == E_CRESCENDO;
  if (ora - ultimoFrame < (veloce ? FRAME_VELOCE_MS : FRAME_MS)) return;
  ultimoFrame = ora;
  bool animato = st.effetto != E_STATICO && st.effetto != E_BARBA;
  if (!animato && !ridisegna) return;
  if (!strip.CanShow()) return;
  ridisegna = false;

  // effetto cambiato (ciclo, pulsante, HA, pagina web): stato azzerato, le sequenze ripartono dall'inizio
  bool riparti = st.effetto != effPrec;
  if (riparti) { inizioEff = ora; resetEffetti(); }
  effPrec = st.effetto;

  static RgbColor px[NUM_LEDS];
  // tempi relativi all'inizio dell'effetto: Respiro e Arcobaleno partono sempre dalla stessa fase
  switch (st.effetto) {
    case E_FUOCO:      effFuoco(px);                         break;
    case E_RESPIRO:    effRespiro(px, ora - inizioEff);      break;
    case E_ARCOBALENO: effArcobaleno(px, ora - inizioEff);   break;
    case E_SCINTILLIO: effScintillio(px);                    break;
    case E_NEVE:       effNeve(px);                          break;
    case E_BARBA:      effBarbaBianca(px);                   break;
    case E_SALITA:     effSalita(px, ora - inizioEff);       break;
    case E_STROBO:     effStrobo(px, ora, riparti);          break;
    case E_CRESCENDO:  effCrescendo(px, ora - inizioEff);    break;
    default:           effStatico(px);                       break;
  }
  for (uint16_t i = 0; i < NUM_LEDS; i++) {
    RgbColor c = px[i];
    if (!st.zona[zonaDelLed(i)]) c = RgbColor(0, 0, 0);
    strip.SetPixelColor(i, RgbColor(scala(c.R, st.luminosita), scala(c.G, st.luminosita), scala(c.B, st.luminosita)));
  }
  strip.Show();
}

// ------------------------------- SETUP / LOOP --------------------------------
void setup() {
#if DEBUG_SERIALE
  Serial1.begin(115200);
  delay(50);
  DBG("\n\nBabbo Natale %s\n", FW_VERSION);
#endif
  // niente Serial.begin(): GPIO3 (RX) e' l'uscita DMA dei LED
  pinMode(PIN_PULSANTE, INPUT_PULLUP);

  strip.Begin();
  strip.ClearTo(RgbColor(0, 0, 0));
  strip.Show();

  if (!LittleFS.begin()) DBG("LittleFS non disponibile\n");
  else caricaStato();
  randomSeed(ESP.getChipId() ^ micros());
  resetEffetti();
  avviaCiclo();                                   // all'accensione sempre "Ciclo automatico"

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.hostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  ultimoWifiTent = millis();

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([]() {
    if (salvataggioPendente) salvaStato();
    LittleFS.end();                               // un OTA del filesystem richiede FS smontato
    strip.ClearTo(RgbColor(0, 0, 0)); strip.Show();
  });
  ArduinoOTA.onError([](ota_error_t e) { DBG("OTA errore %u\n", e); (void)e; });

  wifiClient.setTimeout(2000);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(callbackMqtt);
  mqtt.setBufferSize(1280);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(3);
  avviaWeb();                                     // porta 80, risponde appena c'e' il WiFi
  ridisegna = true;
}

void loop() {
  uint32_t ora = millis();
  uptimeMs += (uint32_t)(ora - uptimeUltimo);     // contatore a 64 bit: niente reset dopo 49 giorni
  uptimeUltimo = ora;

  gestisciWifi();
  if (otaAvviato) ArduinoOTA.handle();
  gestisciMqtt();
  web.handleClient();
  gestisciPulsante();
  gestisciCiclo();
  aggiornaLed();

  if (salvataggioPendente && ora - ultimaModifica >= SALVA_RITARDO_MS) salvaStato();
  if (ora - ultimaDiag >= DIAG_MS) { ultimaDiag = ora; pubblicaDiag(); }
}

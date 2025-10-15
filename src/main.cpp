// =====================
// Bibliotheken en configuratie
// =====================
#include <TinyGPSPlus.h>
#include <HardwareSerial.h>
#include <WiFi.h>
#include "config.h"    // Instellingen en constanten
#include "secrets.h"   // Gevoelige gegevens (WiFi, Google Sheets URL)
#include <HTTPClient.h>

// =====================
// Globale variabelen
// =====================
#define RX_PIN 25
#define TX_PIN 26
#define BUTTON_PIN 14
#define LED_PIN 13

TinyGPSPlus gps;
HardwareSerial gpsSerial(1);

int statidLampje = 0;                 // interne teller voor lamp
String statusLamp = STATUS_LAMP_UIT;  // AAN / UIT
int statidMeting = 0;                 // interne teller voor meting
String statusHaven = STATUS_HAVEN_BUITEN; // BINNEN / BUITEN
bool metingUitgevoerd = false;        // al gemeten of niet

unsigned long starttijdLamp = 0;
unsigned long starttijdInlezenSensoren = 0;
unsigned long vorigeTijdstip = 0;
float vorigeLatitude = 0.0;
float vorigeLongitude = 0.0;

bool uitDeepsleep = false;            // komt uit deepsleep of niet
esp_sleep_wakeup_cause_t wakeupReason;

// =====================
// Functieprototypes
// =====================
// Berekent de afstand tussen twee GPS-punten in meters.
float haversine(float lat1, float lon1, float lat2, float lon2);

// Berekent de snelheid tussen twee GPS-punten in km/h.
float berekenSnelheid(float lat1, float lon1, float lat2, float lon2, unsigned long tijd1, unsigned long tijd2);

// Controleert of de boot stil ligt (snelheid < drempel).
bool isBootStil(float snelheid);

// Stuurt meetgegevens naar Google Sheets via een HTTP POST.
void stuurGegevensNaarGoogleSheets(float latitude, float longitude, float afstand, String status, float snelheid);

// Print een float met debug, indien DEBUG_MODE true is.
inline void debugPrintlnFloat(float value, int precision = 2) {
    if (DEBUG_MODE) {
        Serial.println(value, precision);
    }
}

// Zet het systeem in deep sleep, met wakeup via timer en knop.
void activeerDeepSleep() {
    DEBUG_PRINTLN("Deep sleep wordt geactiveerd...");
    esp_sleep_enable_timer_wakeup(DEEP_SLEEP_INTERVAL);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)BUTTON_PIN, 1); // knopdruk
    delay(100); // korte delay voor debug
    esp_deep_sleep_start();
}

// =====================
// setup() - Initialisatie
// =====================
void setup() {
    Serial.begin(115200);

    // Flowchart-initialisatie
    statidLampje = 0;
    statusLamp = STATUS_LAMP_UIT;
    statidMeting = 0;
    statusHaven = STATUS_HAVEN_BUITEN;
    metingUitgevoerd = false;

    gpsSerial.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);
    pinMode(BUTTON_PIN, INPUT);
    pinMode(LED_PIN, OUTPUT);

    // Wake-up reden bepalen
    wakeupReason = esp_sleep_get_wakeup_cause();
    if (wakeupReason == ESP_SLEEP_WAKEUP_TIMER || wakeupReason == ESP_SLEEP_WAKEUP_EXT0) {
        uitDeepsleep = true;
    } else {
        uitDeepsleep = false;
    }

    // WiFi connectie
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    int wifiTries = 0;
    while (WiFi.status() != WL_CONNECTED && wifiTries < 20) {
        delay(500);
        wifiTries++;
    }
    if (WiFi.status() == WL_CONNECTED) {
        DEBUG_PRINTLN("WiFi verbonden.");
    } else {
        DEBUG_PRINTLN("WiFi verbinden mislukt.");
    }
}

// =====================
// loop() - Hoofdlogica
// =====================
void loop() {
    unsigned long huidigeMillis = millis();

    // =====================
    // 1. TESTLAMPJE
    // =====================
    if (uitDeepsleep && wakeupReason == ESP_SLEEP_WAKEUP_EXT0 && statusLamp == STATUS_LAMP_UIT) {
        // knopdruk ingedrukt
        digitalWrite(LED_PIN, HIGH);
        statusLamp = STATUS_LAMP_AAN;
        starttijdLamp = huidigeMillis;
    }

    if (statusLamp == STATUS_LAMP_AAN && (huidigeMillis - starttijdLamp >= WACHTTIJD_LAMP)) {
        digitalWrite(LED_PIN, LOW);
        statusLamp = STATUS_LAMP_UIT;
    }

    // =====================
    // 2. METEN & GEGEVENS DOORSTUREN
    // =====================
    if ((uitDeepsleep && !metingUitgevoerd) ||   // 1 meting direct na wakeup
        (huidigeMillis - starttijdInlezenSensoren >= MEET_INTERVAL)) {  // daarna periodiek

        // GPS inlezen
        while (gpsSerial.available() > 0) {
            gps.encode(gpsSerial.read());
        }

        if (gps.location.isValid()) {
            float huidigeLatitude = gps.location.lat();
            float huidigeLongitude = gps.location.lng();

            // Afstand tot haven
            float afstandTotHaven = haversine(huidigeLatitude, huidigeLongitude, HAVEN_LATITUDE, HAVEN_LONGITUDE);

            // Havenstatus bepalen
            if (afstandTotHaven <= HAVEN_STRAAL) {
                statusHaven = STATUS_HAVEN_BINNEN;
            } else {
                statusHaven = STATUS_HAVEN_BUITEN;
            }

            // =====================
            // Snelheid bepalen (GPS eerst, fallback naar berekening)
            // =====================
            float snelheid = 0.0;
            if (gps.speed.isValid()) {
                snelheid = gps.speed.kmph();   // GPS-snelheid gebruiken
            } else if (vorigeTijdstip != 0) {
                snelheid = berekenSnelheid(vorigeLatitude, vorigeLongitude,
                                           huidigeLatitude, huidigeLongitude,
                                           vorigeTijdstip, huidigeMillis);
            }

            // Data doorsturen
            stuurGegevensNaarGoogleSheets(huidigeLatitude, huidigeLongitude, afstandTotHaven, statusHaven, snelheid);

            // Update state
            metingUitgevoerd = true;  // zodat wake-up meting maar 1x is
            starttijdInlezenSensoren = huidigeMillis;
            vorigeLatitude = huidigeLatitude;
            vorigeLongitude = huidigeLongitude;
            vorigeTijdstip = huidigeMillis;
        }
    }

    // =====================
    // 3. DEEP SLEEP
    // =====================
    if (statusHaven == STATUS_HAVEN_BINNEN) {
        float snelheid = 0.0;
        if (gps.speed.isValid()) {
            snelheid = gps.speed.kmph();
        }

        if (isBootStil(snelheid)) {
            DEBUG_PRINTLN("Boot ligt stil in haven -> deep sleep.");
            activeerDeepSleep();
        }
    }
}

// =====================
// Functies
// =====================

// Stuurt meetgegevens naar Google Sheets via een HTTP POST.
void stuurGegevensNaarGoogleSheets(float latitude, float longitude, float afstand, String status, float snelheid) {
    if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        http.begin(GOOGLE_SHEETS_URL);
        http.addHeader("Content-Type", "application/json");
        String json = "{";
        json += "\"Latitude\":" + String(latitude, 6) + ",";
        json += "\"Longitude\":" + String(longitude, 6) + ",";
        json += "\"Afstand\":" + String(afstand, 2) + ",";
        json += "\"Snelheid\":" + String(snelheid, 2) + ",";
        json += "\"Status haven\":\"" + status + "\"";
        json += "}";
        int httpResponseCode = http.POST(json);
        http.end();
        DEBUG_PRINTLN("Data naar Google Sheets verstuurd, code: " + String(httpResponseCode));
    } else {
        DEBUG_PRINTLN("WiFi niet verbonden, kan niet versturen!");
    }
}

// Berekent de afstand tussen twee GPS-punten in meters (haversine-formule).
float haversine(float lat1, float lon1, float lat2, float lon2) {
    const float AARDESTRAAL = 6371000; // meter
    float dLat = radians(lat2 - lat1);
    float dLon = radians(lon2 - lon1);
    float a = sin(dLat / 2) * sin(dLat / 2) +
              cos(radians(lat1)) * cos(radians(lat2)) *
              sin(dLon / 2) * sin(dLon / 2);
    float c = 2 * atan2(sqrt(a), sqrt(1 - a));
    return AARDESTRAAL * c;
}

// Berekent de snelheid tussen twee GPS-punten in km/h.
float berekenSnelheid(float lat1, float lon1, float lat2, float lon2, unsigned long tijd1, unsigned long tijd2) {
    float afstand = haversine(lat1, lon1, lat2, lon2); // meter
    float tijdsverschil = (tijd2 - tijd1) / 1000.0; // seconden
    if (tijdsverschil <= 0) {
        return 0.0;
    }
    return (afstand / tijdsverschil) * 3.6; // km/h
}

// Controleert of de boot stil ligt (snelheid < drempel).
bool isBootStil(float snelheid) {
    return snelheid < DREMPEL_SNELHEID;
}
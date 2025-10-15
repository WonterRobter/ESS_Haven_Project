#ifndef CONFIG_H
#define CONFIG_H

// =====================
// Havenconfiguratie
// =====================

#define HAVEN_LATITUDE 51.210056
#define HAVEN_LONGITUDE 4.399466
#define HAVEN_STRAAL 100.0 // meter
#define DREMPEL_SNELHEID 0.5 //km/h (laagste snelheid voor ankeren of deepsleep)
#define MEET_INTERVAL 5000 // milliseconden

#define DEEP_SLEEP_INTERVAL 60000000  //microseconden


// =====================
// Debug instellingen
// =====================

#define DEBUG_MODE true

#if DEBUG_MODE
  #define DEBUG_PRINT(x) Serial.print(x)
  #define DEBUG_PRINTLN(x) Serial.println(x)
#else
  #define DEBUG_PRINT(x)
  #define DEBUG_PRINTLN(x)
#endif

// =====================
// Status en timing constanten voor flowchart
// =====================
#define STATUS_LAMP_AAN "AAN"
#define STATUS_LAMP_UIT "UIT"
#define STATUS_HAVEN_BINNEN "BINNEN"
#define STATUS_HAVEN_BUITEN "BUITEN"
#define WACHTTIJD_LAMP 10000 // ms
#define WACHTTIJD_METING 5000 // ms

#endif  // CONFIG_H
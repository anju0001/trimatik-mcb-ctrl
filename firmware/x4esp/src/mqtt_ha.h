// Geräte-Erkennung für Home Assistant: je Wert eine behaltene Nachricht unter homeassistant/<art>/trimatik_<id>/<schluessel>/config.
// Alle Werte kommen aus EINER Nachricht (Lese-API, api.h); null wird in Home Assistant zu "unbekannt".
#pragma once
#include <Arduino.h>

namespace mqtth {
struct Wert {
  const char *gruppe, *feld, *titel;   // gruppe "" = oberste Ebene
  bool schalter;                       // ein/aus (binary_sensor), sonst sensor
  const char *klasse, *einheit;        // "" = keine
  bool messwert, diagnose;
  bool nurWennDa;                      // erst anmelden, wenn es ihn an dieser Anlage gibt (nicht null)
};
static const Wert WERTE[] = {
    {"temperaturen", "aussen", "Außentemperatur", false, "temperature", "°C", true, false, false},
    {"temperaturen", "kessel", "Kesseltemperatur", false, "temperature", "°C", true, false, false},
    {"temperaturen", "warmwasser", "Warmwassertemperatur", false, "temperature", "°C", true, false, false},
    {"temperaturen", "mischer", "Vorlauf Mischerkreis", false, "temperature", "°C", true, false, true},
    {"temperaturen", "vorlauf", "Vorlauf", false, "temperature", "°C", true, false, true},
    {"temperaturen", "ruecklauf", "Rücklauf", false, "temperature", "°C", true, false, true},
    {"relais", "brenner", "Brenner", true, "running", "", false, false, false},
    {"relais", "heizkreispumpe", "Heizkreispumpe", true, "running", "", false, false, false},
    {"relais", "mischerkreispumpe", "Mischerkreispumpe", true, "running", "", false, false, true},
    {"relais", "speicherladepumpe", "Speicherladepumpe", true, "running", "", false, false, false},
    {"relais", "zirkulationspumpe", "Zirkulationspumpe", true, "running", "", false, false, false},
    {"relais", "mischer_auf", "Mischer auf", true, "running", "", false, false, true},
    {"relais", "mischer_zu", "Mischer zu", true, "running", "", false, false, true},
    {"zeitprogramm", "heizkreis", "Zeitprogramm Heizkreis", true, "", "", false, false, false},
    {"zeitprogramm", "mischerkreis", "Zeitprogramm Mischerkreis", true, "", "", false, false, true},
    {"zeitprogramm", "warmwasser", "Zeitprogramm Warmwasser", true, "", "", false, false, false},
    {"zeitprogramm", "zirkulation", "Zeitprogramm Zirkulation", true, "", "", false, false, false},
    {"einstellungen", "programm", "Programmwahl", false, "", "", false, false, false},
    {"einstellungen", "raum_normal_k", "Raumtemperatur normal (Korrektur)", false, "", "K", false, false, false},
    {"einstellungen", "raum_reduziert_k", "Raumtemperatur reduziert (Korrektur)", false, "", "K", false, false, false},
    {"einstellungen", "warmwasser_ein", "Warmwasserbereitung", true, "", "", false, false, false},
    {"einstellungen", "warmwasser_soll", "Warmwasser Sollwert", false, "temperature", "°C", false, false, false},
    {"einstellungen", "neigung", "Heizkennlinie Neigung", false, "", "", false, false, false},
    {"einstellungen", "niveau", "Heizkennlinie Niveau", false, "", "", false, false, false},
    {"stoerung", "aktiv", "Störung", true, "problem", "", false, false, false},
    {"stoerung", "code", "Störungscode", false, "", "", false, false, false},
    {"", "bus_ok", "Verbindung zur Regelung", true, "connectivity", "", false, true, false},
    {"", "meldungen_offen", "Offene Meldungen", false, "", "", false, true, false},
    {"betrieb", "modus", "Betriebsart des Boards", false, "", "", false, true, false},
};
static constexpr int ANZAHL = sizeof(WERTE) / sizeof(WERTE[0]);

inline String schluessel(const Wert &w) {
  String s = w.gruppe;
  if (w.gruppe[0]) s += "_";
  s += w.feld;
  return s;
}
// Steht der Wert im Status auf null? Geht nur für Feldnamen, die es im Status genau einmal gibt (prüft run_mqtt.sh).
inline bool fehlt(const Wert &w, const String &status) {
  String s = String("\"") + w.feld + "\":null";
  return strstr(status.c_str(), s.c_str()) != nullptr;
}
inline String thema(const Wert &w, const String &id) {
  return String("homeassistant/") + (w.schalter ? "binary_sensor" : "sensor") + "/trimatik_" + id + "/" + schluessel(w) + "/config";
}
inline String config(const Wert &w, const String &id, const String &basis, const String &ip, const char *version) {
  String v = "value_json.";
  if (w.gruppe[0]) {
    v += w.gruppe;
    v += ".";
  }
  v += w.feld;
  String j = "{\"name\":\"";
  j += w.titel;
  j += "\",\"unique_id\":\"trimatik_" + id + "_" + schluessel(w) + "\",\"state_topic\":\"" + basis + "/status\",\"availability_topic\":\"" + basis + "/online\",\"value_template\":\"{{ ";
  if (w.schalter) j += "none if " + v + " is none else 'ON' if " + v + " else 'OFF'";
  else if (!strcmp(w.feld, "code")) j += v + " or ('keine' if value_json.stoerung.aktiv == false else none)";   // ohne Störung ist der Code null
  else j += v;
  j += " }}\"";
  if (w.klasse[0]) j += String(",\"device_class\":\"") + w.klasse + "\"";
  if (w.einheit[0]) j += String(",\"unit_of_measurement\":\"") + w.einheit + "\"";
  if (w.messwert) j += ",\"state_class\":\"measurement\"";
  if (w.diagnose) j += ",\"entity_category\":\"diagnostic\"";
  j += ",\"device\":{\"identifiers\":[\"trimatik_" + id + "\"],\"name\":\"Trimatik\",\"model\":\"X4-Board an Trimatik-MC/B\",\"sw_version\":\"" + version + "\",\"configuration_url\":\"http://" + ip + "/\"}}";
  return j;
}
}  // namespace mqtth

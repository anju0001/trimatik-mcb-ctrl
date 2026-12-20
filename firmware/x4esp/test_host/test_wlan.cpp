// Abläufe von src/wlan.cpp mit nachgebildetem Funk: ./run_wlan.sh. Jeder Fall in eigenem Prozess, auch über den millis()-Überlauf hinweg.
// Der Nachbau folgt den Quellen des Arduino-Core, ersetzt aber keinen Test mit echter Hardware.
#include <sys/wait.h>
#include <unistd.h>
#include <cstdarg>
#define WIFI_SSID "alt"
#define WIFI_PASSWORD "altaltalt"
#define WIFI_SSID2 "zwei"
#define WIFI_PASSWORD2 "zweizwei"
#include "../src/wlan.cpp"
#include "speicher_sofort.h"
uint32_t T;
int sperre = 0;
FakeWiFi WiFi;
std::map<std::string, std::string> nvs;
void notice::add(Level, const char *, ...) {}
void logbuf::printf(const char *, ...) {}
void lauf(uint32_t ms) { while (ms) { uint32_t d = ms < 20 ? ms : 20; T += d; ms -= d; WiFi.schritt(); } }
static const char *fall;
#define CHECK(x) do { if (!(x)) { printf("FEHLER %s:%d: %s\n   %s\n", fall, __LINE__, #x, wlan::json().c_str()); _exit(1); } } while (0)
static void s(double sek) { for (int i = 0; i < sek * 50; i++) { wlan::tick(); lauf(20); } }
static bool hat(const char *t) { return wlan::json().find(t) != std::string::npos; }
static bool in(const char *n) { return wlan::verbunden() && WiFi.isConnected() && WiFi.ssid == n; }
static bool gespeichert(const char *n) { wlanl::Liste l; memcpy(&l, nvs["netze"].data(), sizeof(l)); return wlanl::suche(l, n) >= 0; }
static void start() {
  WiFi.netze["alt"].pw = "altaltalt";
  WiFi.netze["neu"].pw = "neuneuneu";
  wlan::init();
}
static void erstStart() { start(); s(6); CHECK(in("alt") && gespeichert("zwei")); s(1200); CHECK(in("alt") && WiFi.begins == 1 && !wlan::apOffen()); }
static void zweites() { start(); WiFi.netze["alt"].da = false; WiFi.netze["zwei"].pw = "zweizwei"; s(60); CHECK(in("zwei")); }
static void schwach() {   // Anmeldung klappt erst beim dritten Mal, DHCP langsam
  start(); WiFi.netze["alt"].da = false; s(14); WiFi.netze["alt"] = {"altaltalt", 4000, 15000, true}; s(28); CHECK(in("alt")); }
static void grund2() { start(); s(6); WiFi.trenne(WIFI_REASON_AUTH_EXPIRE); CHECK(WiFi.status() == WL_CONNECTED); s(6); CHECK(in("alt")); }
static void wechselOk() {
  start(); s(6); WiFi.netze["neu"].dhcp = 20000; CHECK(wlan::verbinde("neu", "neuneuneu", false) == ""); CHECK(wlan::verbinde("x", "12345678", false) != "");
  s(30); CHECK(in("neu") && hat("wartet") && !gespeichert("neu") && wlan::verbinde("zwei", "", true) != ""); wlan::bestaetige(); s(1); CHECK(gespeichert("neu") && hat("\"ok\"") && gespeichert("alt")); s(1200); CHECK(in("neu")); }
static void wechselUnbestaetigt() { start(); s(6); wlan::verbinde("neu", "neuneuneu", false); s(300); CHECK(in("neu")); s(320); CHECK(in("alt") && !gespeichert("neu") && hat("fehler")); }
static void wechselWegfall() {   // neues Netz verschwindet, bevor jemand bestätigt
  start(); s(6); wlan::verbinde("neu", "neuneuneu", false); s(20); CHECK(in("neu")); WiFi.netze["neu"].da = false; s(640); CHECK(in("alt") && !gespeichert("neu")); }
static void wechselFalsch() { start(); s(6); wlan::verbinde("neu", "falschfalsch", false); s(50); CHECK(in("alt") && hat("falsches Passwort") && !gespeichert("neu")); }
static void wechselKeinDhcp() { start(); s(6); WiFi.netze["neu"].dhcp = 1u << 30; wlan::verbinde("neu", "neuneuneu", false); s(90); CHECK(in("alt") && hat("DHCP")); }
static void wechselInsZweiteZurueck() {   // zurück in das Netz, das vorher verbunden war, nicht stur ins erste
  start(); WiFi.netze["alt"].da = false; WiFi.netze["zwei"].pw = "zweizwei"; s(60); wlan::verbinde("neu", "falschfalsch", false); s(50); CHECK(in("zwei")); }
static void apRettung() {   // beide Netze weg; jemand lässt sich beim Eintippen Zeit
  start(); WiFi.netze["alt"].da = false; s(170); CHECK(!wlan::apOffen()); s(15); CHECK(wlan::apOffen());
  CHECK(!hat("altaltalt"));
  wlan::apBenutzt(); wlan::suche(); s(90); CHECK(hat("\"neu\",\"rssi\"")); int b = WiFi.begins; s(30); CHECK(WiFi.begins == b);
  wlan::apBenutzt(); CHECK(wlan::verbinde("neu", "neuneuneu", false) == ""); s(0.5); CHECK(hat("laeuft")); s(10); CHECK(in("neu") && !gespeichert("neu") && hat("wartet")); s(120); CHECK(wlan::apOffen()); wlan::bestaetige(); s(1); CHECK(gespeichert("neu") && hat("\"ok\""));
  s(60); CHECK(!wlan::apOffen() && !WiFi.apAn); s(1200); CHECK(in("neu")); }
static void routerZurueck() {   // Seite bleibt offen und sucht immer wieder: darf die Rückkehr nicht auf Dauer verhindern
  start(); s(6); WiFi.netze["alt"].da = false; s(200); CHECK(wlan::apOffen()); WiFi.netze["alt"].da = true;
  for (int i = 0; i < 12 && !wlan::verbunden(); i++) { wlan::apBenutzt(); s(60); }
  CHECK(in("alt")); s(70); CHECK(!wlan::apOffen()); }
static void routerLangWeg() { start(); s(6); WiFi.netze["alt"].da = false; s(6 * 3600); CHECK(wlan::apOffen()); WiFi.netze["alt"].da = true; s(130); CHECK(in("alt")); }
static void apKaputt() {
  start(); WiFi.netze["alt"].da = false; WiFi.apKaputt = true; s(240); CHECK(!wlan::apOffen() && !WiFi.apAn && WiFi.apVersuche >= 5 && WiFi.apVersuche <= 14);
  WiFi.apKaputt = false; s(10); CHECK(wlan::apOffen()); WiFi.netze["alt"].da = true; s(130); CHECK(in("alt")); }
static void apHand() { start(); s(6); wlan::apOeffnen(); s(5); CHECK(wlan::apOffen() && in("alt")); s(590); CHECK(wlan::apOffen()); s(10); CHECK(!wlan::apOffen() && in("alt") && WiFi.begins == 1); }
static void ohneNetz() { wlanl::Liste l = {}; nvs["netze"] = std::string((char *)&l, sizeof(l)); start(); s(1); CHECK(wlan::apOffen()); wlan::verbinde("neu", "neuneuneu", false); s(10); CHECK(in("neu") && wlan::apOffen()); wlan::bestaetige(); s(2); CHECK(gespeichert("neu")); s(60); CHECK(in("neu") && !wlan::apOffen()); }
static void sucheUndWechsel() { start(); s(6); wlan::suche(); s(0.1); wlan::verbinde("neu", "neuneuneu", false); s(2); CHECK(in("alt")); s(8); CHECK(in("neu")); }
static void loeschen() { start(); s(6); CHECK(wlan::loesche("alt") != ""); CHECK(wlan::loesche("zwei") == ""); CHECK(!gespeichert("zwei") && gespeichert("alt")); s(60); CHECK(in("alt")); }
static void gastnetz() {   // über den AP in ein Netz, in dem das Board keiner erreicht: muss ins alte zurückfinden
  start(); WiFi.netze["alt"].da = false; s(200); wlan::verbinde("neu", "neuneuneu", false); s(60); CHECK(in("neu")); WiFi.netze["alt"].da = true; s(700);
  CHECK(in("alt") && !gespeichert("neu")); }
static void altesNetzHaengt() {   // Trennen schlägt fehl: das alte Netz darf nicht als das neue gelten
  start(); s(6); WiFi.trennenKaputt = true; wlan::verbinde("neu", "neuneuneu", false); s(20); CHECK(!gespeichert("neu") && !hat("wartet")); WiFi.trennenKaputt = false; s(20); CHECK(in("neu") && hat("wartet")); }
static void bestaetigtDannWeg() {
  start(); s(6); wlan::verbinde("neu", "neuneuneu", false); s(20); wlan::bestaetige(); WiFi.netze["neu"].da = false; WiFi.schritt(); s(1); CHECK(gespeichert("neu")); }
static void abbruchVorWechsel() {
  start(); s(6); wlan::verbinde("neu", "neuneuneu", false); s(0.3); WiFi.trenne(200); s(20); CHECK(in("neu") && hat("wartet")); s(620); CHECK(in("alt")); }
int main() {
  struct { const char *n; void (*f)(); } F[] = {
#define X(f) {#f, f}
      X(erstStart), X(zweites), X(schwach), X(grund2), X(wechselOk), X(wechselUnbestaetigt), X(wechselWegfall), X(wechselFalsch), X(wechselKeinDhcp), X(wechselInsZweiteZurueck),
      X(apRettung), X(routerZurueck), X(routerLangWeg), X(apKaputt), X(apHand), X(ohneNetz), X(sucheUndWechsel), X(loeschen), X(gastnetz), X(altesNetzHaengt), X(bestaetigtDannWeg), X(abbruchVorWechsel)};
  int schlecht = 0, n = 0;
  for (auto &f : F)
    for (uint32_t t0 : {50u, 0xFFFFFFFFu - 3000, 0xFFFFFFFFu - 45000, 0xFFFFFFFFu - 200000, 0xFFFFFFFFu - 400000}) {
      fflush(stdout);
      n++;
      if (!fork()) { fall = f.n; T = t0; f.f(); _exit(0); }
      int st;
      wait(&st);
      if (st) { printf("FEHLER in %s, Start bei %u\n", f.n, t0); schlecht++; }
    }
  printf("%d Laeufe, %d Fehler\n", n, schlecht);
  return schlecht != 0;
}

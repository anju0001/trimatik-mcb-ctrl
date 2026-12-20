// src/learn.cpp mit nachgebildeter Uhr: Teilwissen, Neustarts, Lücken, Vorwoche. run_learn.sh
#include <algorithm>
#include <ctime>
#include <map>
#include <string>
#include "Arduino.h"
using std::max;
static time_t wand = 0;
static time_t uhr(void *) { return wand; }
#define time(x) uhr(x)
std::map<std::string, std::string> nvs;
#define private public
#include "../src/learn.cpp"
#include "speicher_sofort.h"
#undef time
uint32_t T = 0;
int sperre = 0;
void lauf(uint32_t) {}
static int meldungen = 0;
static bool uhrDa = true, zeitDa = true;
static int an1 = 6 * 60, ab1 = 22 * 60, gang = 0;   // Programm der Schaltuhr (Heizkreis), Gangfehler in min
static uint8_t kanal() { struct tm l; localtime_r(&wand, &l); int m = l.tm_hour * 60 + l.tm_min - gang; return m >= an1 && m < ab1 ? 0x11 : 0; }
void logbuf::printf(const char *, ...) {}
void notice::add(Level, const char *, ...) { meldungen++; }
bool bus::active() { return false; }
uint32_t bus::msSinceCpuByte() { return 200; }
uint32_t bus::uhrAgeMs(uint8_t) { return uhrDa ? 500 : UINT32_MAX; }
bool bus::uhrValue(uint8_t, uint8_t *v) { *v = kanal(); return uhrDa; }
bool prog::timeValid() { return zeitDa; }
static prog::Program gesetzt[4];
static int schreiben = 0;
static bool espSteuert = false;
void prog::set(int c, const prog::Program &p) { gesetzt[c] = p; schreiben++; }
prog::Program prog::get(int c) { return gesetzt[c]; }
bool control::espKanaele() { return espSteuert; }
#define CHECK(x) do { if (!(x)) { char b[40]; strftime(b, 40, "%a %H:%M", localtime(&wand)); printf("FEHLER Zeile %d (%s): %s\n", __LINE__, b, #x); exit(1); } } while (0)
static void laufe(int min) { for (int i = 0; i < min * 6; i++) { wand += 10; T += 10000; learn::tick(); } }
static void neustart(int ausMin) { memset(&learn::s, 0, sizeof(learn::s)); learn::offen = false; learn::tSave = 0; wand += ausMin * 60; T += 1000; learn::init(); }
int main() {
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1); tzset();
  lern::Fenster f[4];
  struct tm a = {}; a.tm_year = 126; a.tm_mon = 11; a.tm_mday = 19; a.tm_hour = 14; a.tm_min = 31; a.tm_isdst = -1; wand = mktime(&a);   // Samstag
  for (auto &p : gesetzt) for (auto &d : p.day) d.w[0] = {360, 1320};                          // Vorgabe im ESP: 6 bis 22 Uhr
  learn::init(); laufe(10); CHECK(schreiben == 0);
  CHECK(learn::windows(0, 5, f, 4) == 1 && f[0].an == -1 && f[0].ab == -1 && learn::windows(3, 5, f, 4) == 0 && learn::day(5).percent == 1 && !learn::day(5).known);
  laufe(60); int vor = lern::anzahl(learn::s.tag[5]); neustart(3); CHECK(lern::anzahl(learn::s.tag[5]) >= vor - 7); laufe(10); CHECK(lern::anzahl(learn::s.tag[5]) >= vor + 2);   // Neustart kostet nichts
  zeitDa = false; laufe(30); zeitDa = true; laufe(10);
  laufe(8 * 60); CHECK(learn::windows(0, 5, f, 4) == 1 && f[0].an == -1 && f[0].ab == 22 * 60);
  for (int i = 0; i < 12; i++) { laufe(11 * 60 + 7); neustart(2); }                            // eine Woche mit Neustarts
  CHECK(learn::day(6).known && learn::day(0).known && learn::windows(0, 0, f, 4) == 1 && f[0].an == 360 && f[0].ab == 1320);
  CHECK(gesetzt[3].day[0].w[0].off == 0 && gesetzt[3].day[5].w[0].off == 1320);                 // gelernte Tage folgen der Uhr, der erste (Sa) noch nicht
  laufe(1440 * 2); CHECK(learn::day(5).known && learn::complete() && meldungen == 1 && learn::adopt() && gesetzt[0].day[5].w[0].on == 360 && gesetzt[0].day[5].w[0].off == 1320 && gesetzt[3].day[5].w[0].off == 0);
  gang = 2; laufe(1440 * 7); CHECK(learn::complete() && learn::windows(0, 2, f, 4) == 1 && f[0].an == 360 && f[0].ab == 1320 && !learn::day(2).differs && learn::day(2).confirmed >= 1);   // Uhr geht 2 min nach
  gang = 0; meldungen = 0; an1 = 7 * 60; laufe(1440 * 2); CHECK(meldungen == 1); laufe(1440);                        // Programm geändert: das Neue gilt
  CHECK(gesetzt[0].day[6].w[0].on == 420 || gesetzt[0].day[0].w[0].on == 420 || gesetzt[0].day[1].w[0].on == 420);   // übernommen
  schreiben = 0; laufe(1440 * 7); int n7 = schreiben; laufe(1440 * 3); CHECK(schreiben == n7);      // nichts Neues: kein Flash-Zugriff
  learn::ownPrograms(); gesetzt[0].day[3].w[0] = {300, 400}; an1 = 8 * 60; neustart(1); laufe(1440 * 8); CHECK(!learn::follows() && gesetzt[0].day[3].w[0].on == 300);
  espSteuert = true; CHECK(learn::adopt() && gesetzt[0].day[3].w[0].on == 480); an1 = 9 * 60; laufe(1440 * 8); CHECK(gesetzt[0].day[3].w[0].on == 480); espSteuert = false; laufe(10); CHECK(gesetzt[0].day[3].w[0].on == 540);
  // Schaltpunkt in einer langen Lücke: nicht raten
  learn::reset(); espSteuert = true; CHECK(!learn::adopt()); espSteuert = false; CHECK(!learn::day(5).percent); a.tm_mday = 21; a.tm_hour = 5; a.tm_min = 0; a.tm_isdst = -1; wand = mktime(&a); an1 = 6 * 60;
  laufe(30); uhrDa = false; laufe(55); uhrDa = true; laufe(60); CHECK(learn::windows(0, 0, f, 4) == 1 && f[0].an == -1 && f[0].ab == -1);
  uhrDa = false; laufe(90); uhrDa = true; int n = lern::anzahl(learn::s.tag[0]); laufe(5); CHECK(lern::anzahl(learn::s.tag[0]) <= n + 1);   // über 1 h: bleibt offen
  puts("Lern-Test ok");
}

// Zeitgrenzen am Bus A/B, ohne Arduino (am PC testbar). Messwerte: BUSPROTOKOLL.md, uno/bus_emu/emu_log.txt
#pragma once
#include <stdint.h>

namespace buszeit {
// Antwort an die CPU, µs nach dem Ende des Stoppbits: bis ≈ 0,58 ms angenommen, ab ≈ 0,98 ms ignoriert, dazwischen nicht gemessen. Später lieber
// schweigen (25 s ohne Antwort verträgt sie). Stark negativ = die gemessene Startflanke gehört schon zum nächsten Byte.
constexpr int64_t SPAET_US = 600, FRUEH_US = -1500;
inline bool antwortbar(int64_t us) { return us >= FRUEH_US && us <= SPAET_US; }

// Flash-Schreiben hält beide Kerne an. Ein Telegramm dauert ≈ 230 ms mit Lücken bis 35 ms, dann ist ≥ 1,4 s Ruhe: geschrieben wird nur am Anfang
// dieser Ruhe (bis zum nächsten Byte bleiben ≥ 0,9 s) oder wenn die Regelung aus ist. ruhe = ms seit dem letzten Byte der CPU.
inline bool schreibpause(uint32_t ruhe) { return (ruhe >= 100 && ruhe <= 500) || ruhe > 15000; }
}  // namespace buszeit

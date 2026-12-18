// Zu einem Paritäts-/Rahmenfehler des UART-Treibers gehört genau ein Byte. Der Treiber meldet beides getrennt, die Reihenfolge
// ist nicht zugesichert. Ohne Arduino-Abhängigkeit, Test: test_host/.
#pragma once
#include <stdint.h>

struct RxErrorMatcher {
  static constexpr int64_t WINDOW_US = 5000;   // ein Byte dauert 9,2 ms: weiter entfernte Fehler gehören zu einem anderen
  int64_t tErr = 0, tData = 0;
  bool errOpen = false, dataOpen = false;
  // Fehler gemeldet. true = das gerade gelieferte Byte war gestört (schon verarbeitet), sonst ist das nächste gemeint
  bool onError(int64_t now) {
    if (dataOpen && now - tData < WINDOW_US) {
      dataOpen = false;
      return true;
    }
    errOpen = true;
    tErr = now;
    return false;
  }
  // Byte gelesen; errorQueued = direkt dahinter steht schon ein Fehler in der Warteschlange. true = verwerfen
  bool dropByte(int64_t now, bool errorQueued) {
    bool drop = errorQueued || (errOpen && now - tErr < WINDOW_US);
    errOpen = false;
    dataOpen = !drop;
    tData = now;
    return drop;
  }
};

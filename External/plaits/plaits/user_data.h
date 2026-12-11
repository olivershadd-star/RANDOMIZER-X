// Copyright 2021 Emilie Gillet. (MIT, voir LICENSE-plaits)
// RANDOMIZER : version allégée, sans mémoire flash. Les moteurs FM 6 op. utilisent leurs banques d'usine.
#ifndef PLAITS_USER_DATA_H_
#define PLAITS_USER_DATA_H_

#include "stmlib/stmlib.h"

namespace plaits {

class UserData {
 public:
  enum { SIZE = 0x1000 };
  UserData() { }
  ~UserData() { }
  inline const uint8_t* ptr(int) const { return NULL; }
};

}  // namespace plaits

#endif  // PLAITS_USER_DATA_H_

#include "math_utils.h"

#include <stdbool.h>

bool is_a_factor_of_twelve(int number) {
  if (number == 1 || number == 2 || number == 3 || number == 4 || number == 6 || number == 12) { return true; }

  return false;
}
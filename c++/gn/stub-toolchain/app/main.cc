#include <iostream>

#include "greet.h"
#include "math.h"

int main() {
  std::cout << "value=" << greeting_value() << " sum=" << add(1, 2) << "\n";
  return 0;
}

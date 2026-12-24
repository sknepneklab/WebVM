#include <cstdlib>

#include "check.hpp"

// webvm_tests          all tests
// webvm_tests i n      every n-th test, starting from number i
int main(int argc, char** argv)
{
  if (argc == 3)
    return check::run(std::atoi(argv[1]), std::atoi(argv[2]));
  return check::run();
}

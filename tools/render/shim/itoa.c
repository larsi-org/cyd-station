// itoa.c: itoa and utoa, which the core's WString.cpp uses and glibc lacks.
#include <stdlib.h>
char *ltoa(long value, char *result, int base);
char *ultoa(unsigned long value, char *result, int base);
char *itoa(int value, char *result, int base) { return ltoa(value, result, base); }
char *utoa(unsigned value, char *result, int base) { return ultoa(value, result, base); }

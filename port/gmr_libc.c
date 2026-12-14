/* The few C library calls the runner makes that neither the firmware ABI
   (through the SDK bridge) nor the toolchain's libm provides. */
#include <stdlib.h>
#include <string.h>

double atof(const char *s) { return strtod(s, NULL); }

char *strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

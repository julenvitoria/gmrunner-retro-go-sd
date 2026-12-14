/* gm_fmt_fixed / gm_fmt_g15 against the C library's printf, which they
   stand in for on the console:  make test */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int gm_fmt_fixed(char *b, size_t cap, double x, int prec);
int gm_fmt_g15(char *b, size_t cap, double x);

static unsigned long bad, n;

static void check(double x)
{
    char a[128], b[128];
    static const int precs[] = { 0, 2, 6 };
    for (int k = 0; k < 3; k++) {
        snprintf(a, sizeof a, "%.*f", precs[k], x);
        gm_fmt_fixed(b, sizeof b, x, precs[k]);
        n++;
        if (strcmp(a, b) && bad++ < 20) printf("%%.%df %.17g: printf '%s', ours '%s'\n", precs[k], x, a, b);
    }
    snprintf(a, sizeof a, "%.15g", x);
    gm_fmt_g15(b, sizeof b, x);
    n++;
    if (strcmp(a, b) && bad++ < 20) printf("%%.15g %.17g: printf '%s', ours '%s'\n", x, a, b);
}

int main(void)
{
    static const double special[] = { 0.0, -0.0, 0.5, 1.5, 2.5, -0.5, 0.125, 0.375, 1.005,
        0.015, 0.025, 2.675, 1e15, 1e15 - 1, 123456789012345.6, 999999.9999995, 0.0001,
        0.00009999999999999999, 1e-5, 3.14159265358979, 1.0 / 3, 2.0 / 3, 1e300, -1e300,
        9.0e18, 4294967296.0, -7.25, 1.0000005, 0.0000005, 0.0000015, 0.0000025 };
    for (size_t k = 0; k < sizeof special / sizeof special[0]; k++) check(special[k]);
    srand(1);
    for (long i = 0; i < 2000000; i++) {
        double x;
        switch (i % 5) {
        case 0: x = (rand() % 2000001 - 1000000) / 8.0; break;                 /* exact ties */
        case 1: x = (rand() % 200001 - 100000) / 1000.0; break;                /* 3 decimals */
        case 2: x = ((double)rand() / RAND_MAX - 0.5) * pow(10, rand() % 20 - 4); break;
        case 3: x = (rand() % 100000) / 100.0 + 0.005; break;                  /* near halves */
        default: { uint64_t u = ((uint64_t)rand() << 33) ^ ((uint64_t)rand() << 11) ^ (uint64_t)rand();
                   memcpy(&x, &u, 8); if (!isfinite(x) || fabs(x) > 1e17) x = fmod(x, 1e6); }
        }
        check(x);
    }
    printf("%lu of %lu differ\n", bad, n);
    return bad != 0;
}

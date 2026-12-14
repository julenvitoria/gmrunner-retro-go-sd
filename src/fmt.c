/* Numbers to text, as printf's "%.Nf" and "%.15g" write them, without
   printf: the console's C library (newlib-nano, through the firmware) is
   built without floating-point formatting and writes nothing for them --
   Spelunky's HUD counts were blank. Used on both builds, so the PC's
   regression runs check it.

   Exact where it matters: a value is scaled to an integer of at most 15
   digits (n = a * 10^prec), and fma(a, 10^prec, -n) is the exact remainder
   of that product, so the rounding (half to even, as glibc rounds an exact
   binary value) is decided on the true value, not on a rounded product.
   Out of that range (|x| * 10^prec >= 2^63, or %g's exponent form) it falls
   back to snprintf, which on the console writes nothing -- GameMaker games
   do not print such numbers. */
#include "gm.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const double pow10_tab[23] = {
    1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
    1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22,
};

/* floor(a * s), and whether the exact product is above floor + 1/2 (an
   exact tie is the caller's, half to even): p = a * s
   rounded and e = fma(a, s, -p) its exact error, so p + e is the true
   product; p - floor(p) is exact below 2^52 and a multiple of p's ulp, as
   is 0.5, so their difference outweighs e unless it is zero */
static bool round_up(double a, double s, double *n)
{
    double p = a * s, e = fma(a, s, -p);
    double fl = floor(p), rh = p - fl;
    if (rh == 0 && e < 0) { fl -= 1; rh = 1; }  /* just under an integer */
    *n = fl;
    double d = rh - 0.5;
    return d > 0 || (d == 0 && e > 0);
}

/* round(a * 10^prec), half to even on the exact product; false when it
   does not fit an exact 53-bit integer */
static bool scaled(double a, int prec, uint64_t *out)
{
    double s = pow10_tab[prec];
    if (!(a * s < 4.0e15)) return false;
    double n;
    bool up = round_up(a, s, &n);
    uint64_t u = (uint64_t)n;
    double p = a * s, e = fma(a, s, -p);
    if (!up && p - floor(p) == 0.5 && e == 0 && (u & 1)) up = true;   /* an exact tie */
    *out = u + up;
    return true;
}

/* ip, a point, then f as prec digits */
static int put_parts(char *b, size_t cap, bool neg, uint64_t ip, uint64_t f, int prec)
{
    /* written backwards from the end of d, in 32-bit arithmetic where the
       numbers fit (the console has no 64-bit divide: a library call each
       digit), and copied out as snprintf would: at most cap - 1, then 0 */
    char d[48];
    int n = 0;
    if (f <= 0xFFFFFFFFu) {
        uint32_t f32 = (uint32_t)f;
        for (int i = 0; i < prec; i++) { d[47 - n++] = (char)('0' + f32 % 10); f32 /= 10; }
    } else
        for (int i = 0; i < prec; i++) { d[47 - n++] = (char)('0' + f % 10); f /= 10; }
    if (prec > 0) d[47 - n++] = '.';
    while (ip > 0xFFFFFFFFu) { d[47 - n++] = (char)('0' + ip % 10); ip /= 10; }
    uint32_t i32 = (uint32_t)ip;
    do { d[47 - n++] = (char)('0' + i32 % 10); i32 /= 10; } while (i32);
    if (neg) d[47 - n++] = '-';
    if (cap) {
        size_t m = (size_t)n < cap - 1 ? (size_t)n : cap - 1;
        memcpy(b, d + 48 - n, m);
        b[m] = 0;
    }
    return n;
}

/* u as decimal digits with a point prec digits from the right */
static int put_fixed(char *b, size_t cap, bool neg, uint64_t u, int prec)
{
    uint64_t s = 1;
    for (int i = 0; i < prec; i++) s *= 10;
    return put_parts(b, cap, neg, u / s, u % s, prec);
}

/* "%.<prec>f": the integer part is exact as it is, and the fraction (exact
   too, a - floor(a)) is what gets rounded -- its product with 10^prec stays
   under 2^53 for prec <= 15, where fma's remainder is exact */
int gm_fmt_fixed(char *b, size_t cap, double x, int prec)
{
    if (isnan(x)) return snprintf(b, cap, "%s", signbit(x) ? "-nan" : "nan");
    if (isinf(x)) return snprintf(b, cap, "%s", x < 0 ? "-inf" : "inf");
    double a = fabs(x);
    if (prec < 0 || prec > 15 || !(a < 1.8e19)) return snprintf(b, cap, "%.*f", prec, x);
    double ipd = floor(a), fr = a - ipd, s = pow10_tab[prec];
    uint64_t ip = (uint64_t)ipd;
    double nf;
    bool up = round_up(fr, s, &nf);
    uint64_t f = (uint64_t)nf, one = (uint64_t)s;
    double p = fr * s, e = fma(fr, s, -p);
    bool odd = prec > 0 ? (f & 1) : (ip & 1);   /* the parity of the whole scaled value */
    if (!up && p - floor(p) == 0.5 && e == 0 && odd) up = true;       /* an exact tie */
    f += up;
    if (f >= one) { f -= one; ip++; }
    return put_parts(b, cap, signbit(x) != 0, ip, f, prec);
}

int gm_fmt_g15(char *b, size_t cap, double x)
{
    if (isnan(x) || isinf(x)) return gm_fmt_fixed(b, cap, x, 0);
    double a = fabs(x);
    if (a == 0) return snprintf(b, cap, "%s", signbit(x) ? "-0" : "0");
    int e = (int)floor(log10(a));
    if (a < pow(10, e)) e--;                     /* log10 a hair high */
    else if (a >= pow(10, e + 1)) e++;
    if (e < -4 || e >= 15) return snprintf(b, cap, "%.15g", x);
    int prec = 14 - e;                           /* 15 significant digits */
    uint64_t u;
    if (prec > 22 || !scaled(a, prec, &u)) return snprintf(b, cap, "%.15g", x);
    if (u >= 1000000000000000ull) {              /* rounded up to the next decade */
        if (e + 1 >= 15) return snprintf(b, cap, "%.15g", x);
        prec--;
        if (prec < 0 || !scaled(a, prec, &u)) return snprintf(b, cap, "%.15g", x);
    }
    while (prec > 0 && u % 10 == 0) { u /= 10; prec--; }   /* %g drops trailing zeros */
    return put_fixed(b, cap, signbit(x) != 0, u, prec);
}

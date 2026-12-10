#ifndef EAGLE_MATH_H_
#define EAGLE_MATH_H_

#include <stdint.h>
#include <stddef.h>

#include <immintrin.h>
#include "elk.h"

/*---------------------------------------------------------------------------------------------------------------------------
 *
 *                                                          Math
 *
 *-------------------------------------------------------------------------------------------------------------------------*/

#define EAGLE_POS_INF __builtin_inf()
#define EAGLE_NEG_INF (-__builtin_inf())
#define EAGLE_NAN     __builtin_nan("")

/*---------------------------------------------------------------------------------------------------------------------------
 *
 *                                                        Scalar
 *
 *-------------------------------------------------------------------------------------------------------------------------*/
#define eagle_isnan(x) eagle_isnan_bits(x)
static inline f64 eagle_nextafter(f64 x, f64 y);
static inline i64 f64_ulp_distance(f64 a, f64 b);
static inline b32 eagle_isnan_bits(f64 x);
static inline f64 eagle_nearbyint(f64 x);

static inline void eagle_twosum(f64 a, f64 b, f64 *s, f64 *e);

#define eagle_softplus(x) eagle_log1pexp(x)
static inline f64 eagle_exp(f64 x);                 /* exp(x)                                 */
static inline f64 eagle_expm1(f64 x);               /* exp(x) - 1                             */
static inline f64 eagle_log(f64 x);                 /* ln(x)                                  */
static inline f64 eagle_log1p(f64 x);               /* ln(1 + x)                              */
static inline f64 eagle_log1mexp(f64 x);            /* ln(1 - exp(-x))                        */ /* NOTE: common alternative formulations */
static inline f64 eagle_log1pexp(f64 x);            /* ln(1 + exp(x))                         */

/*---------------------------------------------------------------------------------------------------------------------------
 *
 *                                                         AVX2
 *
 *-------------------------------------------------------------------------------------------------------------------------*/
#ifdef __AVX2__

static inline __m256d eagle_avx2_negate_pd(__m256d v);
static inline void eagle_avx2_twosum_pd(__m256d a, __m256d b, __m256d *s, __m256d *e);

static inline __m256d eagle_avx2_exp_pd(__m256d x);
static inline __m256d eagle_avx2_expm1_pd(__m256d x);
static inline __m256d eagle_avx2_log_pd(__m256d x);
static inline __m256d eagle_avx2_log1p_pd(__m256d x);
static inline __m256d eagle_avx2_log1mexp_pd(__m256d x);
static inline __m256d eagle_avx2_log1pexp_pd(__m256d x);

#endif

/*---------------------------------------------------------------------------------------------------------------------------
 *
 *                                                        AVX512
 *
 *-------------------------------------------------------------------------------------------------------------------------*/
#if ELK_AVX_512 

static inline __m512d eagle_avx512_negate_pd(__m512d v);
static inline __m512d eagle_avx512_twosum_pd(__m512d a, __m512d b, __m512d *out_e);

static inline __m512d eagle_avx512_exp_pd(__m512d x);
static inline __m512d eagle_avx512_expm1_pd(__m512d x);
static inline __m512d eagle_avx512_log_pd(__m512d x);
static inline __m512d eagle_avx512_log1p_pd(__m512d x);
static inline __m512d eagle_avx512_log1mexp_pd(__m512d x);
static inline __m512d eagle_avx512_log1pexp_pd(__m512d x);

#endif

/*---------------------------------------------------------------------------------------------------------------------------
 *
 *                                                    Implementations
 *
 *-------------------------------------------------------------------------------------------------------------------------*/

static inline f64
eagle_nextafter(f64 x, f64 y) 
{
    /* Handle NaNs */
    if (x != x || y != y) return x + y; 
    if (x == y) return y;

    /* View double bits as a 64-bit unsigned integer */
    union { f64 d; u64 u; } ux;
    ux.d = x;

    if (x == 0.0)
    {
        /* From 0, step to the smallest subnormal magnitude */
        /* Sign is determined by the direction of y         */
        ux.u = 1ULL; 
        if (y < 0.0) ux.u |= 0x8000000000000000ULL;
        return ux.d;
    }

    /* Determine if we need to increase or decrease the absolute magnitude */
    /* x > 0 and x < y  --> Increase magnitude                             */
    /* x < 0 and x > y  --> Increase magnitude (becomes more negative)     */
    if ((x > 0.0) == (x < y))
    {
        ux.u++; /* Incrementing moves magnitude away from 0 */
    } else {
        ux.u--; /* Decrementing moves magnitude toward 0    */
    }

    return ux.d;
}

static inline i64
f64_ulp_distance(f64 a, f64 b)
{
    if (a == b || (eagle_isnan(a) && eagle_isnan(b))) { return 0; }

    /* Make both numbers positive for the integer view (or handle the sign bit carefully) */
    union { f64 f; i64 i; } ua = {a}, ub = {b};

    /* Two's-complement ordering of IEEE-754 numbers (this is the standard integer-distance trick) */
    if (ua.i < 0) { ua.i = 0x8000000000000000LL - ua.i; }
    if (ub.i < 0) { ub.i = 0x8000000000000000LL - ub.i; }

    i64 dist = ua.i - ub.i;
    return dist < 0 ? -dist : dist;
}

static inline b32 
eagle_isnan_bits(f64 x)
{
    union { f64 d; u64 u; } pun;
    
    pun.d = x;
    /* Exponent mask: 0x7FF0000000000000ULL and Mantissa mask: 0x000FFFFFFFFFFFFFULL */
    return ((pun.u & 0x7FF0000000000000ULL) == 0x7FF0000000000000ULL) & ((pun.u & 0x000FFFFFFFFFFFFFULL) != 0ULL);
}


static inline f64
eagle_nearbyint(f64 x)
{
    /* 2^52 represents the threshold where a f64 no longer has fractional bits */
    f64 const magic = +0x1.0000000000000p+0052;
    
    /* Handle negative numbers by tracking the sign bit */
    /* This ensures correct behavior and preserves signed zeros (-0.0) */
    f64 abs_x = (x < 0.0) ? -x : x;

    if (abs_x < magic)
    {
        f64 r = abs_x + magic;
        r -= magic;
        return (x < 0.0) ? -r : r;
    }
    
    /* If x is already larger than 2^52, it has no fractional part, 
       or it is already an Inf/NaN. Return it unmodified. */
    return x;
}

static inline void
eagle_twosum(f64 a, f64 b, f64 *s, f64 *e)
{
    f64 sum = a + b;
    f64 b_virtual = sum - a;
    f64 a_virtual = sum - b_virtual;
    f64 b_roundoff = b - b_virtual;
    f64 a_roundoff = a - a_virtual;
    *s = sum;
    *e = a_roundoff + b_roundoff;
}

static inline f64
eagle_exp(f64 x)
{
    /* High-precision constants for splitting LN(2) into HI and LO parts */
    f64 const INV_LN2 = +0x1.71547652b82fe0p+0000;
    f64 const LN2_HI  = +0x1.62e42fee000000p-0001;
    f64 const LN2_LO  = +0x1.a39ef35793c760p-0033;
    
    f64 const MAX_EXP   = +0x1.62e42fefa39efp+0009;  /* ~709.78 */
    f64 const MIN_EXP   = -0x1.74910d52d3050p+0009;  /* ~745.13 */

    /* Special value detection and early exits */
    if (eagle_isnan(x)) { return x; }
    if (x == EAGLE_POS_INF || x > MAX_EXP) { return EAGLE_POS_INF; }
    if (x == EAGLE_NEG_INF || x < MIN_EXP) { return 0.0; }

    /* Accurate range reduction: x = n * ln(2) + r */
    /* Using eagle_nearbyint() to match _MM_FROUND_TO_NEAREST_INT without exceptions */
    f64 n = eagle_nearbyint(x * INV_LN2);

    /* Calculate remainder carefully using scalar FMA: r = x - n*LN2_HI - n*LN2_LO */
    f64 r;
    _mm_store_sd(&r, _mm_fnmadd_sd(_mm_set_sd(n), _mm_set_sd(LN2_HI), _mm_set_sd(x)));
    _mm_store_sd(&r, _mm_fnmadd_sd(_mm_set_sd(n), _mm_set_sd(LN2_LO), _mm_set_sd(r)));

    f64 const c09l = 0x1.371bb70c11fd8p-19;
    f64 const c08l = 0x1.9ad7f06ab6618p-16;
    f64 const c07l = 0x1.9fd65727958aep-13;
    f64 const c06l = 0x1.6c14b0aec9193p-10;
    f64 const c05l = 0x1.11110712f74ebp-7;
    f64 const c04l = 0x1.5555551aae84p-5;
    f64 const c03l = 0x1.5555555491ae9p-3;
    f64 const c02l = 0x1.fffffffffd7c4p-2;
    f64 const c01l = 0x1.fffffffffffd2p-1;
    f64 const c00l = 0x1p0;

    f64 const c09h = 0x1.b72fde7b498c9p-19;
    f64 const c08h = 0x1.99a0d03600795p-16;
    f64 const c07h = 0x1.a06e2e53e86d7p-13;
    f64 const c06h = 0x1.6c1432730a797p-10;
    f64 const c05h = 0x1.11111d48408f8p-7;
    f64 const c04h = 0x1.5555550f11a18p-5;
    f64 const c03h = 0x1.555555563995cp-3;
    f64 const c02h = 0x1.fffffffffd292p-2;
    f64 const c01h = 0x1.0000000000019p0;
    f64 const c00h = 0x1p0;

    f64 pl = c09l;
    pl = __builtin_fma(pl, r, c08l);
    pl = __builtin_fma(pl, r, c07l);
    pl = __builtin_fma(pl, r, c06l);
    pl = __builtin_fma(pl, r, c05l);
    pl = __builtin_fma(pl, r, c04l);
    pl = __builtin_fma(pl, r, c03l);
    pl = __builtin_fma(pl, r, c02l);
    pl = __builtin_fma(pl, r, c01l);
    pl = __builtin_fma(pl, r, c00l);

    f64 ph = c09h;
    ph = __builtin_fma(ph, r, c08h);
    ph = __builtin_fma(ph, r, c07h);
    ph = __builtin_fma(ph, r, c06h);
    ph = __builtin_fma(ph, r, c05h);
    ph = __builtin_fma(ph, r, c04h);
    ph = __builtin_fma(ph, r, c03h);
    ph = __builtin_fma(ph, r, c02h);
    ph = __builtin_fma(ph, r, c01h);
    ph = __builtin_fma(ph, r, c00h);

    f64 p = r < 0.0 ? pl : ph;

    /* Safe Scale Back: exp(x) = p * 2^n */
    /* To maintain bit-for-bit parity with the vector logic under extreme scales,
       we split the scale factor into two halves to completely safe-guard against 
       intermediate overflow or subnormal underflow. */
    i32 const n_int = (int)n;
    i32 const n1 = n_int / 2;
    i32 const n2 = n_int - n1;

    /* Build 2^n1 and 2^n2 directly via bit manipulation */
    u64 const biased_n1 = (u64)(n1 + 1023) << 52;
    u64 const biased_n2 = (u64)(n2 + 1023) << 52;
    
    /* TODO: Use a pun instead of a memcpy */
    f64 twon1, twon2;
    __builtin_memcpy(&twon1, &biased_n1, sizeof(f64));
    __builtin_memcpy(&twon2, &biased_n2, sizeof(f64));

    /* Sequentially apply scaling to safely approach subnormals or maximum limits */
    return (p * twon1) * twon2;
}

static inline f64
eagle_expm1(f64 x)
{
    /* High-precision constants for splitting LN(2) into HI and LO parts */
    f64 const INV_LN2 = +0x1.71547652b82fe0p+0000;
    f64 const LN2_HI  = +0x1.62e42fee000000p-0001;
    f64 const LN2_LO  = +0x1.a39ef35793c760p-0033;

    f64 const MAX_EXP = +0x1.62e42fefa39efp+0009; /* ~ 709.78 */
    f64 const MIN_EXP = -0x1.2b708872320e1p+0005; /* ~ -37.43 */

    /* Special value detection and early exits */
    if (eagle_isnan(x)) { return x; }
    if (x == EAGLE_POS_INF || x > MAX_EXP) { return EAGLE_POS_INF; }
    if (x == EAGLE_NEG_INF || x < MIN_EXP) { return -1.0; }

    /* Accurate range reduction: x = n * ln(2) + (r + r_err) */
    f64 const n = eagle_nearbyint(x * INV_LN2);

    f64 r_hi, r_lo;
    _mm_store_sd(&r_hi, _mm_fnmadd_sd(_mm_set_sd(n), _mm_set_sd(LN2_HI), _mm_set_sd(x)));
    _mm_store_sd(&r_lo, _mm_mul_sd(_mm_set_sd(-n), _mm_set_sd(LN2_LO)));

    /* FastTwoSum (|r_hi| >= |r_lo| whenever n != 0) to retain full low-bit tail */
    f64 const r     = r_hi + r_lo;
    f64 const r_err = (r_hi - r) + r_lo;

    /* Taylor coefficients 1/2! through 1/15! */
    f64 const c00 = 0x1.0000000000000p-1;  /* 1 / 2!  */
    f64 const c01 = 0x1.5555555555555p-3;  /* 1 / 3!  */
    f64 const c02 = 0x1.5555555555555p-5;  /* 1 / 4!  */
    f64 const c03 = 0x1.1111111111111p-7;  /* 1 / 5!  */
    f64 const c04 = 0x1.6c16c16c16c17p-10; /* 1 / 6!  */
    f64 const c05 = 0x1.a01a01a01a01ap-13; /* 1 / 7!  */
    f64 const c06 = 0x1.a01a01a01a01ap-16; /* 1 / 8!  */
    f64 const c07 = 0x1.71de3a556c734p-19; /* 1 / 9!  */
    f64 const c08 = 0x1.27e4fb7789f5cp-22; /* 1 / 10! */
    f64 const c09 = 0x1.ae64567f544e4p-26; /* 1 / 11! */
    f64 const c10 = 0x1.1eed8eff8d898p-29; /* 1 / 12! */
    f64 const c11 = 0x1.6124613a86d09p-33; /* 1 / 13! */
    f64 const c12 = 0x1.93974a8c07c9dp-37; /* 1 / 14! */
    f64 const c13 = 0x1.ae7f3e733b81fp-41; /* 1 / 15! */

    /* Estrin's scheme polynomial evaluation for p(r) = sum_{k=2}^{15} r^(k-2) / k! */
    f64 const r2  = r * r;
    f64 const r4  = r2 * r2;
    f64 const r8  = r4 * r4;
    f64 const r12 = r8 * r4;

    f64 const t0 = __builtin_fma(c01, r, c00);
    f64 const t1 = __builtin_fma(c03, r, c02);
    f64 const t2 = __builtin_fma(c05, r, c04);
    f64 const t3 = __builtin_fma(c07, r, c06);
    f64 const t4 = __builtin_fma(c09, r, c08);
    f64 const t5 = __builtin_fma(c11, r, c10);
    f64 const t6 = __builtin_fma(c13, r, c12);

    f64 const s0 = __builtin_fma(t1, r2, t0);
    f64 const s1 = __builtin_fma(t3, r2, t2);
    f64 const s2 = __builtin_fma(t5, r2, t4);

    f64 p = __builtin_fma(s1, r4, s0);
    p     = __builtin_fma(s2, r8, p);
    p     = __builtin_fma(t6, r12, p);

    /* Reconstruct p_hi + p_lo = r + r^2 * p + r_err * (1 + p_hi) */
    f64 const p_hi = __builtin_fma(p, r2, r);
    f64 p_lo       = __builtin_fma(p, r2, r - p_hi);
    p_lo           = __builtin_fma(r_err, 1.0 + p_hi, p_lo);

    /* Safe Scale Back: exp(x) - 1 = 2^n * (1 + p_hi + p_lo) - 1 */
    i32 const n_int = (i32)n;
    i32 const n1    = n_int / 2;
    i32 const n2    = n_int - n1;

    u64 const biased_n1 = (u64)(n1 + 1023) << 52;
    u64 const biased_n2 = (u64)(n2 + 1023) << 52;
    u64 const biased_n  = (u64)(n_int + 1023) << 52;

    f64 twon1, twon2, scale;
    __builtin_memcpy(&twon1, &biased_n1, sizeof(f64));
    __builtin_memcpy(&twon2, &biased_n2, sizeof(f64));
    __builtin_memcpy(&scale, &biased_n, sizeof(f64));

    if (n_int == 0)
    {
        /* Exact fast path near zero: r_err is 0, return p_hi + p_lo */
        return p_hi + p_lo;
    }
    else if (n_int > 53)
    {
        f64 const one_p_hi  = 1.0 + p_hi;
        f64 const one_p_err = p_hi - (one_p_hi - 1.0);

        f64 const mantissa = one_p_hi + (one_p_err + p_lo);
        return (mantissa * twon1) * twon2;
    }
    else
    {
        /* For -52 <= n_int <= 53 (n != 0), scale_m1 = scale - 1.0 is exact */
        f64 const scale_m1 = scale - 1.0;

        /* scale is an exact power of 2, so prod_hi = scale * p_hi is exact (zero rounding error!) */
        f64 const prod_hi = scale * p_hi;

        /* TwoSum(scale_m1, prod_hi) recovers the exact rounding error s_lo */
        f64 const s_hi = scale_m1 + prod_hi;
        f64 const z    = s_hi - scale_m1;
        f64 const s_lo = (scale_m1 - (s_hi - z)) + (prod_hi - z);

        /* Combine all low-order terms in a single FMA, then add to s_hi ONCE */
        f64 const low = __builtin_fma(scale, p_lo, s_lo);
        return s_hi + low;
    }
}

static inline f64
eagle_log_dd(f64 x, f64 *out_lo)
{
#define SQRT2 +0x1.6a09e667f3bcdp+0

    union
    {
        f64 x;
        u64 bits;
    } pun, significand;

    pun.x = x;

    u64 raw_exponent = (pun.bits >> 52) & 0x7FF;
    i32 exponent = 0;

    /* Normalize subnormals into [1.0, 2.0) by scaling up by 2^54 */
    if(__builtin_expect(raw_exponent == 0, 0))
    {
        pun.x *= 0x1p54;
        raw_exponent = (pun.bits >> 52) & 0x7FF;
        exponent = -54;
    }

    u64 mantissa = pun.bits & 0x000FFFFFFFFFFFFFULL;
    exponent += (i32)(raw_exponent - 1023);
    significand.bits = (1023ULL << 52) | mantissa;

    /* Map [1.0, 2.0) -> [sqrt(2)/2, sqrt(2)) */
    f64 s = significand.x;
    i32 adj = (s >= SQRT2);
    exponent += adj;
    s *= adj ? 0.5 : 1.0;

    f64 const z = s - 1.0;

    /* Compute f = z / (2 + z) to double-double precision (f_hi + f_lo) */
    f64 const denom = 2.0 + z;
    f64 const f_hi = z / denom;
    f64 const rem = __builtin_fma(-f_hi, 2.0, z) - f_hi * z;
    f64 const f_lo = rem / denom;

    f64 const f2 = f_hi * f_hi;

    f64 const Lg1 = 0x1.5555555555594p-1;
    f64 const Lg2 = 0x1.999999997f733p-2;
    f64 const Lg3 = 0x1.249249423bc69p-2;
    f64 const Lg4 = 0x1.c71c51d5e1a8fp-3;
    f64 const Lg5 = 0x1.746648289dbfcp-3;
    f64 const Lg6 = 0x1.39a0e50a4daf7p-3;
    f64 const Lg7 = 0x1.2f0d0a2a8996cp-3;

    f64 R = Lg7;
    R = __builtin_fma(R, f2, Lg6);
    R = __builtin_fma(R, f2, Lg5);
    R = __builtin_fma(R, f2, Lg4);
    R = __builtin_fma(R, f2, Lg3);
    R = __builtin_fma(R, f2, Lg2);
    R = __builtin_fma(R, f2, Lg1);
    R *= f2;

    /* Exact z^2 / 2 = hfsq_hi + hfsq_lo */
    f64 const hfsq_hi = 0.5 * z * z;
    f64 const hfsq_lo = __builtin_fma(0.5 * z, z, -hfsq_hi);

    /* log(1 + z) = z - hfsq + f * (hfsq + R) */
    f64 const tail = __builtin_fma(f_hi, hfsq_hi + R, f_lo * (hfsq_hi + R) - hfsq_lo);

    /* FastTwoSum(z, -hfsq_hi) since |z| >= |hfsq_hi| on [sqrt(2)/2 - 1, sqrt(2) - 1] */
    f64 const s_hi = z - hfsq_hi;
    f64 const s_lo = (z - s_hi) - hfsq_hi + tail;

    f64 const LN2_HI = 0x1.62e42fefa39efp-1;   /* 53 bits   */
    f64 const LN2_LO = 0x1.abc9e3b39803fp-56;  /* remainder */

    f64 const k = (f64)exponent;
    f64 const p_hi = __builtin_fma(k, LN2_HI, s_hi);
    f64 const p_err = __builtin_fma(k, LN2_HI, -p_hi) + s_hi;
    f64 const p_lo = __builtin_fma(k, LN2_LO, p_err + s_lo);

    /* Normalize (p_hi, p_lo) */
    f64 const hi = p_hi + p_lo;
    *out_lo = (p_hi - hi) + p_lo;
    return hi;

#undef SQRT2
}

static inline f64
eagle_log(f64 x)
{
    if(eagle_isnan(x) | (x < 0.0)) { return EAGLE_NAN; }
    if(x == 0.0) { return EAGLE_NEG_INF; }
    if(x == EAGLE_POS_INF) { return EAGLE_POS_INF; }

    f64 lo;
    f64 hi = eagle_log_dd(x, &lo);
    return hi + lo;
}

static inline f64
eagle_log1p(f64 x)
{

    if(eagle_isnan(x) | (x < -1.0)) { return EAGLE_NAN; }
    if(x == -1.0) { return EAGLE_NEG_INF; }
    if(x == EAGLE_POS_INF) { return EAGLE_POS_INF; }

    f64 const small_x_range_low = -0x1.2bec333018867p-2;
    f64 const small_x_range_high = 0x1.a827999fcef32p-2;

    if((x >= small_x_range_low) & (x <= small_x_range_high))
    {

        f64 const c00 = -0x1p-1;
        f64 const c01 = 0x1.555555555555dp-2;
        f64 const c02 = -0x1.fffffffffff96p-3;
        f64 const c03 = 0x1.9999999997539p-3;
        f64 const c04 = -0x1.555555555cabap-3;
        f64 const c05 = 0x1.249249262df8ap-3;
        f64 const c06 = -0x1.fffffffbce703p-4;
        f64 const c07 = 0x1.c71c70bc068a6p-4;
        f64 const c08 = -0x1.9999999c93ea6p-4;
        f64 const c09 = 0x1.745d4634b62aep-4;
        f64 const c10 = -0x1.5555832c1a87ap-4;
        f64 const c11 = 0x1.3b0eeabfe4366p-4;
        f64 const c12 = -0x1.2489989b9a832p-4;
        f64 const c13 = 0x1.1159011b4deb6p-4;
        f64 const c14 = -0x1.00c09795798c4p-4;
        f64 const c15 = 0x1.dd75dae546896p-5;
        f64 const c16 = -0x1.b59d93cf0b7fdp-5;
        f64 const c17 = 0x1.b9138d908b63bp-5;
        f64 const c18 = -0x1.fcf84fe53897bp-5;
        f64 const c19 = 0x1.d44165bff8e26p-5;
        f64 const c20 = -0x1.978d46ca90ecbp-6;

        f64 const x2  = x * x;
        f64 const x4  = x2 * x2;
        f64 const x8  = x4 * x4;
        f64 const x16 = x8 * x8;

        f64 const t0  = __builtin_fma(c01, x, c00);
        f64 const t1  = __builtin_fma(c03, x, c02);
        f64 const t2  = __builtin_fma(c05, x, c04);
        f64 const t3  = __builtin_fma(c07, x, c06);
        f64 const t4  = __builtin_fma(c09, x, c08);
        f64 const t5  = __builtin_fma(c11, x, c10);
        f64 const t6  = __builtin_fma(c13, x, c12);
        f64 const t7  = __builtin_fma(c15, x, c14);
        f64 const t8  = __builtin_fma(c17, x, c16);
        f64 const t9  = __builtin_fma(c19, x, c18);
        f64 const t10 = c20;

        f64 const s0 = __builtin_fma(t1, x2, t0);   /* 0–3              */
        f64 const s1 = __builtin_fma(t3, x2, t2);   /* 4–7              */
        f64 const s2 = __builtin_fma(t5, x2, t4);   /* 8–11             */
        f64 const s3 = __builtin_fma(t7, x2, t6);   /* 12–15            */
        f64 const s4 = __builtin_fma(t9, x2, t8);   /* 16–19            */

        f64 const u0 = __builtin_fma(s1, x4, s0);   /* 0–7              */
        f64 const u1 = __builtin_fma(s3, x4, s2);   /* 8–15             */

        f64 p = __builtin_fma(u1, x8, u0);          /* 0–15             */
        f64 const v = __builtin_fma(t10, x4, s4);   /* 16–20 (relative) */
        p = __builtin_fma(v, x16, p);

        return __builtin_fma(p, x2, x);
    }
    else
    {
        f64 s_hi, s_lo;
        eagle_twosum(1.0, x, &s_hi, &s_lo);

        f64 log_lo;
        f64 log_hi = eagle_log_dd(s_hi, &log_lo);

        f64 corr = s_lo / s_hi;
        return log_hi + (log_lo + corr);
    }
}

static inline f64
eagle_log1mexp(f64 x)
{

    if(eagle_isnan(x) | (x < 0.0)) { return EAGLE_NAN; }
    if(x == 0.0) { return EAGLE_NEG_INF; }
    if(x == EAGLE_POS_INF) { return 0.0; }

    f64 const ln2 = 0x1.62e42fefa39efp-1;   /* ln(2) */

    if(x <= ln2)
    {
        f64 const y = x < 0x1p-52 ? x : -eagle_expm1(-x);
        return eagle_log(y);
    }
    else
    {
        return eagle_log1p(-eagle_exp(-x));
    }
}

static inline f64
eagle_log1pexp(f64 x)
{
    /* ln(DBL_MAX) ≈ 709.782712893384 */
    f64 const LOG_DBL_MAX = 0x1.62e42fefa39efp+9;
    f64 const THR         = 37.0;

    /* Positive candidate: x + log1p(exp(-x)) (for x > THR the correction is < ½ ulp, so we may zero it) */
    f64 expmx = eagle_exp(-x);
    f64 pos   = x + ((x > THR) ? 0.0 : eagle_log1p(expmx));

    /* Negative candidate: log1p(exp(x)) (for x < -THR we prefer the pure exp to preserve gradual underflow) */
    f64 expx  = eagle_exp(x);
    f64 neg   = (x < -THR) ? expx : eagle_log1p(expx);

    /* Select by sign of x  (→ blend / mask move) */
    f64 r = (x >= 0.0) ? pos : neg;

    /* Overflow to +inf  (→ another blend) */
    r = (x > LOG_DBL_MAX) ? EAGLE_POS_INF : r;

    return r;
}

#ifdef __AVX2__

static inline __m256d
eagle_avx2_negate_pd(__m256d v)
{
    /* Creates a vector of [ -0.0, -0.0, -0.0, -0.0 ] (0x8000000000000000ULL per lane) */
    __m256d const sign_mask = _mm256_castsi256_pd(_mm256_set1_epi64x(0x8000000000000000ULL));
    return _mm256_xor_pd(v, sign_mask);
}

static inline void
eagle_avx2_twosum_pd(__m256d a, __m256d b, __m256d *s, __m256d *e)
{
    __m256d sum        = _mm256_add_pd(a, b);
    __m256d b_virtual  = _mm256_sub_pd(sum, a);
    __m256d a_virtual  = _mm256_sub_pd(sum, b_virtual);
    __m256d b_roundoff = _mm256_sub_pd(b, b_virtual);
    __m256d a_roundoff = _mm256_sub_pd(a, a_virtual);
    *s = sum;
    *e = _mm256_add_pd(a_roundoff, b_roundoff);
}

static inline __m256d
eagle_avx2_exp_pd(__m256d x)
{
    /* High-precision constants for splitting LN(2) into HI and LO parts */
    __m256d const INV_LN2 = _mm256_set1_pd(+0x1.71547652b82fe0p+0000);
    __m256d const LN2_HI  = _mm256_set1_pd(+0x1.62e42fee000000p-0001);
    __m256d const LN2_LO  = _mm256_set1_pd(+0x1.a39ef35793c760p-0033);
    
    __m256d const MAX_EXP   = _mm256_set1_pd(+0x1.62e42fefa39efp+0009);  /* ~709.78 */
    __m256d const MIN_EXP   = _mm256_set1_pd(-0x1.74910d52d3050p+0009);  /* ~-745.13 */

    /* Special value detection */
    __m256d isnan_mask     = _mm256_cmp_pd(x, x, _CMP_NEQ_UQ);
    __m256d overflow_mask  = _mm256_cmp_pd(x, MAX_EXP, _CMP_GT_OQ);
    __m256d underflow_mask = _mm256_cmp_pd(x, MIN_EXP, _CMP_LT_OQ);

    __m256d result = x;  

    result = _mm256_blendv_pd(result, _mm256_set1_pd(EAGLE_POS_INF), overflow_mask);
    result = _mm256_blendv_pd(result, _mm256_set1_pd(0.0), underflow_mask);

    __m256d all_specials = _mm256_or_pd(isnan_mask, _mm256_or_pd(overflow_mask, underflow_mask));
    
    /* Accurate range reduction: x = n * ln(2) + r */
    __m256d n = _mm256_round_pd(_mm256_mul_pd(x, INV_LN2), (_MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC));

    /* Calculate remainder carefully: r = x - n*LN2_HI - n*LN2_LO */
    __m256d r = _mm256_fnmadd_pd(n, LN2_HI, x);
    r = _mm256_fnmadd_pd(n, LN2_LO, r);

    /* Range mask - polynomial is broken into two ranges, a low and a high range */
    __m256d low_mask = _mm256_cmp_pd(r, _mm256_set1_pd(0.0), _CMP_LT_OQ);

    /* Low range polynomial coefficients */
    __m256d const c9l = _mm256_set1_pd(0x1.371bb70c11fd8p-19);
    __m256d const c8l = _mm256_set1_pd(0x1.9ad7f06ab6618p-16);
    __m256d const c7l = _mm256_set1_pd(0x1.9fd65727958aep-13);
    __m256d const c6l = _mm256_set1_pd(0x1.6c14b0aec9193p-10);
    __m256d const c5l = _mm256_set1_pd(0x1.11110712f74ebp-7);
    __m256d const c4l = _mm256_set1_pd(0x1.5555551aae84p-5);
    __m256d const c3l = _mm256_set1_pd(0x1.5555555491ae9p-3);
    __m256d const c2l = _mm256_set1_pd(0x1.fffffffffd7c4p-2);
    __m256d const c1l = _mm256_set1_pd(0x1.fffffffffffd2p-1);
    __m256d const c0l = _mm256_set1_pd(0x1p0);

    /* High range polynomial coefficients */
    __m256d const c9h = _mm256_set1_pd(0x1.b72fde7b498c9p-19);
    __m256d const c8h = _mm256_set1_pd(0x1.99a0d03600795p-16);
    __m256d const c7h = _mm256_set1_pd(0x1.a06e2e53e86d7p-13);
    __m256d const c6h = _mm256_set1_pd(0x1.6c1432730a797p-10);
    __m256d const c5h = _mm256_set1_pd(0x1.11111d48408f8p-7);
    __m256d const c4h = _mm256_set1_pd(0x1.5555550f11a18p-5);
    __m256d const c3h = _mm256_set1_pd(0x1.555555563995cp-3);
    __m256d const c2h = _mm256_set1_pd(0x1.fffffffffd292p-2);
    __m256d const c1h = _mm256_set1_pd(0x1.0000000000019p0);
    __m256d const c0h = _mm256_set1_pd(0x1p0);

    /* Standard Horner Evaluation */
    __m256d pl = c9l;
    pl = _mm256_fmadd_pd(pl, r, c8l);
    pl = _mm256_fmadd_pd(pl, r, c7l);
    pl = _mm256_fmadd_pd(pl, r, c6l);
    pl = _mm256_fmadd_pd(pl, r, c5l);
    pl = _mm256_fmadd_pd(pl, r, c4l);
    pl = _mm256_fmadd_pd(pl, r, c3l);
    pl = _mm256_fmadd_pd(pl, r, c2l);
    pl = _mm256_fmadd_pd(pl, r, c1l);
    pl = _mm256_fmadd_pd(pl, r, c0l);

    __m256d ph = c9h;
    ph = _mm256_fmadd_pd(ph, r, c8h);
    ph = _mm256_fmadd_pd(ph, r, c7h);
    ph = _mm256_fmadd_pd(ph, r, c6h);
    ph = _mm256_fmadd_pd(ph, r, c5h);
    ph = _mm256_fmadd_pd(ph, r, c4h);
    ph = _mm256_fmadd_pd(ph, r, c3h);
    ph = _mm256_fmadd_pd(ph, r, c2h);
    ph = _mm256_fmadd_pd(ph, r, c1h);
    ph = _mm256_fmadd_pd(ph, r, c0h);

    __m256d p = _mm256_blendv_pd(ph, pl, low_mask);

    /* AVX2-compatible arithmetic right shift by 1 for int64 */
    __m128i n_int32  = _mm256_cvtpd_epi32(n); 
    __m256i n_int64  = _mm256_cvtepi32_epi64(n_int32);
    __m256i n1 = _mm256_srli_epi64(n_int64, 1);
    __m256i high_bit = _mm256_and_si256(n_int64, _mm256_set1_epi64x(1ULL << 63));
    n1 = _mm256_or_si256(n1, high_bit);

    __m256i n2 = _mm256_sub_epi64(n_int64, n1);

    /* Build 2^n1 */
    __m256i biased_n1   = _mm256_add_epi64(n1, _mm256_set1_epi64x(1023));
    __m256d twon1       = _mm256_castsi256_pd(_mm256_slli_epi64(biased_n1, 52));

    /* Build 2^n2 */
    __m256i biased_n2   = _mm256_add_epi64(n2, _mm256_set1_epi64x(1023));
    __m256d twon2       = _mm256_castsi256_pd(_mm256_slli_epi64(biased_n2, 52));

    /* Apply scaling sequentially: normal_res = (p * 2^n1) * 2^n2 */
    __m256d normal_res = _mm256_mul_pd(_mm256_mul_pd(p, twon1), twon2);

    /* Blend normal and special results */
    result = _mm256_blendv_pd(normal_res, result, all_specials);

    return result;
}

static inline __m256d
eagle_avx2_expm1_pd(__m256d x)
{
    __m256d const INV_LN2 = _mm256_set1_pd(+0x1.71547652b82fe0p+0000);
    __m256d const LN2_HI  = _mm256_set1_pd(+0x1.62e42fee000000p-0001);
    __m256d const LN2_LO  = _mm256_set1_pd(+0x1.a39ef35793c760p-0033);

    __m256d const MAX_EXP = _mm256_set1_pd(+0x1.62e42fefa39efp+0009);
    __m256d const MIN_EXP = _mm256_set1_pd(-0x1.2b708872320e1p+0005);

    __m256d const ONE     = _mm256_set1_pd(1.0);
    __m256d const NEG_ONE = _mm256_set1_pd(-1.0);
    __m256d const POS_INF = _mm256_set1_pd(EAGLE_POS_INF);

    /* Special-case masks computed up front before clamping x */
    __m256d const mask_nan     = _mm256_cmp_pd(x, x, _CMP_UNORD_Q);
    __m256d const mask_ovf     = _mm256_cmp_pd(x, MAX_EXP, _CMP_GT_OQ);
    __m256d const mask_udf     = _mm256_cmp_pd(x, MIN_EXP, _CMP_LT_OQ);
    __m256d const mask_special = _mm256_or_pd(mask_nan, _mm256_or_pd(mask_ovf, mask_udf));

    /* Clamp working input to [MIN_EXP, MAX_EXP] so n_int never overflows exponent bits */
    __m256d const xc = _mm256_blendv_pd(x, _mm256_setzero_pd(), mask_special);

    /* Range reduction: n = nearbyint(xc * INV_LN2) */
    __m256d const n = _mm256_round_pd(_mm256_mul_pd(xc, INV_LN2),
                                      _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);

    __m256d const r_hi = _mm256_fnmadd_pd(n, LN2_HI, xc);
    __m256d const r_lo = _mm256_fnmadd_pd(n, LN2_LO, _mm256_setzero_pd());

    /* FastTwoSum(r_hi, r_lo) */
    __m256d const r     = _mm256_add_pd(r_hi, r_lo);
    __m256d const r_err = _mm256_add_pd(_mm256_sub_pd(r_hi, r), r_lo);

    /* Taylor coefficients 1/2! .. 1/15! */
    __m256d const c00 = _mm256_set1_pd(0x1.0000000000000p-1);
    __m256d const c01 = _mm256_set1_pd(0x1.5555555555555p-3);
    __m256d const c02 = _mm256_set1_pd(0x1.5555555555555p-5);
    __m256d const c03 = _mm256_set1_pd(0x1.1111111111111p-7);
    __m256d const c04 = _mm256_set1_pd(0x1.6c16c16c16c17p-10);
    __m256d const c05 = _mm256_set1_pd(0x1.a01a01a01a01ap-13);
    __m256d const c06 = _mm256_set1_pd(0x1.a01a01a01a01ap-16);
    __m256d const c07 = _mm256_set1_pd(0x1.71de3a556c734p-19);
    __m256d const c08 = _mm256_set1_pd(0x1.27e4fb7789f5cp-22);
    __m256d const c09 = _mm256_set1_pd(0x1.ae64567f544e4p-26);
    __m256d const c10 = _mm256_set1_pd(0x1.1eed8eff8d898p-29);
    __m256d const c11 = _mm256_set1_pd(0x1.6124613a86d09p-33);
    __m256d const c12 = _mm256_set1_pd(0x1.93974a8c07c9dp-37);
    __m256d const c13 = _mm256_set1_pd(0x1.ae7f3e733b81fp-41);

    /* Estrin's scheme */
    __m256d const r2  = _mm256_mul_pd(r, r);
    __m256d const r4  = _mm256_mul_pd(r2, r2);
    __m256d const r8  = _mm256_mul_pd(r4, r4);
    __m256d const r12 = _mm256_mul_pd(r8, r4);

    __m256d const t0 = _mm256_fmadd_pd(c01, r, c00);
    __m256d const t1 = _mm256_fmadd_pd(c03, r, c02);
    __m256d const t2 = _mm256_fmadd_pd(c05, r, c04);
    __m256d const t3 = _mm256_fmadd_pd(c07, r, c06);
    __m256d const t4 = _mm256_fmadd_pd(c09, r, c08);
    __m256d const t5 = _mm256_fmadd_pd(c11, r, c10);
    __m256d const t6 = _mm256_fmadd_pd(c13, r, c12);

    __m256d const s0 = _mm256_fmadd_pd(t1, r2, t0);
    __m256d const s1 = _mm256_fmadd_pd(t3, r2, t2);
    __m256d const s2 = _mm256_fmadd_pd(t5, r2, t4);

    __m256d p = _mm256_fmadd_pd(s1, r4, s0);
    p         = _mm256_fmadd_pd(s2, r8, p);
    p         = _mm256_fmadd_pd(t6, r12, p);

    /* Reconstruct p_hi + p_lo */
    __m256d const p_hi = _mm256_fmadd_pd(p, r2, r);
    __m256d p_lo       = _mm256_fmadd_pd(p, r2, _mm256_sub_pd(r, p_hi));
    p_lo               = _mm256_fmadd_pd(r_err, _mm256_add_pd(ONE, p_hi), p_lo);

    /* Convert integer n into 64-bit integer lanes via magic-number addition (1.5 * 2^52) */
    __m256d const MAGIC    = _mm256_set1_pd(0x1.8p+52);
    __m256i const n_bits   = _mm256_castpd_si256(_mm256_add_pd(n, MAGIC));
    __m256i const MAGIC_I  = _mm256_castpd_si256(MAGIC);
    __m256i const n_int    = _mm256_sub_epi64(n_bits, MAGIC_I);

    /* Build 2^n, 2^n1, and 2^n2 in 64-bit integer lanes */
    __m256i const BIAS     = _mm256_set1_epi64x(1023);
    /* Arithmetic shift right by 1 for signed n_int: (n_int >> 1) via uint64 shift + sign bit */
    __m256i const sign_bit = _mm256_and_si256(n_int, _mm256_set1_epi64x(0x8000000000000000ULL));
    __m256i const n1       = _mm256_or_si256(_mm256_srli_epi64(n_int, 1), sign_bit);
    __m256i const n2       = _mm256_sub_epi64(n_int, n1);

    __m256d const scale = _mm256_castsi256_pd(_mm256_slli_epi64(_mm256_add_epi64(n_int, BIAS), 52));
    __m256d const twon1 = _mm256_castsi256_pd(_mm256_slli_epi64(_mm256_add_epi64(n1, BIAS), 52));
    __m256d const twon2 = _mm256_castsi256_pd(_mm256_slli_epi64(_mm256_add_epi64(n2, BIAS), 52));

    /* Path A: General scaling (-54 <= n_int <= 53, including n_int == 0) via TwoSum */
    __m256d const scale_m1 = _mm256_sub_pd(scale, ONE);
    __m256d const prod_hi  = _mm256_mul_pd(scale, p_hi);
    __m256d const s_hi     = _mm256_add_pd(scale_m1, prod_hi);
    __m256d const z        = _mm256_sub_pd(s_hi, scale_m1);
    __m256d const s_lo     = _mm256_add_pd(_mm256_sub_pd(scale_m1, _mm256_sub_pd(s_hi, z)),
                                           _mm256_sub_pd(prod_hi, z));
    __m256d const res_general = _mm256_add_pd(s_hi, _mm256_fmadd_pd(scale, p_lo, s_lo));

    /* Path B: Large scaling (n_int > 53) */
    __m256d const one_p_hi  = _mm256_add_pd(ONE, p_hi);
    __m256d const one_p_err = _mm256_sub_pd(p_hi, _mm256_sub_pd(one_p_hi, ONE));
    __m256d const mantissa  = _mm256_add_pd(one_p_hi, _mm256_add_pd(one_p_err, p_lo));
    __m256d const res_large = _mm256_mul_pd(_mm256_mul_pd(mantissa, twon1), twon2);

    /* Select between Path A and Path B (n_int > 53) */
    __m256d const mask_large = _mm256_castsi256_pd(
        _mm256_cmpgt_epi64(n_int, _mm256_set1_epi64x(53)));
    __m256d res = _mm256_blendv_pd(res_general, res_large, mask_large);

    /* Apply special cases: underflow -> -1.0, overflow -> +inf, NaN -> x */
    res = _mm256_blendv_pd(res, NEG_ONE, mask_udf);
    res = _mm256_blendv_pd(res, POS_INF, mask_ovf);
    res = _mm256_blendv_pd(res, x,       mask_nan);

    return res;
}

static inline __m256d
eagle_convert_epi64_to_pd_avx2(__m256i x)
{
    /* Extract lane 0, 2, 4, 6 (the low 32-bit ints of each 64-bit element) */
    __m256i idx = _mm256_set_epi32(0, 0, 0, 0, 6, 4, 2, 0);
    __m128i i32 = _mm256_castsi256_si128(_mm256_permutevar8x32_epi32(x, idx));
    return _mm256_cvtepi32_pd(i32);
}

static inline __m256d
eagle_avx2_log_dd(__m256d x, __m256d *out_lo)
{
#define SQRT2      _mm256_set1_pd(+0x1.6a09e667f3bcdp+0000)
#define LN2_HI     _mm256_set1_pd(+0x1.62e42fefa39efp-0001)
#define LN2_LO     _mm256_set1_pd(+0x1.abc9e3b39803fp-0056)
#define SUBNORM_S  _mm256_set1_pd(0x1.0p54)
#define SUBNORM_E  54LL

    /* Identify strictly positive subnormals: 0.0 < x < 2^-1022 */
    __m256d const gt_zero_mask = _mm256_cmp_pd(x, _mm256_set1_pd(0.0), _CMP_GT_OQ);
    __m256d const lt_min_normal = _mm256_cmp_pd(x, _mm256_set1_pd(0x1.0p-1022), _CMP_LT_OQ);
    __m256d const subnormal_mask = _mm256_and_pd(gt_zero_mask, lt_min_normal);

    /* Normalize subnormal lanes by 2^54 so they become normal numbers in [2^-1020, 2^-968) */
    __m256d const x_scaled = _mm256_mul_pd(x, SUBNORM_S);
    __m256d const x_norm = _mm256_blendv_pd(x, x_scaled, subnormal_mask);

    __m256i const pun = _mm256_castpd_si256(x_norm);

    /* Decompose into a number in [1.0, 2.0) and the exponent */
    __m256i const mantissa = _mm256_and_si256(pun, _mm256_set1_epi64x((long long)0x000FFFFFFFFFFFFFLL));
    __m256i const raw_exponent = _mm256_and_si256(_mm256_srli_epi64(pun, 52), _mm256_set1_epi64x(0x7FFLL));
    __m256i exponent = _mm256_sub_epi64(raw_exponent, _mm256_set1_epi64x(1023LL));

    /* Subtract 54 from exponent on subnormal lanes to compensate for multiplying x by 2^54 */
    __m256i const exp_adj = _mm256_sub_epi64(exponent, _mm256_set1_epi64x(SUBNORM_E));
    exponent = _mm256_blendv_epi8(exponent, exp_adj, _mm256_castpd_si256(subnormal_mask));

    __m256i const significand_pun = _mm256_or_si256(_mm256_slli_epi64(_mm256_set1_epi64x(1023ULL), 52), mantissa);
    __m256d s = _mm256_castsi256_pd(significand_pun);

    /* Map from [1.0, 2.0) to [sqrt(2)/2, sqrt(2)) */
    __m256d const gte_sqrt2_mask = _mm256_cmp_pd(s, SQRT2, _CMP_GE_OQ);
    __m256d const sa = _mm256_mul_pd(s, _mm256_set1_pd(0.5));
    __m256i const ea = _mm256_add_epi64(exponent, _mm256_set1_epi64x(1LL));

    s = _mm256_blendv_pd(s, sa, gte_sqrt2_mask);
    exponent = _mm256_blendv_epi8(exponent, ea, _mm256_castpd_si256(gte_sqrt2_mask));

    __m256d const z = _mm256_sub_pd(s, _mm256_set1_pd(1.0));

    /* Compute f = z / (2 + z) to double-double precision (f_hi + f_lo) */
    __m256d const denom = _mm256_add_pd(z, _mm256_set1_pd(2.0));
    __m256d const f_hi = _mm256_div_pd(z, denom);
    __m256d const neg_f_hi = eagle_avx2_negate_pd(f_hi);
    __m256d const rem = _mm256_sub_pd(_mm256_fmadd_pd(neg_f_hi, _mm256_set1_pd(2.0), z),
                                      _mm256_mul_pd(f_hi, z));
    __m256d const f_lo = _mm256_div_pd(rem, denom);

    __m256d const f2 = _mm256_mul_pd(f_hi, f_hi);

    __m256d const Lg1 = _mm256_set1_pd(0x1.5555555555594p-1);
    __m256d const Lg2 = _mm256_set1_pd(0x1.999999997f733p-2);
    __m256d const Lg3 = _mm256_set1_pd(0x1.249249423bc69p-2);
    __m256d const Lg4 = _mm256_set1_pd(0x1.c71c51d5e1a8fp-3);
    __m256d const Lg5 = _mm256_set1_pd(0x1.746648289dbfcp-3);
    __m256d const Lg6 = _mm256_set1_pd(0x1.39a0e50a4daf7p-3);
    __m256d const Lg7 = _mm256_set1_pd(0x1.2f0d0a2a8996cp-3);

    __m256d R = Lg7;
    R = _mm256_fmadd_pd(R, f2, Lg6);
    R = _mm256_fmadd_pd(R, f2, Lg5);
    R = _mm256_fmadd_pd(R, f2, Lg4);
    R = _mm256_fmadd_pd(R, f2, Lg3);
    R = _mm256_fmadd_pd(R, f2, Lg2);
    R = _mm256_fmadd_pd(R, f2, Lg1);
    R = _mm256_mul_pd(R, f2);

    /* Exact z^2 / 2 = hfsq_hi + hfsq_lo */
    __m256d const half_z = _mm256_mul_pd(_mm256_set1_pd(0.5), z);
    __m256d const hfsq_hi = _mm256_mul_pd(half_z, z);
    __m256d const hfsq_lo = _mm256_fmsub_pd(half_z, z, hfsq_hi);

    /* log(1 + z) = z - hfsq + f * (hfsq + R) */
    __m256d const hfsq_plus_R = _mm256_add_pd(hfsq_hi, R);
    __m256d const tail_low = _mm256_sub_pd(_mm256_mul_pd(f_lo, hfsq_plus_R), hfsq_lo);
    __m256d const tail = _mm256_fmadd_pd(f_hi, hfsq_plus_R, tail_low);

    /* FastTwoSum(z, -hfsq_hi) */
    __m256d const s_hi = _mm256_sub_pd(z, hfsq_hi);
    __m256d const s_lo = _mm256_add_pd(_mm256_sub_pd(_mm256_sub_pd(z, s_hi), hfsq_hi), tail);

    __m256d const k = eagle_convert_epi64_to_pd_avx2(exponent);
    __m256d const p_hi = _mm256_fmadd_pd(k, LN2_HI, s_hi);
    __m256d const p_err = _mm256_add_pd(_mm256_fmadd_pd(k, LN2_HI, eagle_avx2_negate_pd(p_hi)), s_hi);
    __m256d const p_lo = _mm256_fmadd_pd(k, LN2_LO, _mm256_add_pd(p_err, s_lo));

    /* Normalize (p_hi, p_lo) */
    __m256d const hi = _mm256_add_pd(p_hi, p_lo);
    *out_lo = _mm256_add_pd(_mm256_sub_pd(p_hi, hi), p_lo);

    return hi;

#undef SUBNORM_E
#undef SUBNORM_S
#undef SQRT2
#undef LN2_HI
#undef LN2_LO
}

static inline __m256d
eagle_avx2_log_pd(__m256d x)
{
    __m256d isnan_mask = _mm256_cmp_pd(x, x, _CMP_NEQ_UQ);
    __m256d const lt_zero_mask = _mm256_cmp_pd(x, _mm256_set1_pd(0.0), _CMP_LT_OQ);
    isnan_mask = _mm256_or_pd(isnan_mask, lt_zero_mask);

    __m256d const posinf_mask = _mm256_cmp_pd(x, _mm256_set1_pd(EAGLE_POS_INF), _CMP_EQ_OQ);
    __m256d const zero_mask   = _mm256_cmp_pd(x, _mm256_set1_pd(0.0), _CMP_EQ_OQ);

    __m256d lo;
    __m256d const hi = eagle_avx2_log_dd(x, &lo);
    __m256d result = _mm256_add_pd(hi, lo);

    result = _mm256_blendv_pd(result, _mm256_set1_pd(EAGLE_NAN), isnan_mask);
    result = _mm256_blendv_pd(result, _mm256_set1_pd(EAGLE_POS_INF), posinf_mask);
    result = _mm256_blendv_pd(result, _mm256_set1_pd(EAGLE_NEG_INF), zero_mask);

    return result;
}

static inline __m256d
eagle_avx2_log1p_pd(__m256d x)
{
    __m256d const one = _mm256_set1_pd(1.0);
    __m256d const neg_one = _mm256_set1_pd(-1.0);

    __m256d isnan_mask = _mm256_cmp_pd(x, x, _CMP_NEQ_UQ);
    __m256d const lt_neg_one_mask = _mm256_cmp_pd(x, neg_one, _CMP_LT_OQ);
    isnan_mask = _mm256_or_pd(isnan_mask, lt_neg_one_mask);

    __m256d const eq_neg_one_mask = _mm256_cmp_pd(x, neg_one, _CMP_EQ_OQ);
    __m256d const posinf_mask = _mm256_cmp_pd(x, _mm256_set1_pd(EAGLE_POS_INF), _CMP_EQ_OQ);

    __m256d const small_low = _mm256_set1_pd(-0x1.2bec333018867p-2);
    __m256d const small_high = _mm256_set1_pd(0x1.a827999fcef32p-2);
    __m256d const ge_low = _mm256_cmp_pd(x, small_low, _CMP_GE_OQ);
    __m256d const le_high = _mm256_cmp_pd(x, small_high, _CMP_LE_OQ);
    __m256d const small_mask = _mm256_and_pd(ge_low, le_high);

    /* Branch 1: Small-x Estrin polynomial evaluation (exact match to scalar c00..c20) */
    __m256d const c00 = _mm256_set1_pd(-0x1p-1);
    __m256d const c01 = _mm256_set1_pd(0x1.555555555555dp-2);
    __m256d const c02 = _mm256_set1_pd(-0x1.fffffffffff96p-3);
    __m256d const c03 = _mm256_set1_pd(0x1.9999999997539p-3);
    __m256d const c04 = _mm256_set1_pd(-0x1.555555555cabap-3);
    __m256d const c05 = _mm256_set1_pd(0x1.249249262df8ap-3);
    __m256d const c06 = _mm256_set1_pd(-0x1.fffffffbce703p-4);
    __m256d const c07 = _mm256_set1_pd(0x1.c71c70bc068a6p-4);
    __m256d const c08 = _mm256_set1_pd(-0x1.9999999c93ea6p-4);
    __m256d const c09 = _mm256_set1_pd(0x1.745d4634b62aep-4);
    __m256d const c10 = _mm256_set1_pd(-0x1.5555832c1a87ap-4);
    __m256d const c11 = _mm256_set1_pd(0x1.3b0eeabfe4366p-4);
    __m256d const c12 = _mm256_set1_pd(-0x1.2489989b9a832p-4);
    __m256d const c13 = _mm256_set1_pd(0x1.1159011b4deb6p-4);
    __m256d const c14 = _mm256_set1_pd(-0x1.00c09795798c4p-4);
    __m256d const c15 = _mm256_set1_pd(0x1.dd75dae546896p-5);
    __m256d const c16 = _mm256_set1_pd(-0x1.b59d93cf0b7fdp-5);
    __m256d const c17 = _mm256_set1_pd(0x1.b9138d908b63bp-5);
    __m256d const c18 = _mm256_set1_pd(-0x1.fcf84fe53897bp-5);
    __m256d const c19 = _mm256_set1_pd(0x1.d44165bff8e26p-5);
    __m256d const c20 = _mm256_set1_pd(-0x1.978d46ca90ecbp-6);

    __m256d const x2  = _mm256_mul_pd(x, x);
    __m256d const x4  = _mm256_mul_pd(x2, x2);
    __m256d const x8  = _mm256_mul_pd(x4, x4);
    __m256d const x16 = _mm256_mul_pd(x8, x8);

    __m256d const t0 = _mm256_fmadd_pd(c01, x, c00);
    __m256d const t1 = _mm256_fmadd_pd(c03, x, c02);
    __m256d const t2 = _mm256_fmadd_pd(c05, x, c04);
    __m256d const t3 = _mm256_fmadd_pd(c07, x, c06);
    __m256d const t4 = _mm256_fmadd_pd(c09, x, c08);
    __m256d const t5 = _mm256_fmadd_pd(c11, x, c10);
    __m256d const t6 = _mm256_fmadd_pd(c13, x, c12);
    __m256d const t7 = _mm256_fmadd_pd(c15, x, c14);
    __m256d const t8 = _mm256_fmadd_pd(c17, x, c16);
    __m256d const t9 = _mm256_fmadd_pd(c19, x, c18);

    __m256d const s0 = _mm256_fmadd_pd(t1, x2, t0);
    __m256d const s1 = _mm256_fmadd_pd(t3, x2, t2);
    __m256d const s2 = _mm256_fmadd_pd(t5, x2, t4);
    __m256d const s3 = _mm256_fmadd_pd(t7, x2, t6);
    __m256d const s4 = _mm256_fmadd_pd(t9, x2, t8);

    __m256d const u0 = _mm256_fmadd_pd(s1, x4, s0);
    __m256d const u1 = _mm256_fmadd_pd(s3, x4, s2);

    __m256d p = _mm256_fmadd_pd(u1, x8, u0);
    __m256d const v = _mm256_fmadd_pd(c20, x4, s4);
    p = _mm256_fmadd_pd(v, x16, p);

    __m256d const poly_res = _mm256_fmadd_pd(p, x2, x);

    /* Branch 2: Large-x double-double log(s_hi) + (log_lo + s_lo / s_hi) */
    __m256d s_hi, s_lo;
    eagle_avx2_twosum_pd(one, x, &s_hi, &s_lo);

    /* Sanitize s_hi on special/small lanes so log_dd never sees <= 0 or NaN */
    __m256d const invalid_s_hi = _mm256_or_pd(isnan_mask, _mm256_or_pd(eq_neg_one_mask, posinf_mask));
    __m256d const safe_s_hi = _mm256_blendv_pd(s_hi, one, invalid_s_hi);

    __m256d log_lo;
    __m256d const log_hi = eagle_avx2_log_dd(safe_s_hi, &log_lo);
    __m256d const corr = _mm256_div_pd(s_lo, safe_s_hi);
    __m256d const large_res = _mm256_add_pd(log_hi, _mm256_add_pd(log_lo, corr));

    /* Combine branches and apply edge-case overrides */
    __m256d result = _mm256_blendv_pd(large_res, poly_res, small_mask);
    result = _mm256_blendv_pd(result, _mm256_set1_pd(EAGLE_NAN), isnan_mask);
    result = _mm256_blendv_pd(result, _mm256_set1_pd(EAGLE_NEG_INF), eq_neg_one_mask);
    result = _mm256_blendv_pd(result, _mm256_set1_pd(EAGLE_POS_INF), posinf_mask);

    return result;
}

static inline __m256d
eagle_avx2_log1mexp_pd(__m256d x)
{
    __m256d final = _mm256_set1_pd(EAGLE_NAN);

    __m256d const ln2 = _mm256_set1_pd(0x1.62e42fefa39efp-1);
    __m256d const smalls_mask = _mm256_cmp_pd(x, ln2, _CMP_LE_OQ);
    i32 smalls_exist = _mm256_movemask_pd(smalls_mask);
    i32 larges_exist = (~smalls_exist) & 0xF;

    __m256d const neg_x = eagle_avx2_negate_pd(x);

    /* Handle large x */
    if(larges_exist)
    {
        __m256d y2 = eagle_avx2_exp_pd(neg_x);
        y2 = eagle_avx2_negate_pd(y2);
        __m256d large_x_result = eagle_avx2_log1p_pd(y2);
        final = large_x_result;
    }

    /* Handle small x */
    if(smalls_exist)
    {
        __m256d const tiny = _mm256_set1_pd(0x1p-52);
        __m256d const tiny_mask = _mm256_cmp_pd(x, tiny, _CMP_LT_OQ);
        __m256d y1 = eagle_avx2_expm1_pd(neg_x);
        y1 = eagle_avx2_negate_pd(y1);
        y1 = _mm256_blendv_pd(y1, x, tiny_mask);
        __m256d small_x_result = eagle_avx2_log_pd(y1);

        final = _mm256_blendv_pd(final, small_x_result, smalls_mask);
    }

    return final;
}

static inline __m256d
eagle_avx2_log1pexp_pd(__m256d x)
{
    __m256d const LOG_DBL_MAX = _mm256_set1_pd(0x1.62e42fefa39efp+9);
    __m256d const THR         = _mm256_set1_pd(37.0);
    __m256d const NEG_THR     = _mm256_set1_pd(-37.5);
    __m256d const ZERO        = _mm256_setzero_pd();
    __m256d const POS_INF     = _mm256_set1_pd(EAGLE_POS_INF);

    /* Sign bit mask: true (all 1s) where x < 0.0 */
    __m256d is_neg  = _mm256_cmp_pd(x, ZERO, _CMP_LT_OQ);
    i32 negs_exist = _mm256_movemask_pd(is_neg);
    i32 poss_exist = ~negs_exist;
    __m256d neg_x   = _mm256_xor_pd(x, _mm256_set1_pd(-0.0));

    /* Positive branch: x + log1p(exp(-x)), zeroing correction for x > THR */
    __m256d pos = x;
    if(poss_exist)
    {
        __m256d expmx      = eagle_avx2_exp_pd(neg_x);
        __m256d gt_thr     = _mm256_cmp_pd(x, THR, _CMP_GT_OQ);
        __m256d pos_arg    = _mm256_andnot_pd(gt_thr, expmx);
        __m256d pos_corr   = _mm256_andnot_pd(gt_thr, eagle_avx2_log1p_pd(pos_arg));
        pos = _mm256_add_pd(x, pos_corr);
    }

    /* Negative branch: log1p(exp(x)), using pure exp(x) for x < -THR */
    __m256d neg = x;
    if(negs_exist)
    {
        __m256d expx       = eagle_avx2_exp_pd(x);
        __m256d lt_neg_thr = _mm256_cmp_pd(x, NEG_THR, _CMP_LT_OQ);
        __m256d neg_log1p  = eagle_avx2_log1p_pd(expx);
        neg = _mm256_blendv_pd(neg_log1p, expx, lt_neg_thr);
    }

    /* Select positive or negative branch by sign of x */
    __m256d r = _mm256_blendv_pd(pos, neg, is_neg);

    /* Overflow to +inf for x > LOG_DBL_MAX (ordered comparison preserves NaN) */
    __m256d gt_max = _mm256_cmp_pd(x, LOG_DBL_MAX, _CMP_GT_OQ);
    r = _mm256_blendv_pd(r, POS_INF, gt_max);

    return r;
}

#endif

#if ELK_AVX_512

static inline __m512d 
eagle_avx512_negate_pd(__m512d v)
{
    __m512i sign_mask = _mm512_set1_epi64(0x8000000000000000ULL);
    __m512i vi = _mm512_castpd_si512(v);
    return _mm512_castsi512_pd(_mm512_xor_si512(vi, sign_mask));
}

static inline __m512d
eagle_avx512_twosum_pd(__m512d a, __m512d b, __m512d *out_e)
{
    __m512d const s = _mm512_add_pd(a, b);
    __m512d const a_prime = _mm512_sub_pd(s, b);
    __m512d const b_prime = _mm512_sub_pd(s, a_prime);
    __m512d const da = _mm512_sub_pd(a, a_prime);
    __m512d const db = _mm512_sub_pd(b, b_prime);
    *out_e = _mm512_add_pd(da, db);
    return s;
}

static inline __m512d
eagle_avx512_exp_pd(__m512d x)
{
    /* High-precision constants for splitting LN(2) into HI and LO parts */
    __m512d const INV_LN2 = _mm512_set1_pd(+0x1.71547652b82fe0p+0000);
    __m512d const LN2_HI  = _mm512_set1_pd(+0x1.62e42fee000000p-0001);
    __m512d const LN2_LO  = _mm512_set1_pd(+0x1.a39ef35793c760p-0033);
    
    __m512d const MAX_EXP   = _mm512_set1_pd(+0x1.62e42fefa39efp+0009);  /* ~709.78, exp of larger values overflows.    */
    __m512d const MIN_EXP   = _mm512_set1_pd(-0x1.74910d52d3050p+0009);  /* ~-745.13, exp of smaller values underflows. */

    /* Special value detection */
    __mmask8 isnan_mask     = _mm512_cmp_pd_mask(x, x, _CMP_NEQ_UQ);
    __mmask8 too_big_mask   = _mm512_cmp_pd_mask(x, MAX_EXP, _CMP_GT_OQ);
    __mmask8 too_small_mask = _mm512_cmp_pd_mask(x, MIN_EXP, _CMP_LT_OQ);

    __m512d result = x;  

    /* Handle specials with masks */
    result = _mm512_mask_mov_pd(result, too_big_mask, _mm512_set1_pd(EAGLE_POS_INF));
    result = _mm512_mask_mov_pd(result, too_small_mask, _mm512_set1_pd(0.0));

    __mmask8 normal_mask = _mm512_knot(_mm512_kor(isnan_mask, _mm512_kor(too_big_mask, too_small_mask)));

    /* Accurate range reduction: x = n * ln(2) + r */
    __m512d n = _mm512_roundscale_pd(_mm512_mul_pd(x, INV_LN2), (_MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC));

    /* Calculate remainder carefully: r = x - n*LN2_HI - n*LN2_LO */
    __m512d r = _mm512_fnmadd_pd(n, LN2_HI, x);
    r = _mm512_fnmadd_pd(n, LN2_LO, r);

    /* Range mask - polynomial is broken into two ranges, a low and a high range */
    __mmask8 low_mask = _mm512_cmp_pd_mask(r, _mm512_set1_pd(0.0), _CMP_LT_OQ);

    /* Low range polynomial coefficients */
    __m512d const c9l = _mm512_set1_pd(0x1.371bb70c11fd8p-19);
    __m512d const c8l = _mm512_set1_pd(0x1.9ad7f06ab6618p-16);
    __m512d const c7l = _mm512_set1_pd(0x1.9fd65727958aep-13);
    __m512d const c6l = _mm512_set1_pd(0x1.6c14b0aec9193p-10);
    __m512d const c5l = _mm512_set1_pd(0x1.11110712f74ebp-7);
    __m512d const c4l = _mm512_set1_pd(0x1.5555551aae84p-5);
    __m512d const c3l = _mm512_set1_pd(0x1.5555555491ae9p-3);
    __m512d const c2l = _mm512_set1_pd(0x1.fffffffffd7c4p-2);
    __m512d const c1l = _mm512_set1_pd(0x1.fffffffffffd2p-1);
    __m512d const c0l = _mm512_set1_pd(0x1p0);

    /* High range polynomial coefficients */
    __m512d const c9h = _mm512_set1_pd(0x1.b72fde7b498c9p-19);
    __m512d const c8h = _mm512_set1_pd(0x1.99a0d03600795p-16);
    __m512d const c7h = _mm512_set1_pd(0x1.a06e2e53e86d7p-13);
    __m512d const c6h = _mm512_set1_pd(0x1.6c1432730a797p-10);
    __m512d const c5h = _mm512_set1_pd(0x1.11111d48408f8p-7);
    __m512d const c4h = _mm512_set1_pd(0x1.5555550f11a18p-5);
    __m512d const c3h = _mm512_set1_pd(0x1.555555563995cp-3);
    __m512d const c2h = _mm512_set1_pd(0x1.fffffffffd292p-2);
    __m512d const c1h = _mm512_set1_pd(0x1.0000000000019p0);
    __m512d const c0h = _mm512_set1_pd(0x1p0);

    /* Standard Horner Evaluation */
    __m512d pl = c9l;
    pl = _mm512_fmadd_pd(pl, r, c8l);
    pl = _mm512_fmadd_pd(pl, r, c7l);
    pl = _mm512_fmadd_pd(pl, r, c6l);
    pl = _mm512_fmadd_pd(pl, r, c5l);
    pl = _mm512_fmadd_pd(pl, r, c4l);
    pl = _mm512_fmadd_pd(pl, r, c3l);
    pl = _mm512_fmadd_pd(pl, r, c2l);
    pl = _mm512_fmadd_pd(pl, r, c1l);
    pl = _mm512_fmadd_pd(pl, r, c0l);

    __m512d ph = c9h;
    ph = _mm512_fmadd_pd(ph, r, c8h);
    ph = _mm512_fmadd_pd(ph, r, c7h);
    ph = _mm512_fmadd_pd(ph, r, c6h);
    ph = _mm512_fmadd_pd(ph, r, c5h);
    ph = _mm512_fmadd_pd(ph, r, c4h);
    ph = _mm512_fmadd_pd(ph, r, c3h);
    ph = _mm512_fmadd_pd(ph, r, c2h);
    ph = _mm512_fmadd_pd(ph, r, c1h);
    ph = _mm512_fmadd_pd(ph, r, c0h);

    __m512d p = _mm512_mask_mov_pd(ph, low_mask, pl);

    /* Scale back: exp(x) = p * 2^n */
    __m512d normal_res = _mm512_scalef_pd(p, n);

    /* Blend normal and special results */
    result = _mm512_mask_mov_pd(result, normal_mask, normal_res);

    return result;
}

static inline __m512d
eagle_avx512_expm1_pd(__m512d x)
{
    __m512d const INV_LN2 = _mm512_set1_pd(+0x1.71547652b82fe0p+0000);
    __m512d const LN2_HI  = _mm512_set1_pd(+0x1.62e42fee000000p-0001);
    __m512d const LN2_LO  = _mm512_set1_pd(+0x1.a39ef35793c760p-0033);

    __m512d const MAX_EXP = _mm512_set1_pd(+0x1.62e42fefa39efp+0009);
    __m512d const MIN_EXP = _mm512_set1_pd(-0x1.2b708872320e1p+0005);

    __m512d const ONE     = _mm512_set1_pd(1.0);
    __m512d const NEG_ONE = _mm512_set1_pd(-1.0);
    __m512d const POS_INF = _mm512_set1_pd(EAGLE_POS_INF);

    /* Special-case opmasks computed before clamping working input */
    __mmask8 const mask_nan     = _mm512_cmp_pd_mask(x, x, _CMP_UNORD_Q);
    __mmask8 const mask_ovf     = _mm512_cmp_pd_mask(x, MAX_EXP, _CMP_GT_OQ);
    __mmask8 const mask_udf     = _mm512_cmp_pd_mask(x, MIN_EXP, _CMP_LT_OQ);
    __mmask8 const mask_special = mask_nan | mask_ovf | mask_udf;

    /* Clamp special lanes to 0.0 so range reduction never triggers invalid conversions */
    __m512d const xc = _mm512_mask_mov_pd(x, mask_special, _mm512_setzero_pd());

    /* Range reduction: n = nearbyint(xc * INV_LN2) with no FP exceptions */
    __m512d const n = _mm512_roundscale_pd(_mm512_mul_pd(xc, INV_LN2),
                                           _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);

    __m512d const r_hi = _mm512_fnmadd_pd(n, LN2_HI, xc);
    __m512d const r_lo = _mm512_mul_pd(_mm512_sub_pd(_mm512_setzero_pd(), n), LN2_LO);

    /* FastTwoSum(r_hi, r_lo) */
    __m512d const r     = _mm512_add_pd(r_hi, r_lo);
    __m512d const r_err = _mm512_add_pd(_mm512_sub_pd(r_hi, r), r_lo);

    /* Taylor coefficients 1/2! .. 1/15! */
    __m512d const c00 = _mm512_set1_pd(0x1.0000000000000p-1);
    __m512d const c01 = _mm512_set1_pd(0x1.5555555555555p-3);
    __m512d const c02 = _mm512_set1_pd(0x1.5555555555555p-5);
    __m512d const c03 = _mm512_set1_pd(0x1.1111111111111p-7);
    __m512d const c04 = _mm512_set1_pd(0x1.6c16c16c16c17p-10);
    __m512d const c05 = _mm512_set1_pd(0x1.a01a01a01a01ap-13);
    __m512d const c06 = _mm512_set1_pd(0x1.a01a01a01a01ap-16);
    __m512d const c07 = _mm512_set1_pd(0x1.71de3a556c734p-19);
    __m512d const c08 = _mm512_set1_pd(0x1.27e4fb7789f5cp-22);
    __m512d const c09 = _mm512_set1_pd(0x1.ae64567f544e4p-26);
    __m512d const c10 = _mm512_set1_pd(0x1.1eed8eff8d898p-29);
    __m512d const c11 = _mm512_set1_pd(0x1.6124613a86d09p-33);
    __m512d const c12 = _mm512_set1_pd(0x1.93974a8c07c9dp-37);
    __m512d const c13 = _mm512_set1_pd(0x1.ae7f3e733b81fp-41);

    /* Estrin's scheme */
    __m512d const r2  = _mm512_mul_pd(r, r);
    __m512d const r4  = _mm512_mul_pd(r2, r2);
    __m512d const r8  = _mm512_mul_pd(r4, r4);
    __m512d const r12 = _mm512_mul_pd(r8, r4);

    __m512d const t0 = _mm512_fmadd_pd(c01, r, c00);
    __m512d const t1 = _mm512_fmadd_pd(c03, r, c02);
    __m512d const t2 = _mm512_fmadd_pd(c05, r, c04);
    __m512d const t3 = _mm512_fmadd_pd(c07, r, c06);
    __m512d const t4 = _mm512_fmadd_pd(c09, r, c08);
    __m512d const t5 = _mm512_fmadd_pd(c11, r, c10);
    __m512d const t6 = _mm512_fmadd_pd(c13, r, c12);

    __m512d const s0 = _mm512_fmadd_pd(t1, r2, t0);
    __m512d const s1 = _mm512_fmadd_pd(t3, r2, t2);
    __m512d const s2 = _mm512_fmadd_pd(t5, r2, t4);

    __m512d p = _mm512_fmadd_pd(s1, r4, s0);
    p         = _mm512_fmadd_pd(s2, r8, p);
    p         = _mm512_fmadd_pd(t6, r12, p);

    /* Reconstruct p_hi + p_lo */
    __m512d const p_hi = _mm512_fmadd_pd(p, r2, r);
    __m512d p_lo       = _mm512_fmadd_pd(p, r2, _mm512_sub_pd(r, p_hi));
    p_lo               = _mm512_fmadd_pd(r_err, _mm512_add_pd(ONE, p_hi), p_lo);

    /* Native 64-bit integer conversion and split n = n1 + n2 (AVX-512DQ) */
    __m512i const n_int = _mm512_cvtpd_epi64(n);
    __m512i const n1    = _mm512_srai_epi64(n_int, 1);
    __m512i const n2    = _mm512_sub_epi64(n_int, n1);

    /* Path A: General scaling (-54 <= n_int <= 53, including n_int == 0) via VSCALEFPD + TwoSum */
    __m512d const scale    = _mm512_scalef_pd(ONE, n);
    __m512d const scale_m1 = _mm512_sub_pd(scale, ONE);
    __m512d const prod_hi  = _mm512_mul_pd(scale, p_hi);
    __m512d const s_hi     = _mm512_add_pd(scale_m1, prod_hi);
    __m512d const z        = _mm512_sub_pd(s_hi, scale_m1);
    __m512d const s_lo     = _mm512_add_pd(_mm512_sub_pd(scale_m1, _mm512_sub_pd(s_hi, z)),
                                           _mm512_sub_pd(prod_hi, z));
    __m512d const res_general = _mm512_add_pd(s_hi, _mm512_fmadd_pd(scale, p_lo, s_lo));

    /* Path B: Large scaling (n_int > 53) via two-stage VSCALEFPD */
    __m512d const one_p_hi  = _mm512_add_pd(ONE, p_hi);
    __m512d const one_p_err = _mm512_sub_pd(p_hi, _mm512_sub_pd(one_p_hi, ONE));
    __m512d const mantissa  = _mm512_add_pd(one_p_hi, _mm512_add_pd(one_p_err, p_lo));

    __m512d const n1_pd     = _mm512_cvtepi64_pd(n1);
    __m512d const n2_pd     = _mm512_cvtepi64_pd(n2);
    __m512d const res_large = _mm512_scalef_pd(_mm512_scalef_pd(mantissa, n1_pd), n2_pd);

    /* Select between Path A and Path B (n_int > 53) */
    __mmask8 const mask_large = _mm512_cmpgt_epi64_mask(n_int, _mm512_set1_epi64(53));
    __m512d res = _mm512_mask_blend_pd(mask_large, res_general, res_large);

    /* Apply special cases via opmasks */
    res = _mm512_mask_blend_pd(mask_udf, res, NEG_ONE);
    res = _mm512_mask_blend_pd(mask_ovf, res, POS_INF);
    res = _mm512_mask_blend_pd(mask_nan, res, x);

    return res;
}

static inline __m512d
eagle_avx512_log_dd(__m512d x, __m512d *out_lo)
{
#define SQRT2      _mm512_set1_pd(+0x1.6a09e667f3bcdp+0000)
#define LN2_HI     _mm512_set1_pd(+0x1.62e42fefa39efp-0001)
#define LN2_LO     _mm512_set1_pd(+0x1.abc9e3b39803fp-0056)
#define SUBNORM_S  _mm512_set1_pd(0x1.0p54)
#define SUBNORM_E  54LL

    /* Identify strictly positive subnormals: 0.0 < x < 2^-1022 */
    __mmask8 const gt_zero_mask = _mm512_cmp_pd_mask(x, _mm512_setzero_pd(), _CMP_GT_OQ);
    __mmask8 const lt_min_normal = _mm512_cmp_pd_mask(x, _mm512_set1_pd(0x1.0p-1022), _CMP_LT_OQ);
    __mmask8 const subnormal_mask = gt_zero_mask & lt_min_normal;

    /* Normalize subnormal lanes by 2^54 */
    __m512d const x_norm = _mm512_mask_mul_pd(x, subnormal_mask, x, SUBNORM_S);
    __m512i const pun = _mm512_castpd_si512(x_norm);

    /* Decompose into [1.0, 2.0) and exponent */
    __m512i const mantissa = _mm512_and_si512(pun, _mm512_set1_epi64(0x000FFFFFFFFFFFFFLL));
    __m512i const raw_exponent = _mm512_and_si512(_mm512_srli_epi64(pun, 52), _mm512_set1_epi64(0x7FFLL));
    __m512i exponent = _mm512_sub_epi64(raw_exponent, _mm512_set1_epi64(1023LL));

    /* Adjust exponent by -54 on subnormal lanes */
    exponent = _mm512_mask_sub_epi64(exponent, subnormal_mask, exponent, _mm512_set1_epi64(SUBNORM_E));

    __m512i const significand_pun = _mm512_or_si512(_mm512_slli_epi64(_mm512_set1_epi64(1023LL), 52), mantissa);
    __m512d s = _mm512_castsi512_pd(significand_pun);

    /* Map [1.0, 2.0) -> [sqrt(2)/2, sqrt(2)) */
    __mmask8 const gte_sqrt2_mask = _mm512_cmp_pd_mask(s, SQRT2, _CMP_GE_OQ);
    s = _mm512_mask_mul_pd(s, gte_sqrt2_mask, s, _mm512_set1_pd(0.5));
    exponent = _mm512_mask_add_epi64(exponent, gte_sqrt2_mask, exponent, _mm512_set1_epi64(1LL));

    __m512d const z = _mm512_sub_pd(s, _mm512_set1_pd(1.0));

    /* Compute f = z / (2 + z) to double-double precision (f_hi + f_lo) */
    __m512d const denom = _mm512_add_pd(z, _mm512_set1_pd(2.0));
    __m512d const f_hi = _mm512_div_pd(z, denom);
    __m512d const rem = _mm512_sub_pd(_mm512_fnmadd_pd(f_hi, _mm512_set1_pd(2.0), z),
                                      _mm512_mul_pd(f_hi, z));
    __m512d const f_lo = _mm512_div_pd(rem, denom);

    __m512d const f2 = _mm512_mul_pd(f_hi, f_hi);

    __m512d const Lg1 = _mm512_set1_pd(0x1.5555555555594p-1);
    __m512d const Lg2 = _mm512_set1_pd(0x1.999999997f733p-2);
    __m512d const Lg3 = _mm512_set1_pd(0x1.249249423bc69p-2);
    __m512d const Lg4 = _mm512_set1_pd(0x1.c71c51d5e1a8fp-3);
    __m512d const Lg5 = _mm512_set1_pd(0x1.746648289dbfcp-3);
    __m512d const Lg6 = _mm512_set1_pd(0x1.39a0e50a4daf7p-3);
    __m512d const Lg7 = _mm512_set1_pd(0x1.2f0d0a2a8996cp-3);

    __m512d R = Lg7;
    R = _mm512_fmadd_pd(R, f2, Lg6);
    R = _mm512_fmadd_pd(R, f2, Lg5);
    R = _mm512_fmadd_pd(R, f2, Lg4);
    R = _mm512_fmadd_pd(R, f2, Lg3);
    R = _mm512_fmadd_pd(R, f2, Lg2);
    R = _mm512_fmadd_pd(R, f2, Lg1);
    R = _mm512_mul_pd(R, f2);

    /* Exact z^2 / 2 = hfsq_hi + hfsq_lo */
    __m512d const half_z = _mm512_mul_pd(_mm512_set1_pd(0.5), z);
    __m512d const hfsq_hi = _mm512_mul_pd(half_z, z);
    __m512d const hfsq_lo = _mm512_fmsub_pd(half_z, z, hfsq_hi);

    /* log(1 + z) = z - hfsq + f * (hfsq + R) */
    __m512d const hfsq_plus_R = _mm512_add_pd(hfsq_hi, R);
    __m512d const tail_low = _mm512_sub_pd(_mm512_mul_pd(f_lo, hfsq_plus_R), hfsq_lo);
    __m512d const tail = _mm512_fmadd_pd(f_hi, hfsq_plus_R, tail_low);

    /* FastTwoSum(z, -hfsq_hi) */
    __m512d const s_hi = _mm512_sub_pd(z, hfsq_hi);
    __m512d const s_lo = _mm512_add_pd(_mm512_sub_pd(_mm512_sub_pd(z, s_hi), hfsq_hi), tail);

    /* Requires AVX-512DQ */
    __m512d const k = _mm512_cvtepi64_pd(exponent);
    __m512d const p_hi = _mm512_fmadd_pd(k, LN2_HI, s_hi);
    __m512d const p_err = _mm512_add_pd(_mm512_fmsub_pd(k, LN2_HI, p_hi), s_hi);
    __m512d const p_lo = _mm512_fmadd_pd(k, LN2_LO, _mm512_add_pd(p_err, s_lo));

    /* Normalize (p_hi, p_lo) */
    __m512d const hi = _mm512_add_pd(p_hi, p_lo);
    *out_lo = _mm512_add_pd(_mm512_sub_pd(p_hi, hi), p_lo);

    return hi;

#undef SUBNORM_E
#undef SUBNORM_S
#undef SQRT2
#undef LN2_HI
#undef LN2_LO
}

static inline __m512d
eagle_avx512_log_pd(__m512d x)
{
    __mmask8 const isnan_mask = _mm512_cmp_pd_mask(x, x, _CMP_NEQ_UQ) |
                                _mm512_cmp_pd_mask(x, _mm512_setzero_pd(), _CMP_LT_OQ);
    __mmask8 const posinf_mask = _mm512_cmp_pd_mask(x, _mm512_set1_pd(EAGLE_POS_INF), _CMP_EQ_OQ);
    __mmask8 const zero_mask   = _mm512_cmp_pd_mask(x, _mm512_setzero_pd(), _CMP_EQ_OQ);

    __m512d lo;
    __m512d const hi = eagle_avx512_log_dd(x, &lo);
    __m512d result = _mm512_add_pd(hi, lo);

    result = _mm512_mask_blend_pd(isnan_mask,  result, _mm512_set1_pd(EAGLE_NAN));
    result = _mm512_mask_blend_pd(posinf_mask, result, _mm512_set1_pd(EAGLE_POS_INF));
    result = _mm512_mask_blend_pd(zero_mask,   result, _mm512_set1_pd(EAGLE_NEG_INF));

    return result;
}

static inline __m512d
eagle_avx512_log1p_pd(__m512d x)
{
    __m512d const one = _mm512_set1_pd(1.0);
    __m512d const neg_one = _mm512_set1_pd(-1.0);

    __mmask8 const isnan_mask = _mm512_cmp_pd_mask(x, x, _CMP_NEQ_UQ) |
                                _mm512_cmp_pd_mask(x, neg_one, _CMP_LT_OQ);
    __mmask8 const eq_neg_one_mask = _mm512_cmp_pd_mask(x, neg_one, _CMP_EQ_OQ);
    __mmask8 const posinf_mask = _mm512_cmp_pd_mask(x, _mm512_set1_pd(EAGLE_POS_INF), _CMP_EQ_OQ);

    __m512d const small_low = _mm512_set1_pd(-0x1.2bec333018867p-2);
    __m512d const small_high = _mm512_set1_pd(0x1.a827999fcef32p-2);
    __mmask8 const small_mask = _mm512_cmp_pd_mask(x, small_low, _CMP_GE_OQ) &
                                _mm512_cmp_pd_mask(x, small_high, _CMP_LE_OQ);

    /* Branch 1: Small-x Estrin polynomial evaluation */
    __m512d const c00 = _mm512_set1_pd(-0x1p-1);
    __m512d const c01 = _mm512_set1_pd(0x1.555555555555dp-2);
    __m512d const c02 = _mm512_set1_pd(-0x1.fffffffffff96p-3);
    __m512d const c03 = _mm512_set1_pd(0x1.9999999997539p-3);
    __m512d const c04 = _mm512_set1_pd(-0x1.555555555cabap-3);
    __m512d const c05 = _mm512_set1_pd(0x1.249249262df8ap-3);
    __m512d const c06 = _mm512_set1_pd(-0x1.fffffffbce703p-4);
    __m512d const c07 = _mm512_set1_pd(0x1.c71c70bc068a6p-4);
    __m512d const c08 = _mm512_set1_pd(-0x1.9999999c93ea6p-4);
    __m512d const c09 = _mm512_set1_pd(0x1.745d4634b62aep-4);
    __m512d const c10 = _mm512_set1_pd(-0x1.5555832c1a87ap-4);
    __m512d const c11 = _mm512_set1_pd(0x1.3b0eeabfe4366p-4);
    __m512d const c12 = _mm512_set1_pd(-0x1.2489989b9a832p-4);
    __m512d const c13 = _mm512_set1_pd(0x1.1159011b4deb6p-4);
    __m512d const c14 = _mm512_set1_pd(-0x1.00c09795798c4p-4);
    __m512d const c15 = _mm512_set1_pd(0x1.dd75dae546896p-5);
    __m512d const c16 = _mm512_set1_pd(-0x1.b59d93cf0b7fdp-5);
    __m512d const c17 = _mm512_set1_pd(0x1.b9138d908b63bp-5);
    __m512d const c18 = _mm512_set1_pd(-0x1.fcf84fe53897bp-5);
    __m512d const c19 = _mm512_set1_pd(0x1.d44165bff8e26p-5);
    __m512d const c20 = _mm512_set1_pd(-0x1.978d46ca90ecbp-6);

    __m512d const x2  = _mm512_mul_pd(x, x);
    __m512d const x4  = _mm512_mul_pd(x2, x2);
    __m512d const x8  = _mm512_mul_pd(x4, x4);
    __m512d const x16 = _mm512_mul_pd(x8, x8);

    __m512d const t0 = _mm512_fmadd_pd(c01, x, c00);
    __m512d const t1 = _mm512_fmadd_pd(c03, x, c02);
    __m512d const t2 = _mm512_fmadd_pd(c05, x, c04);
    __m512d const t3 = _mm512_fmadd_pd(c07, x, c06);
    __m512d const t4 = _mm512_fmadd_pd(c09, x, c08);
    __m512d const t5 = _mm512_fmadd_pd(c11, x, c10);
    __m512d const t6 = _mm512_fmadd_pd(c13, x, c12);
    __m512d const t7 = _mm512_fmadd_pd(c15, x, c14);
    __m512d const t8 = _mm512_fmadd_pd(c17, x, c16);
    __m512d const t9 = _mm512_fmadd_pd(c19, x, c18);

    __m512d const s0 = _mm512_fmadd_pd(t1, x2, t0);
    __m512d const s1 = _mm512_fmadd_pd(t3, x2, t2);
    __m512d const s2 = _mm512_fmadd_pd(t5, x2, t4);
    __m512d const s3 = _mm512_fmadd_pd(t7, x2, t6);
    __m512d const s4 = _mm512_fmadd_pd(t9, x2, t8);

    __m512d const u0 = _mm512_fmadd_pd(s1, x4, s0);
    __m512d const u1 = _mm512_fmadd_pd(s3, x4, s2);

    __m512d p = _mm512_fmadd_pd(u1, x8, u0);
    __m512d const v = _mm512_fmadd_pd(c20, x4, s4);
    p = _mm512_fmadd_pd(v, x16, p);

    __m512d const poly_res = _mm512_fmadd_pd(p, x2, x);

    /* Branch 2: Large-x double-double log(s_hi) + (log_lo + s_lo / s_hi) */
    __m512d s_lo;
    __m512d const s_hi = eagle_avx512_twosum_pd(one, x, &s_lo);

    __mmask8 const invalid_s_hi = isnan_mask | eq_neg_one_mask | posinf_mask;
    __m512d const safe_s_hi = _mm512_mask_blend_pd(invalid_s_hi, s_hi, one);

    __m512d log_lo;
    __m512d const log_hi = eagle_avx512_log_dd(safe_s_hi, &log_lo);
    __m512d const corr = _mm512_div_pd(s_lo, safe_s_hi);
    __m512d const large_res = _mm512_add_pd(log_hi, _mm512_add_pd(log_lo, corr));

    /* Combine branches and apply edge-case overrides */
    __m512d result = _mm512_mask_blend_pd(small_mask, large_res, poly_res);
    result = _mm512_mask_blend_pd(isnan_mask,      result, _mm512_set1_pd(EAGLE_NAN));
    result = _mm512_mask_blend_pd(eq_neg_one_mask, result, _mm512_set1_pd(EAGLE_NEG_INF));
    result = _mm512_mask_blend_pd(posinf_mask,     result, _mm512_set1_pd(EAGLE_POS_INF));

    return result;
}

static inline __m512d
eagle_avx512_log1mexp_pd(__m512d x)
{
    __m512d final = _mm512_set1_pd(EAGLE_NAN);

    __m512d const ln2 = _mm512_set1_pd(0x1.62e42fefa39efp-1);
    __mmask8 const smalls_mask = _mm512_cmp_pd_mask(x, ln2, _CMP_LE_OQ);
    __mmask8 const larges_mask = (~smalls_mask) & 0xFF;

    __m512d const neg_x = eagle_avx512_negate_pd(x);

    /* Handle NOT small x */
    if(larges_mask)
    {
        __m512d y = eagle_avx512_exp_pd(neg_x);
        y = eagle_avx512_negate_pd(y);
        __m512d large_x_result = eagle_avx512_log1p_pd(y);

        final = large_x_result;
    }

    /* Handle small x */
    if(smalls_mask)
    {
        __m512d const tiny = _mm512_set1_pd(0x1p-52);
        __mmask8 const tiny_mask = _mm512_cmp_pd_mask(x, tiny, _CMP_LT_OQ);
        __m512d y = eagle_avx512_expm1_pd(neg_x);
        y = eagle_avx512_negate_pd(y);
        y = _mm512_mask_blend_pd(tiny_mask, y, x);
        __m512d small_x_result = eagle_avx512_log_pd(y);

        final = _mm512_mask_blend_pd(smalls_mask, final, small_x_result);
    }

    return final;
}

static inline __m512d
eagle_avx512_log1pexp_pd(__m512d x)
{
    __m512d const LOG_DBL_MAX = _mm512_set1_pd(0x1.62e42fefa39efp+9);
    __m512d const THR         = _mm512_set1_pd(37.0);
    __m512d const NEG_THR     = _mm512_set1_pd(-37.5);
    __m512d const ZERO        = _mm512_setzero_pd();
    __m512d const POS_INF     = _mm512_set1_pd(EAGLE_POS_INF);

    __mmask8 is_neg     = _mm512_cmp_pd_mask(x, ZERO, _CMP_LT_OQ);
    __mmask8 is_pos     = ~is_neg;
    __m512d  neg_x      = _mm512_xor_pd(x, _mm512_set1_pd(-0.0));

    /* Positive branch */
    __m512d  pos = x;
    if(is_pos)
    {
        __m512d  expmx      = eagle_avx512_exp_pd(neg_x);
        __mmask8 gt_thr     = _mm512_cmp_pd_mask(x, THR, _CMP_GT_OQ);
        __m512d  pos_arg    = _mm512_mask_mov_pd(expmx, gt_thr, ZERO);
        __m512d  pos_corr   = _mm512_mask_mov_pd(eagle_avx512_log1p_pd(pos_arg), gt_thr, ZERO);
        pos = _mm512_add_pd(x, pos_corr);
    }

    /* Negative branch */
    __m512d neg = x;      
    if(is_neg)
    {
        __m512d  expx       = eagle_avx512_exp_pd(x);
        __mmask8 lt_neg_thr = _mm512_cmp_pd_mask(x, NEG_THR, _CMP_LT_OQ);
        __m512d  neg_log1p  = eagle_avx512_log1p_pd(expx);
        neg = _mm512_mask_blend_pd(lt_neg_thr, neg_log1p, expx);
    }

    /* Select branch and apply +inf overflow */
    __m512d  r          = _mm512_mask_blend_pd(is_neg, pos, neg);
    __mmask8 gt_max     = _mm512_cmp_pd_mask(x, LOG_DBL_MAX, _CMP_GT_OQ);
    r                   = _mm512_mask_mov_pd(r, gt_max, POS_INF);

    return r;
}

#endif

#endif



#include "sr_backbuffer.h"

static inline float sfabsf(float x)
{
    return x < 0.0f ? -x : x;
}

static int32_t run_rounding_case(float v, int32_t expected)
{
    sr_fixed_t f = SR_FLOAT_TO_FIXED(v);
    sr_fixed_t r = SR_FIXED_ROUND(f);
    int32_t ri = SR_FIXED_TO_INT32(r);
    if (ri != expected)
    {
        assert(false);
        return 1;
    }
    return 0;
}

static int32_t run_floor_ceiling_truncate_case(float v, int32_t floor_expected, int32_t ceil_expected, int32_t trunc_expected)
{
    sr_fixed_t f = SR_FLOAT_TO_FIXED(v);
    sr_fixed_t fl = SR_FIXED_FLOOR(f);
    sr_fixed_t ce = SR_FIXED_CEILING(f);
    sr_fixed_t tr = SR_FIXED_TRUNCATE(f);
    int32_t fi = SR_FIXED_TO_INT32(fl);
    int32_t ci = SR_FIXED_TO_INT32(ce);
    int32_t ti = SR_FIXED_TO_INT32(tr);
    if (fi != floor_expected || ci != ceil_expected || ti != trunc_expected)
    {
        assert(false);
        return 1;
    }
    return 0;
}

static int32_t run_mul_div_case(float a, float b)
{
    sr_fixed_t af = SR_FLOAT_TO_FIXED(a);
    sr_fixed_t bf = SR_FLOAT_TO_FIXED(b);
    sr_fixed_t m = SR_FIXED_MUL(af, bf);
    sr_fixed_t d = SR_FIXED_DIV(af, (bf == 0) ? SR_FIXED_1 : bf);
    float mf = SR_FIXED_TO_FLOAT(m);
    float df = SR_FIXED_TO_FLOAT(d);
    if (sfabsf(mf - (a * b)) > 1e-3f) { assert(false); return 1; }
    if (b != 0.0f && sfabsf(df - (a / b)) > 1e-3f) { assert(false); return 1; }
    return 0;
}

static int32_t run_conversion_case(int32_t i)
{
    sr_fixed_t f = SR_INT32_TO_FIXED(i);
    int32_t ri = SR_FIXED_TO_INT32(f);
    if (ri != i) { assert(false); return 1; }
    float ff = SR_FIXED_TO_FLOAT(f);
    if (sfabsf(ff - (float)i) > 1e-6f) { assert(false); return 1; }
    return 0;
}

static int32_t run_trig_and_reciprocal_tests(void)
{
    sr_fixed_t sina = 0, cosa = 0;
    sr_maths_trig(SR_INT32_TO_FIXED(0), &sina, &cosa);
    if (sfabsf(SR_FIXED_TO_FLOAT(sina) - 0.0f) > 1e-3f) { assert(false); return 1; }
    if (sfabsf(SR_FIXED_TO_FLOAT(cosa) - 1.0f) > 1e-3f) { assert(false); return 1; }
    sr_maths_trig(SR_INT32_TO_FIXED(90), &sina, &cosa);
    if (sfabsf(SR_FIXED_TO_FLOAT(sina) - 1.0f) > 1e-3f) { assert(false); return 1; }
    if (sfabsf(SR_FIXED_TO_FLOAT(cosa) - 0.0f) > 1e-3f) { assert(false); return 1; }
    if (sr_maths_reciprocal_sqrt(SR_FIXED_1) != SR_FIXED_1) { assert(false); return 1; }

    // 1.0 must come out exact, and opposite angles must be exact mirror images.
    sr_maths_trig(SR_INT32_TO_FIXED(0), &sina, &cosa);
    if (sina != 0 || cosa != SR_FIXED_1) { assert(false); return 1; }
    sr_maths_trig(SR_INT32_TO_FIXED(90), &sina, &cosa);
    if (sina != SR_FIXED_1 || cosa != 0) { assert(false); return 1; }
    for (int32_t degrees = 0; degrees < 180; ++degrees)
    {
        sr_fixed_t sina_opposite = 0, cosa_opposite = 0;
        sr_maths_trig(SR_INT32_TO_FIXED(degrees), &sina, &cosa);
        sr_maths_trig(SR_INT32_TO_FIXED(degrees + 180), &sina_opposite, &cosa_opposite);
        if (sina_opposite != -sina || cosa_opposite != -cosa) { assert(false); return 1; }
    }

    // The reciprocal square root must hold up across the whole range, not just near 1.
    if (sr_maths_reciprocal_sqrt(SR_INT32_TO_FIXED(4)) != SR_FIXED_HALF) { assert(false); return 1; }
    const float one_unit = SR_FIXED_TO_FLOAT(SR_FIXED_EPSILON);
    if (sfabsf(SR_FIXED_TO_FLOAT(sr_maths_reciprocal_sqrt(SR_INT32_TO_FIXED(40000))) - 0.005f) > one_unit) { assert(false); return 1; }
    if (sfabsf(SR_FIXED_TO_FLOAT(sr_maths_reciprocal_sqrt(SR_INT32_TO_FIXED(400000))) - 0.0015811f) > one_unit) { assert(false); return 1; }
	
    return 0;
}

static int32_t run_pixel_pack_tests(void)
{
    uint32_t r = 123, g = 45, b = 67;
    sr_pixel_t p = sr_pack_pixel(r, g, b);
    uint8_t ur, ug, ub;
    sr_unpack_pixel(p, &ur, &ug, &ub);
    uint32_t expected_r = (uint8_t)(((uint8_t)(r) >> (8 - sr_pixel_size_r)) << (8 - sr_pixel_size_r));
    uint32_t expected_g = (uint8_t)(((uint8_t)(g) >> (8 - sr_pixel_size_g)) << (8 - sr_pixel_size_g));
    uint32_t expected_b = (uint8_t)(((uint8_t)(b) >> (8 - sr_pixel_size_b)) << (8 - sr_pixel_size_b));
    if (ur != expected_r || ug != expected_g || ub != expected_b) { assert(false); return 1; }
    return 0;
}

/* Helper used by run_macro_side_effect_test to reliably produce a side-effect. */
static int32_t __side_effect_counter = 0;
static sr_fixed_t __side_effect_val(sr_fixed_t v)
{
    ++__side_effect_counter;
    return v;
}

static int32_t run_macro_side_effect_test(void)
{
    __side_effect_counter = 0;
    sr_fixed_t val = SR_INT32_TO_FIXED(1);
    sr_fixed_t r = SR_FIXED_ROUND(__side_effect_val(val));
    SR_UNUSED(r);
    if (__side_effect_counter != 1) { assert(false); return 1; }
    return 0;
}

void test_fixed(void)
{
    int32_t failures = 0;

    failures += run_rounding_case(0.25f, 0);
    failures += run_rounding_case(0.4999f, 0);
    failures += run_rounding_case(0.5f, 1);
    failures += run_rounding_case(0.75f, 1);
    failures += run_rounding_case(1.2f, 1);
    failures += run_rounding_case(1.5f, 2);

    failures += run_rounding_case(-0.25f, 0);
    failures += run_rounding_case(-0.4999f, 0);
    failures += run_rounding_case(-0.5f, -1);
    failures += run_rounding_case(-0.75f, -1);
    failures += run_rounding_case(-1.5f, -2);

    failures += run_floor_ceiling_truncate_case(0.25f, 0, 1, 0);
    failures += run_floor_ceiling_truncate_case(-0.25f, -1, 0, 0);
    failures += run_floor_ceiling_truncate_case(1.5f, 1, 2, 1);

    failures += run_mul_div_case(1.5f, 2.0f);
    failures += run_mul_div_case(5.0f, 0.5f);

    failures += run_conversion_case(0);
    failures += run_conversion_case(1);
    failures += run_conversion_case(-1);

    failures += run_trig_and_reciprocal_tests();

    failures += run_pixel_pack_tests();

    failures += run_macro_side_effect_test();

    assert(failures == 0);
    SR_UNUSED(failures);    // read only by the assert, which NDEBUG removes
}

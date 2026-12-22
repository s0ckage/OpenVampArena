/* SPDX-License-Identifier: GPL-2.0-or-later
 * Radial curve. Speed is counts/ms, or cm/s with m_cpi.
 * Formula described by injx, ESR post 2087765. No external engine code. */
static float OVA_AccelSensitivity(float base, float speed, float accel,
                                  float offset, float power, float cap)
{
    float excess = speed - offset;
    if (accel == 0.0f) return base;
    if (excess > 0.0f) {
        float scaled = excess * fabsf(accel);
        double change = power == 2.0f ? scaled : pow(scaled, power - 1.0f);
        double result = accel < 0.0f ? base - change : base + change;
        if (cap > 0.0f && result > cap) return cap;
        if (!(result >= -FLT_MAX && result <= FLT_MAX)) return base;
        base = (float)result;
    }
    return cap > 0.0f && base > cap ? cap : base;
}

/* Adapt the software mixer's near-pass envelope to OpenAL source pitch.
 * Positions use Quake units and velocities use Quake units per second. */
static float OVA_RocketTrailPitch(const vec3_t source, const vec3_t velocity,
    const vec3_t listener, const vec3_t listenerVelocity, float soundSpeed,
    float factor) {
    vec3_t separation, relativeVelocity, projected;
    float distanceSquared, ratio;
    int axis;

    if (Q_isnan(factor) || Q_isnan(soundSpeed) || factor <= 0 || soundSpeed < 1000)
        return 1.0f;
    for (axis = 0; axis < 3; axis++) {
        if (Q_isnan(source[axis]) || Q_isnan(listener[axis]) ||
            Q_isnan(velocity[axis]) || Q_isnan(listenerVelocity[axis]) ||
            fabs(source[axis]) > 1000000 || fabs(listener[axis]) > 1000000 ||
            fabs(velocity[axis]) > 4096 || fabs(listenerVelocity[axis]) > 4096)
            return 1.0f;
    }
    if (VectorLengthSquared(velocity) <= 1.0f)
        return 1.0f;
    VectorSubtract(source, listener, separation);
    VectorSubtract(velocity, listenerVelocity, relativeVelocity);
    VectorMA(separation, 9000.0f / soundSpeed, relativeVelocity, projected);
    distanceSquared = VectorLengthSquared(separation);
    if (distanceSquared < 1.0f)
        distanceSquared = 1.0f;
    ratio = VectorLengthSquared(projected) / (100.0f * distanceSquared);
    return Com_Clamp(1.0f, 6.0f, 1.0f + factor * (ratio - 1.0f));
}

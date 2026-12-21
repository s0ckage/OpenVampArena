/* Direct QL engine-usercmd/server-state replays establish this extra rule
 * after ordinary projection is exhausted, in air and flat ground controls.
 * Ground crouch after an800UPS launch distinguishes the base-speed floor
 * from an unbounded low-speed gain. The actual CA/vpql references
 * enable pmove_BunnyHop. Keep the bonus separate from the
 * AutoHop input feature, and leave legacy/custom profiles unchanged. */
static void PM_OVAQLForwardBunnyHop(const vec3_t wishdir,float wishspeed) {
    vec3_t horizontal;
    float speed,gain;
    if(!pm->ovaQlPhysics || pm->cmd.forwardmove<=0 || pm->cmd.rightmove ||
       pm->ps->speed<=0 || DotProduct(pm->ps->velocity,wishdir)<wishspeed)return;
    VectorCopy(pm->ps->velocity,horizontal);horizontal[2]=0;
    speed=VectorLength(horizontal);
    if(speed<pm->ps->speed)speed=pm->ps->speed;
    gain=1.1f*(1.0f-speed/(2.0f*pm->ps->speed));
    /* Preserve the PQL reference gain at 125 Hz without rewarding extra usercmds. */
    if (PM_OvaQlJumpPhysics()) gain *= pml.msec / 8.0f;
    if(gain>0)VectorMA(pm->ps->velocity,gain,wishdir,pm->ps->velocity);
}

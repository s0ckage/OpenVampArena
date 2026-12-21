/* Shared own/teammate HP policy; no Cvars, allocations or renderer state. */
static void OVA_HudHealthColor(int health,float alpha,vec4_t color) {
    color[0]=color[1]=color[2]=1.0f;color[3]=alpha;
    /* User-selected HUD presentation: white through500 inclusive. Preserve
     * the existing over-limit treatment without changing health/game rules. */
    if(health>500){color[0]=color[2]=0.0f;}
}

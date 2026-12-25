/* SPDX-License-Identifier: GPL-2.0-or-later */

/* One short-lived scene ribbon per visible missile. The adjacent quads share
 * vertices and color at every seam. No particles, lights or simulation state. */
#define OVA_FIRE_TRAIL_MAX_SEGMENTS 7

typedef struct {
    trajectory_t path;
    int entityNum, updatedAt, endTime;
    float scale;
    qboolean active, grenade, stopped;
} ovaFireTrail_t;

#define OVA_FIRE_TRAIL_CAPACITY 48
static ovaFireTrail_t fireTrails[OVA_FIRE_TRAIL_CAPACITY];

static qboolean fireTrailsActive;

void CG_ClearFireMissileTrails(void) {
    if (!fireTrailsActive) return;
    fireTrailsActive = qfalse;
    memset(fireTrails, 0, sizeof(fireTrails));
}

static void CG_TrackFireMissileTrail(centity_t *ent, qboolean grenade, int impact) {
    ovaFireTrail_t *trail = NULL, *oldest = &fireTrails[0];
    int i;
    for (i = 0; i < (int)(sizeof(fireTrails)/sizeof(fireTrails[0])); ++i) {
        ovaFireTrail_t *candidate = &fireTrails[i];
        if (candidate->active && candidate->entityNum == ent->currentState.number &&
            candidate->path.trTime == ent->currentState.pos.trTime &&
            DistanceSquared(candidate->path.trBase, ent->currentState.pos.trBase) < 0.01f) {
            trail = candidate;
            break;
        }
        if (!candidate->active || (oldest->active && candidate->updatedAt < oldest->updatedAt))
            oldest = candidate;
    }
    if (!trail) {
        trail = oldest;
        trail->path = ent->currentState.pos;
        trail->entityNum = ent->currentState.number;
        trail->grenade = grenade;
        trail->scale = CG_RaceActorVisualScale(CG_MissileOwner(ent));
        trail->active = qtrue;
    }
    fireTrailsActive = qtrue;
    trail->updatedAt = cg.time;
    trail->stopped = impact > 0 && impact <= cg.time;
    trail->endTime = trail->stopped ? impact : cg.time;
}

static void CG_DrawFireMissileTrail(const ovaFireTrail_t *trail, float opacity) {
    const trajectory_t *path = &trail->path;
    const qboolean grenade = trail->grenade;
    const int impact = trail->stopped ? trail->endTime : 0;
    vec3_t positions[OVA_FIRE_TRAIL_MAX_SEGMENTS + 1], across, previousAcross, velocity;
    polyVert_t sides[OVA_FIRE_TRAIL_MAX_SEGMENTS + 1][2], quads[2*OVA_FIRE_TRAIL_MAX_SEGMENTS][4];
    qboolean dry[OVA_FIRE_TRAIL_MAX_SEGMENTS + 1];
    float scale, speed, radius;
    int first, last, segments, duration, count = 0, i, j;

    scale = trail->scale;
    BG_EvaluateTrajectoryDelta(path, trail->endTime, velocity);
    speed = VectorLength(velocity);
    // Fade both ends of a detached segment. At impact the ribbon should
    // dissipate into the flash rather than hanging in the air as a rod.
    if (impact) {
        float fade = 1.f - Com_Clamp(0.f,1.f,(cg.time-impact)/(grenade?260.f:165.f));
        if (fade<=0.f) return;
        opacity*=fade*fade;
    }
    duration = grenade ? 490 : 370;
    if (speed > 1.0f)
        duration = MIN(duration, (int)((grenade ? 265000.0f : 345000.0f) * scale / speed));
    if (!OVA_FireMissileTrailWindow(cg.time, path->trTime, impact, duration, &first, &last))
        return;

    segments = MIN(grenade ? OVA_FIRE_TRAIL_MAX_SEGMENTS : 5, last - first);
    for (i = 0; i <= segments; ++i) {
        BG_EvaluateTrajectory(path, first + (last - first) * i / segments, positions[i]);
        dry[i] = !(CG_PointContents(positions[i], -1) &
                   (CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_LAVA));
    }

    radius = (grenade ? 3.1f : 3.6f) * scale;
    VectorClear(previousAcross);
    for (i = 0; i <= segments; ++i) {
        const float t = (float)i / segments;
        float width = radius * (.24f + .76f * t * (2.f-t));
        vec3_t tangent, toEye;
        int alpha;
        VectorSubtract(positions[MIN(i + 1, segments)], positions[MAX(i - 1, 0)], tangent);
        if (VectorNormalize(tangent) == 0) {
            dry[i] = qfalse;
            continue;
        }
        VectorSubtract(cg.refdef.vieworg, positions[i], toEye);
        CrossProduct(tangent, toEye, across);
        if (VectorNormalize(across) == 0)
            PerpendicularVector(across, tangent);
        if (DotProduct(across, previousAcross) < 0) VectorNegate(across, across);
        VectorCopy(across, previousAcross);
        if(cg_modernWeaponEffects.integer) {
            float phase=(cg.time&65535)*.01917476f+trail->entityNum*1.62f;
            float swirl=sin(phase+7.f*t)+.4f*sin(phase*2.f-11.f*t);
            width*=1.f+.16f*swirl*(1.f-t);
            VectorMA(positions[i],radius*.58f*swirl*(1.f-t),across,positions[i]);
        }
        alpha = (int)(255.0f * opacity * (grenade ? .68f : .58f) * t * t * (3.f - 2.f*t) *
            Com_Clamp(0.0f, 1.0f, (last - first) / 110.0f));
        for (j = 0; j < 2; ++j) {
            polyVert_t *side = &sides[i][j];
            VectorMA(positions[i], j ? width : -width, across, side->xyz);
            side->st[0] = j;
            side->st[1] = t;
            side->modulate[0] = 255;
            side->modulate[1] = 255;
            side->modulate[2] = 255;
            if(cg_modernWeaponEffects.integer) {
                side->modulate[1]=(byte)(116+139*t);
                side->modulate[2]=(byte)(68+160*t*t);
            }
            side->modulate[3] = alpha;
        }
    }

    for (i = 0; i < segments; ++i) {
        if (!dry[i] || !dry[i + 1] || DistanceSquared(positions[i], positions[i + 1]) < .01f)
            continue;
        quads[count][0] = sides[i][0];
        quads[count][1] = sides[i][1];
        quads[count][2] = sides[i + 1][1];
        quads[count][3] = sides[i + 1][0];
        ++count;
        if(cg_modernWeaponEffects.integer) {
            // Share the original ribbon batch and exactly the same end
            // positions. Do not join the pre-bounce and post-bounce paths.
            for(j=0;j<4;++j) {
                int n=j<2?i:i+1;
                polyVert_t *hot=&quads[count][j];
                vec3_t delta;
                *hot=quads[count-1][j];
                VectorSubtract(hot->xyz,positions[n],delta);
                VectorMA(positions[n],.31f,delta,hot->xyz);
                hot->modulate[1]=hot->modulate[2]=255;
                hot->modulate[3]=(byte)(.52f*hot->modulate[3]);
            }
            ++count;
        }
    }
    if (!count) return;
    if (!cgs.media.ovaFireTrailShader)
        cgs.media.ovaFireTrailShader = trap_R_RegisterShader("ova/weapon/fire_missile_trail");
    trap_R_AddPolysToScene(cgs.media.ovaFireTrailShader, 4, quads[0], count);
    // A pair of small co-moving embers. Sample only the current path
    // window so neither particle can interpolate across a bounce.
    if(cg_modernWeaponEffects.integer && cgs.media.ovaImpactSparkShader && segments>=3) {
        vec3_t driftAxis;
        if(VectorNormalize(velocity)>0.f)PerpendicularVector(driftAxis,velocity);
        else VectorSet(driftAxis,1,0,0);
        for(i=0;i<2;i++) {
            refEntity_t spark;
            float age=((cg.time-path->trTime+127*i)%255)/255.f;
            float gain=opacity*(4.f*age*(1.f-age))*Com_Clamp(0,1,(last-first)/140.f);
            int birth=last-(int)((last-first)*age*.72f);
            if(gain<.02f || birth<first) continue;
            memset(&spark,0,sizeof(spark));
            BG_EvaluateTrajectory(path,birth,spark.origin);
            VectorMA(spark.origin,(i?-1.f:1.f)*radius*(1.f+age),driftAxis,spark.origin);
            spark.origin[2]+=age*age*6.f;
            if(CG_PointContents(spark.origin,-1)&(CONTENTS_SOLID|CONTENTS_WATER|CONTENTS_SLIME|CONTENTS_LAVA))continue;
            spark.reType=RT_SPRITE;spark.customShader=cgs.media.ovaImpactSparkShader;
            spark.radius=scale*(1.1f-.54f*age);
            spark.shaderRGBA[0]=255;spark.shaderRGBA[1]=(byte)(179.f-91.f*age);
            spark.shaderRGBA[2]=36;spark.shaderRGBA[3]=(byte)(150.f*gain);
            trap_R_AddRefEntityToScene(&spark);
        }
    }
    if(cg_modernWeaponEffects.integer && dry[segments/2] && cg_ovaLighting.integer==2 &&
       cg_weaponLight.integer>0) {
        float glow=.28f*opacity*Com_Clamp(0,1,cg_weaponLight.integer*.01f)*
            Com_Clamp(0,1,(last-first)/165.f);
        trap_R_AddLightToScene(positions[segments/2],68.f*scale,glow,.37f*glow,.08f*glow);
    }
}

void CG_AddFireMissileTrails(void) {
    float opacity;
    int i;
    if (!fireTrailsActive) return;
    opacity = Com_Clamp(0.0f, 1.0f, cg_ovaFireTrailOpacity.value * .01f);
    if (cg_ovaMissileTrail.integer != 3 || opacity <= 0.0f) {
        CG_ClearFireMissileTrails();
        return;
    }
    fireTrailsActive = qfalse;
    for (i = 0; i < (int)(sizeof(fireTrails)/sizeof(fireTrails[0])); ++i) {
        ovaFireTrail_t *trail = &fireTrails[i];
        if (!trail->active) continue;
        if (cg.time < trail->updatedAt || cg.time - trail->endTime > 1220) {
            trail->active = qfalse;
            continue;
        }
        if (trail->updatedAt < cg.time) trail->stopped = qtrue;
        fireTrailsActive = qtrue;
        CG_DrawFireMissileTrail(trail, opacity);
    }
}

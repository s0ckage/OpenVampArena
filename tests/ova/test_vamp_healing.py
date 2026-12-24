# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the server's actual Vamp damage block and HUD bit packing."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

GAME = Path(__file__).resolve().parents[2] / "gamecode/code/game"


class VampHealing(unittest.TestCase):
    def test_healing(self):
        source = (GAME / "g_combat.c").read_text(encoding="latin1")
        start = source.index("/* OPENVAMPARENA_RUNTIME26_VAMPIRE_DAMAGE:")
        block = source[start:source.index("if ( g_damagePlums.integer", start)]
        macros = "\n".join(line for line in (GAME / "bg_public.h").read_text().splitlines()
                           if line.startswith("#define OVA_VAMP_HEAL"))
        program = r"""
#include <limits.h>
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "Failed: %s\n", #x); return 1; } } while (0)
enum { MOD_GAUNTLET, MOD_MACHINEGUN, MOD_SHOTGUN, MOD_GRENADE, MOD_GRENADE_SPLASH,
       MOD_ROCKET, MOD_ROCKET_SPLASH, MOD_LIGHTNING, MOD_RAILGUN, MOD_PLASMA,
       MOD_PLASMA_SPLASH, MOD_FALLING };
enum { STAT_MOVEMENT_KEYS, STAT_HEALTH };
typedef struct { struct { int stats[2]; } ps; } client_t;
typedef struct { client_t *client; int health; } entity_t;
static struct { float value; } g_vampire = {0.75f};
static struct { int integer; } g_vampireMaxHealth = {500};
static int healed, events, same;
static int OnSameTeam(entity_t *a, entity_t *b) { return same; }
static void OVA_RecordArenaHealing(entity_t *a, int gained) { healed += gained; events++; }
""" + macros + """
static void hit(entity_t *attacker, entity_t *targ, int mod, int take, int asave) {
""" + block + """
}
int main(void) {
    client_t ac = {0}, vc = {0};
    entity_t a = {&ac, 100}, v = {&vc, 35};
    int *keys = &ac.ps.stats[STAT_MOVEMENT_KEYS];
    const int initial = (OVA_VAMP_HEAL_MAX << OVA_VAMP_HEAL_SHIFT) | 5;
    const int caps[] = {500, 500, 0, -1, 500, 500};
    const int hp[] = {510, 500, 10, 10, 0, -10};
    for (int i = 0; i < 6; i++) {
        a.health = ac.ps.stats[STAT_HEALTH] = hp[i];
        *keys = initial;
        g_vampireMaxHealth.integer = caps[i];
        hit(&a, &v, MOD_MACHINEGUN, 20, 20);
        CHECK(a.health == hp[i] && ac.ps.stats[STAT_HEALTH] == hp[i]);
        CHECK(!events && !healed && *keys == initial);
    }
    g_vampireMaxHealth.integer = 500;
    for (int mod = MOD_GAUNTLET; mod <= MOD_PLASMA_SPLASH; mod++) {
        a.health = 100;
        *keys = initial;
        healed = events = 0;
        hit(&a, &v, mod, 100, 5);
        CHECK(a.health == 130 && ac.ps.stats[STAT_HEALTH] == 130);
        CHECK(healed == 30 && events == 1);
        CHECK(OVA_VAMP_HEAL(*keys) == 29 && (*keys & ~OVA_VAMP_HEAL_BITS) == 5);
    }
    a.health = 490;
    healed = events = 0;
    hit(&a, &v, MOD_ROCKET, 100, 5);
    CHECK(a.health == 500 && healed == 10 && events == 1 && OVA_VAMP_HEAL(*keys) == 39);
    g_vampireMaxHealth.integer = INT_MAX;
    a.health = INT_MAX - 5;
    hit(&a, &v, MOD_GRENADE, 100, 5);
    CHECK(a.health == INT_MAX && healed == 15 && events == 2);
    g_vampireMaxHealth.integer = 500;
    a.health = 150;
    healed = events = 0;
    hit(&a, &a, MOD_MACHINEGUN, 20, 20);
    hit(&a, &v, MOD_FALLING, 20, 20);
    hit(&a, &v, MOD_PLASMA, 1, 0);
    same = 1;
    hit(&a, &v, MOD_RAILGUN, 20, 20);
    same = 0;
    g_vampire.value = 0;
    hit(&a, &v, MOD_ROCKET, 20, 20);
    CHECK(a.health == 150 && !healed && !events);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            (work / "vamp.c").write_text(program)
            compiler = (["cl", "/nologo", "/std:c11", "vamp.c"] if shutil.which("cl")
                        else ["cc", "-std=c11", "vamp.c", "-o", "vamp"])
            subprocess.run(compiler, cwd=work, check=True)
            subprocess.run([work / ("vamp.exe" if (work / "vamp.exe").exists() else "vamp")],
                           cwd=work, check=True)


if __name__ == "__main__":
    unittest.main()

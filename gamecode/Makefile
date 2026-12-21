# Build the three OVA QVMs with one host toolchain and one shared game layer.
.DEFAULT_GOAL := all
BUILD_DIR ?= build
HOST_CC ?= gcc
HOST_CFLAGS ?= -std=gnu17 -O2 -Wall -fno-strict-aliasing
QVM_FLAGS := -DWITH_MULTITOURNAMENT

ifeq ($(OS),Windows_NT)
HOST_EXT := .exe
endif

TOOLS := code/tools
LCC := $(TOOLS)/lcc
ASM := $(TOOLS)/asm
HOST_CPPFLAGS := -DTEMPDIR='"/tmp"' -DSYSTEM='""' -I$(LCC)/src -I$(LCC)/lburg

lburg := $(BUILD_DIR)/tools/lburg/lburg$(HOST_EXT)
q3cpp := $(BUILD_DIR)/tools/q3cpp$(HOST_EXT)
q3rcc := $(BUILD_DIR)/tools/q3rcc$(HOST_EXT)
q3lcc := $(BUILD_DIR)/tools/q3lcc$(HOST_EXT)
q3asm := $(BUILD_DIR)/tools/q3asm$(HOST_EXT)
dagcheck := $(BUILD_DIR)/tools/rcc/dagcheck.c

LBURG_OBJECTS := $(BUILD_DIR)/tools/lburg/lburg.o $(BUILD_DIR)/tools/lburg/gram.o
RCC_OBJECTS := $(BUILD_DIR)/tools/rcc/alloc.o $(BUILD_DIR)/tools/rcc/bind.o $(BUILD_DIR)/tools/rcc/bytecode.o $(BUILD_DIR)/tools/rcc/dag.o $(BUILD_DIR)/tools/rcc/dagcheck.o $(BUILD_DIR)/tools/rcc/decl.o $(BUILD_DIR)/tools/rcc/enode.o $(BUILD_DIR)/tools/rcc/error.o $(BUILD_DIR)/tools/rcc/event.o $(BUILD_DIR)/tools/rcc/expr.o $(BUILD_DIR)/tools/rcc/gen.o $(BUILD_DIR)/tools/rcc/init.o $(BUILD_DIR)/tools/rcc/inits.o $(BUILD_DIR)/tools/rcc/input.o $(BUILD_DIR)/tools/rcc/lex.o $(BUILD_DIR)/tools/rcc/list.o $(BUILD_DIR)/tools/rcc/main.o $(BUILD_DIR)/tools/rcc/null.o $(BUILD_DIR)/tools/rcc/output.o $(BUILD_DIR)/tools/rcc/prof.o $(BUILD_DIR)/tools/rcc/profio.o $(BUILD_DIR)/tools/rcc/simp.o $(BUILD_DIR)/tools/rcc/stmt.o $(BUILD_DIR)/tools/rcc/string.o $(BUILD_DIR)/tools/rcc/sym.o $(BUILD_DIR)/tools/rcc/symbolic.o $(BUILD_DIR)/tools/rcc/trace.o $(BUILD_DIR)/tools/rcc/tree.o $(BUILD_DIR)/tools/rcc/types.o
CPP_OBJECTS := $(BUILD_DIR)/tools/cpp/cpp.o $(BUILD_DIR)/tools/cpp/lex.o $(BUILD_DIR)/tools/cpp/nlist.o $(BUILD_DIR)/tools/cpp/tokens.o $(BUILD_DIR)/tools/cpp/macro.o $(BUILD_DIR)/tools/cpp/eval.o $(BUILD_DIR)/tools/cpp/include.o $(BUILD_DIR)/tools/cpp/hideset.o $(BUILD_DIR)/tools/cpp/getopt.o $(BUILD_DIR)/tools/cpp/unix.o
LCC_OBJECTS := $(BUILD_DIR)/tools/etc/lcc.o $(BUILD_DIR)/tools/etc/bytecode.o
ASM_OBJECTS := $(BUILD_DIR)/tools/asm/q3asm.o $(BUILD_DIR)/tools/asm/cmdlib.o

.PHONY: all
all: $(BUILD_DIR)/vm/qagame.qvm $(BUILD_DIR)/vm/cgame.qvm $(BUILD_DIR)/vm/ui.qvm

define host_objects
$(1): $(BUILD_DIR)/tools/$(2)/%.o: $(3)/%.c
	@mkdir -p "$$(@D)"
	$(HOST_CC) $(HOST_CFLAGS) $(HOST_CPPFLAGS) -MMD -MP -c "$$<" -o "$$@"
endef

$(eval $(call host_objects,$(LBURG_OBJECTS),lburg,$(LCC)/lburg))
$(eval $(call host_objects,$(filter-out $(BUILD_DIR)/tools/rcc/dagcheck.o,$(RCC_OBJECTS)),rcc,$(LCC)/src))
$(eval $(call host_objects,$(CPP_OBJECTS),cpp,$(LCC)/cpp))
$(eval $(call host_objects,$(LCC_OBJECTS),etc,$(LCC)/etc))
$(eval $(call host_objects,$(ASM_OBJECTS),asm,$(ASM)))

$(BUILD_DIR)/tools/rcc/dagcheck.o: $(dagcheck)
	$(HOST_CC) $(HOST_CFLAGS) $(HOST_CPPFLAGS) -MMD -MP -Wno-unused -c "$<" -o "$@"

$(dagcheck): $(lburg) $(LCC)/src/dagcheck.md
	@mkdir -p "$(@D)"
	"$(lburg)" "$(LCC)/src/dagcheck.md" "$@"

$(lburg): $(LBURG_OBJECTS)
$(q3cpp): $(CPP_OBJECTS)
$(q3rcc): $(RCC_OBJECTS)
$(q3asm): $(ASM_OBJECTS)
$(lburg) $(q3cpp) $(q3rcc) $(q3asm):
	$(HOST_CC) $(HOST_CFLAGS) $^ -o "$@"

$(q3lcc): $(LCC_OBJECTS) $(q3cpp) $(q3rcc)
	$(HOST_CC) $(HOST_CFLAGS) $(LCC_OBJECTS) -o "$@"

GAME_SOURCES := \
	code/game/g_main.c \
	code/game/ai_chat.c \
	code/game/ai_cmd.c \
	code/game/ai_dmnet.c \
	code/game/ai_dmq3.c \
	code/game/ai_main.c \
	code/game/ai_team.c \
	code/game/ai_vcmd.c \
	code/game/bg_misc.c \
	code/game/bg_lib.c \
	code/game/bg_pmove.c \
	code/game/bg_slidemove.c \
	code/game/g_active.c \
	code/game/g_arenas.c \
	code/game/g_admin.c \
	code/game/g_bot.c \
	code/game/g_client.c \
	code/game/g_cmds.c \
	code/game/g_cmds_ext.c \
	code/game/g_combat.c \
	code/game/g_items.c \
	code/game/bg_alloc.c \
	code/game/g_fileops.c \
	code/game/g_killspree.c \
	code/game/g_misc.c \
	code/game/g_missile.c \
	code/game/g_mover.c \
	code/game/g_playerstore.c \
	code/game/g_session.c \
	code/game/g_spawn.c \
	code/game/g_svcmds.c \
	code/game/g_svcmds_ext.c \
	code/game/g_target.c \
	code/game/g_team.c \
	code/game/g_trigger.c \
	code/game/g_unlagged.c \
	code/game/g_utils.c \
	code/game/g_vote.c \
	code/game/g_weapon.c \
	code/qcommon/q_math.c \
	code/qcommon/q_shared.c

CGAME_SOURCES := \
	code/cgame/cg_main.c \
	code/qcommon/ova_character_profile.c \
	code/game/bg_misc.c \
	code/game/bg_lib.c \
	code/game/bg_pmove.c \
	code/game/bg_slidemove.c \
	code/cgame/cg_challenges.c \
	code/cgame/cg_consolecmds.c \
	code/cgame/cg_draw.c \
	code/cgame/cg_drawtools.c \
	code/cgame/cg_hud.c \
	code/cgame/cg_effects.c \
	code/cgame/cg_ents.c \
	code/cgame/cg_event.c \
	code/cgame/cg_info.c \
	code/cgame/cg_localents.c \
	code/cgame/cg_marks.c \
	code/cgame/cg_players.c \
	code/cgame/cg_playerstate.c \
	code/cgame/cg_predict.c \
	code/cgame/cg_scoreboard.c \
	code/cgame/cg_servercmds.c \
	code/cgame/cg_snapshot.c \
	code/cgame/cg_unlagged.c \
	code/cgame/cg_view.c \
	code/cgame/cg_weapons.c \
	code/qcommon/q_math.c \
	code/qcommon/q_shared.c

UI_SOURCES := \
	code/q3_ui/ui_main.c \
	code/qcommon/ova_character_profile.c \
	code/game/bg_misc.c \
	code/game/bg_lib.c \
	code/q3_ui/ui_addbots.c \
	code/q3_ui/ui_atoms.c \
	code/q3_ui/ui_confirm.c \
	code/q3_ui/ui_connect.c \
	code/q3_ui/ui_controls2.c \
	code/q3_ui/ui_demo2.c \
	code/q3_ui/ui_display.c \
	code/q3_ui/ui_gameinfo.c \
	code/q3_ui/ui_ingame.c \
	code/q3_ui/ui_menu.c \
	code/q3_ui/ui_mfield.c \
	code/q3_ui/ui_network.c \
	code/q3_ui/ui_password.c \
	code/q3_ui/ui_playermodel.c \
	code/q3_ui/ui_players.c \
	code/q3_ui/ui_playersettings.c \
	code/q3_ui/ui_preferences.c \
	code/q3_ui/ui_qmenu.c \
	code/q3_ui/ui_removebots.c \
	code/q3_ui/ui_serverinfo.c \
	code/q3_ui/ui_servers2.c \
	code/q3_ui/ui_setup.c \
	code/q3_ui/ui_sound.c \
	code/q3_ui/ui_specifyserver.c \
	code/q3_ui/ui_startserver.c \
	code/q3_ui/ui_team.c \
	code/q3_ui/ui_teamorders.c \
	code/q3_ui/ui_video.c \
	code/q3_ui/ui_votemenu.c \
	code/q3_ui/ui_votemenu_fraglimit.c \
	code/q3_ui/ui_votemenu_timelimit.c \
	code/q3_ui/ui_votemenu_kick.c \
	code/q3_ui/ui_votemenu_map.c \
	code/q3_ui/ui_votemenu_nextmap.c \
	code/q3_ui/ui_votemenu_custom.c \
	code/qcommon/q_math.c \
	code/qcommon/q_shared.c

# Assembly order fixes vmMain at the module entry and preserves byte provenance.
vm_asm = $(patsubst code/%.c,$(BUILD_DIR)/$(1)/%.asm,$(2))
game_asm := $(call vm_asm,game,$(GAME_SOURCES))
cgame_asm := $(call vm_asm,cgame,$(CGAME_SOURCES))
ui_asm := $(call vm_asm,ui,$(UI_SOURCES))
vm_headers := $(shell find code -type f \( -name '*.h' -o -name '*.inc' \) -print) ../code/qcommon/ova_usercmd_history.h ../code/qcommon/ova_download_flags.h ../code/qcommon/ova_generated_map.h ../code/qcommon/ova_low_latency.h

$(BUILD_DIR)/game/%.asm: code/%.c $(q3lcc) $(vm_headers)
	@mkdir -p "$(@D)"
	"$(q3lcc)" $(if $(filter code/qcommon/%,$<),,-DQAGAME $(QVM_FLAGS)) -o "$@" "$<"
$(BUILD_DIR)/cgame/%.asm: code/%.c $(q3lcc) $(vm_headers)
	@mkdir -p "$(@D)"
	"$(q3lcc)" $(if $(filter code/qcommon/%,$<),,-DCGAME $(QVM_FLAGS)) -o "$@" "$<"
$(BUILD_DIR)/ui/%.asm: code/%.c $(q3lcc) $(vm_headers)
	@mkdir -p "$(@D)"
	"$(q3lcc)" $(if $(filter code/qcommon/%,$<),,-DUI $(QVM_FLAGS)) -o "$@" "$<"

$(BUILD_DIR)/vm/qagame.qvm: $(game_asm) code/game/g_syscalls.asm $(q3asm)
$(BUILD_DIR)/vm/cgame.qvm: $(cgame_asm) code/cgame/cg_syscalls.asm $(q3asm)
$(BUILD_DIR)/vm/ui.qvm: $(ui_asm) code/ui/ui_syscalls.asm $(q3asm)
$(BUILD_DIR)/vm/qagame.qvm $(BUILD_DIR)/vm/cgame.qvm $(BUILD_DIR)/vm/ui.qvm:
	@mkdir -p "$(@D)"
	"$(q3asm)" -o "$@" $(filter %.asm,$^)

-include $(LBURG_OBJECTS:.o=.d) $(RCC_OBJECTS:.o=.d) $(CPP_OBJECTS:.o=.d) $(LCC_OBJECTS:.o=.d) $(ASM_OBJECTS:.o=.d)

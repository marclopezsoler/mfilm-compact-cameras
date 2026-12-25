# M-Film's film OS as a Magic Lantern module. ml/build_filmos_sx70.sh puts beside this file: core/ (src/),
# shared/ (chdk/core/) and fos/ (the film OS with its two patches), and builds it in modules/filmos.
MODULE_NAME = filmos
CORE = mfilm_fmt mfilm_mem mfilm_cr2 mfilm_cr3 mfilm_roll
SHARED = mf_port mf_rolls
FOS = gfx film font ui shelf spr pages hud print dark dev lab looks jpeg lang
FOS_SHARED = eos_pages eos_dark touch tfont dial lite lens
OWN = sx_module sx_io sx_core fos_cr3 $(CORE) $(SHARED) $(addprefix fos_,$(FOS) $(FOS_SHARED))
MODULE_OBJS = $(patsubst %,$(BUILD_DIR)/%.o,$(OWN))
TOP_DIR = ../..

include $(TOP_DIR)/modules/Makefile

DEFS = -DFOS_POWERSHOT -DFOS_LOWMEM -DFOS_CR3 -DMF_SX70 -DMF_NO_COUNTER -DMF_ROLLS_IN_MFILM -DMF_WITH_CR3 \
       -DMF_CAMERA_KIND=CAMERA_KEYS -DMF_RAW_EXT=\".CR3\" $(MF_DEFS)
# nothing of Magic Lantern's headers in these: only shim/
PLAIN = -std=gnu11 -O2 -march=$(MODULE_ARCH) -marm -mlong-calls -mfloat-abi=soft -fno-strict-aliasing -fno-common \
        -fno-builtin-powf -Wall -Wno-unused-parameter $(DEFS) -Ishared -Ifos -I.

$(BUILD_DIR)/sx_module.o: MODULE_CFLAGS += -I$(TOP_DIR)/platform/SX70.111
$(BUILD_DIR)/sx_core.o $(BUILD_DIR)/fos_cr3.o: $(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(PLAIN) -Ishim -Icore -c -o $@ $<
$(addprefix $(BUILD_DIR)/,$(addsuffix .o,$(filter-out mfilm_roll,$(CORE)))): $(BUILD_DIR)/%.o: core/%.c | $(BUILD_DIR)
	$(CC) $(PLAIN) -Ishim -Icore -c -o $@ $<
$(BUILD_DIR)/mfilm_roll.o: core/mfilm_roll.c | $(BUILD_DIR)
	$(CC) $(PLAIN) -Ishim -Icore -c -o $@ $<
$(addprefix $(BUILD_DIR)/,$(addsuffix .o,$(SHARED))): $(BUILD_DIR)/%.o: shared/%.c | $(BUILD_DIR)
	$(CC) $(PLAIN) -Ishim -Icore -c -o $@ $<
$(patsubst %,$(BUILD_DIR)/fos_%.o,$(FOS)): $(BUILD_DIR)/%.o: fos/%.c | $(BUILD_DIR)
	$(CC) $(PLAIN) -w -Dsnprintf=mf_snprintf -c -o $@ $<
$(patsubst %,$(BUILD_DIR)/fos_%.o,$(FOS_SHARED)): $(BUILD_DIR)/%.o: shared/%.c | $(BUILD_DIR)
	$(CC) $(PLAIN) -w -Dsnprintf=mf_snprintf -c -o $@ $<

.DEFAULT_GOAL := $(BUILD_DIR)/module_complete

# M-Film as a Magic Lantern module. ml/build_sx70.sh copies this folder and M-Film's src/ (as core/)
# to modules/mfilm in a Magic Lantern tree and builds it there.
MODULE_NAME = mfilm
CORE = mfilm_fmt mfilm_menu mfilm_mem mfilm_cr2 mfilm_cr3 mfilm_dev_s
MODULE_OBJS = $(BUILD_DIR)/mfilm.o $(patsubst %,$(BUILD_DIR)/%.o,$(CORE))
TOP_DIR = ../..

include $(TOP_DIR)/modules/Makefile

$(BUILD_DIR)/mfilm.o: MODULE_CFLAGS += -Icore
$(BUILD_DIR)/%.o: core/%.c | $(BUILD_DIR)
	$(CC) -DMF_TARGET_ML -DMF_WITH_CR3 -Ishim -Icore $(CFLAGS) $(CDEPS_FLAGS) -c -o $@ $<

.DEFAULT_GOAL := $(BUILD_DIR)/module_complete

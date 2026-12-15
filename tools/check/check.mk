# Builds the check driver (check.c) in several configurations at once, each into
# $(BUILD)/<configuration>/check, compiling only what changed: common.sh's check_build runs it,
# with every variable below set.
#
#   REPO            the repository (the driver, Nuklear's demo, the posix platform)
#   ROOT            where lib/ and apps/ come from: REPO, or another revision's
#   BUILD           the output directory, a folder per configuration
#   CC, FLAGS       the compiler and the flags it compiles and links with
#   SHARED          the include paths and warnings (platforms/desktop/build_flags.txt)
#   CONFIGURATIONS  the configurations' names, and DEFINES_<name> each one's defines
#   EXAMPLES        the examples (apps/<example>) to build with examples.c, each into
#                   $(BUILD)/examples/<example>/<example>, with EXAMPLE_DEFINES; none if unset
#
# An object depends on the headers it includes (-MMD) and on its configuration's flags: a
# file holding them, rewritten only when they change. GNU Make 3.81 (macOS's) and later.

HERE := $(REPO)/tools/check
# The sources in apps/shared that app $(1)'s sources.txt names, as paths: none in a revision from
# before apps/shared, whose apps have their own.
SHARED_SOURCES = $(addprefix $(ROOT)/,$(shell grep -s '^apps/shared/' $(ROOT)/apps/$(1)/sources.txt))
# The demo's scenes and what they need, without the app around them (app.c): check.c is the app.
SOURCES := $(filter-out $(ROOT)/apps/demo/app.c,$(wildcard $(ROOT)/apps/demo/*.c)) $(call SHARED_SOURCES,demo) \
    $(ROOT)/lib/nuklear/nuklear_backbuffer.c \
    $(REPO)/external/Nuklear-4.13.4/demo/demo.c $(HERE)/platform_host.c $(REPO)/platforms/posix/platform_posix.c \
    $(REPO)/platforms/desktop/platform_files.c $(HERE)/check.c
OBJECTS := $(notdir $(SOURCES:.c=.o))
# The scenes' headers, ahead of the shared include paths, as the desktops' builds put an app's.
# Not added to SHARED, which the command line sets and so overrides.
APP := -I$(ROOT)/apps/demo
vpath %.c $(sort $(dir $(SOURCES)))

all: $(foreach configuration,$(CONFIGURATIONS),$(BUILD)/$(configuration)/check)

# The rules of configuration $(1).
define configuration
$(BUILD)/$(1)/check: $(addprefix $(BUILD)/$(1)/,$(OBJECTS))
	$$(CC) $$(FLAGS) -pthread -o $$@ $$^ -lm

$(BUILD)/$(1)/%.o: %.c $(BUILD)/$(1)/flags
	$$(CC) -std=gnu99 -c $$(FLAGS) -pthread $(APP) $$(SHARED) $$(DEFINES_$(1)) -MMD -MP -o $$@ $$<

$(BUILD)/$(1)/flags: FORCE
	@mkdir -p $$(@D)
	@echo '$$(CC) $$(FLAGS) $$(SHARED) $$(DEFINES_$(1)) $$(ROOT)' | cmp -s - $$@ || echo '$$(CC) $$(FLAGS) $$(SHARED) $$(DEFINES_$(1)) $$(ROOT)' > $$@

-include $(wildcard $(BUILD)/$(1)/*.d)
endef
$(foreach name,$(CONFIGURATIONS),$(eval $(call configuration,$(name))))

# The examples: each one's sources (apps/<example>/*.c and those of apps/shared it names),
# linked with examples.c and the platform files; those and apps/shared's are compiled once for
# them all.
EXAMPLE_PLATFORM := $(HERE)/examples.c $(REPO)/platforms/posix/platform_posix.c \
    $(REPO)/platforms/desktop/platform_desktop.c $(REPO)/platforms/desktop/platform_files.c
EXAMPLE_COMMON := $(addprefix $(BUILD)/examples/common/,$(notdir $(EXAMPLE_PLATFORM:.c=.o)))
EXAMPLE_COMPILE = $(CC) -std=gnu99 -c $(FLAGS) -pthread $(SHARED) $(EXAMPLE_DEFINES) -MMD -MP

all: $(foreach example,$(EXAMPLES),$(BUILD)/examples/$(example)/$(example))

$(BUILD)/examples/common/%.o: $(HERE)/%.c $(BUILD)/examples/flags
	$(EXAMPLE_COMPILE) -o $@ $<
$(BUILD)/examples/common/%.o: $(REPO)/platforms/posix/%.c $(BUILD)/examples/flags
	$(EXAMPLE_COMPILE) -o $@ $<
$(BUILD)/examples/common/%.o: $(REPO)/platforms/desktop/%.c $(BUILD)/examples/flags
	$(EXAMPLE_COMPILE) -o $@ $<
$(BUILD)/examples/shared/%.o: $(ROOT)/apps/shared/%.c $(BUILD)/examples/flags
	@mkdir -p $(@D)
	$(EXAMPLE_COMPILE) -o $@ $<

$(BUILD)/examples/flags: FORCE
	@mkdir -p $(@D)/common
	@echo '$(CC) $(FLAGS) $(SHARED) $(EXAMPLE_DEFINES) $(ROOT)' | cmp -s - $@ || echo '$(CC) $(FLAGS) $(SHARED) $(EXAMPLE_DEFINES) $(ROOT)' > $@

# The rules of example $(1).
define example
$(BUILD)/examples/$(1)/$(1): $(patsubst $(ROOT)/apps/$(1)/%.c,$(BUILD)/examples/$(1)/%.o,$(wildcard $(ROOT)/apps/$(1)/*.c)) \
    $(patsubst $(ROOT)/apps/shared/%.c,$(BUILD)/examples/shared/%.o,$(call SHARED_SOURCES,$(1))) $(EXAMPLE_COMMON)
	$$(CC) $$(FLAGS) -pthread -o $$@ $$^ -lm

$(BUILD)/examples/$(1)/%.o: $(ROOT)/apps/$(1)/%.c $(BUILD)/examples/flags
	@mkdir -p $$(@D)
	$$(EXAMPLE_COMPILE) -I$(ROOT)/apps/$(1) -o $$@ $$<

-include $(wildcard $(BUILD)/examples/$(1)/*.d)
endef
$(foreach name,$(EXAMPLES),$(eval $(call example,$(name))))
ifneq ($(EXAMPLES),)
-include $(wildcard $(BUILD)/examples/common/*.d $(BUILD)/examples/shared/*.d)
endif

.PHONY: all FORCE
FORCE:

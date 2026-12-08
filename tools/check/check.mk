# Builds the check driver (check.cpp) in several configurations at once, each into
# $(BUILD)/<configuration>/check, compiling only what changed: common.sh's check_build runs it,
# with every variable below set.
#
#   REPO            the repository (the driver, Nuklear's demo, the posix platform)
#   ROOT            where lib/ and apps/ come from: REPO, or another revision's
#   BUILD           the output directory, a folder per configuration
#   CC, CXX, FLAGS  the compilers and the flags both compile and link with
#   SHARED          the include paths and warnings (platforms/desktop/build_flags.txt)
#   CONFIGURATIONS  the configurations' names, and DEFINES_<name> each one's defines
#
# An object depends on the headers it includes (-MMD) and on its configuration's flags: a
# file holding them, rewritten only when they change. GNU Make 3.81 (macOS's) and later.

HERE := $(REPO)/tools/check
# The demo's scenes and what they need, without the app around them (app.c): check.cpp is the app.
SOURCES := $(filter-out $(ROOT)/apps/demo/app.c,$(wildcard $(ROOT)/apps/demo/*.c)) \
    $(ROOT)/lib/nuklear/nuklear_backbuffer.c \
    $(REPO)/external/Nuklear-4.13.4/demo/demo.c $(HERE)/platform_host.c $(REPO)/platforms/posix/platform_posix.c \
    $(REPO)/platforms/desktop/platform_files.c
OBJECTS := $(notdir $(SOURCES:.c=.o)) check.o
# The scenes' headers, ahead of the shared include paths, as the desktops' builds put an app's.
# Not added to SHARED, which the command line sets and so overrides.
APP := -I$(ROOT)/apps/demo
vpath %.c $(sort $(dir $(SOURCES)))
vpath %.cpp $(HERE)

all: $(foreach configuration,$(CONFIGURATIONS),$(BUILD)/$(configuration)/check)

# The rules of configuration $(1).
define configuration
$(BUILD)/$(1)/check: $(addprefix $(BUILD)/$(1)/,$(OBJECTS))
	$$(CXX) $$(FLAGS) -pthread -o $$@ $$^

$(BUILD)/$(1)/%.o: %.c $(BUILD)/$(1)/flags
	$$(CC) -std=gnu99 -c $$(FLAGS) -pthread $(APP) $$(SHARED) $$(DEFINES_$(1)) -MMD -MP -o $$@ $$<

$(BUILD)/$(1)/check.o: check.cpp $(BUILD)/$(1)/flags
	$$(CXX) -std=c++20 -c $$(FLAGS) -pthread $(APP) $$(SHARED) $$(DEFINES_$(1)) -MMD -MP -o $$@ $$<

$(BUILD)/$(1)/flags: FORCE
	@mkdir -p $$(@D)
	@echo '$$(CC) $$(CXX) $$(FLAGS) $$(SHARED) $$(DEFINES_$(1)) $$(ROOT)' | cmp -s - $$@ || echo '$$(CC) $$(CXX) $$(FLAGS) $$(SHARED) $$(DEFINES_$(1)) $$(ROOT)' > $$@

-include $(wildcard $(BUILD)/$(1)/*.d)
endef
$(foreach name,$(CONFIGURATIONS),$(eval $(call configuration,$(name))))

.PHONY: all FORCE
FORCE:

BUILD_DIR ?= build
PSX_BUILD_DIR ?= $(BUILD_DIR)/psx
PSX_TOOLCHAIN ?= $(CURDIR)/psx
JOBS ?= $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

.PHONY: all psx clean distclean

all: $(BUILD_DIR)/Makefile
	@$(MAKE) -C $(BUILD_DIR) -j$(JOBS)

$(BUILD_DIR)/Makefile:
	@cmake -B $(BUILD_DIR)

psx:
	@./psx/setup-toolchain.sh \
		--sdk "$(PSYQ_SDK)" \
		--output "$(PSX_TOOLCHAIN)"
	cmake -S . -B "$(PSX_BUILD_DIR)" -DPSX=ON \
		"-DPSX_TOOLCHAIN=$(PSX_TOOLCHAIN)" \
		$(if $(PSX_SOURCE_ISO),"-DPSX_SOURCE_ISO=$(PSX_SOURCE_ISO)")
	@$(MAKE) -C "$(PSX_BUILD_DIR)" psx -j$(JOBS)

clean:
	@if [ -f "$(BUILD_DIR)/Makefile" ]; then \
		$(MAKE) -C "$(BUILD_DIR)" clean; \
	fi
	@if [ -f "$(PSX_BUILD_DIR)/Makefile" ]; then \
		$(MAKE) -C "$(PSX_BUILD_DIR)" clean; \
	fi
	@rm -f c1 c1.exe c1.elf c1.iso c1.ps-exe

distclean:
	@rm -rf $(BUILD_DIR) c1 c1.exe *.dll c1.elf c1.iso c1.ps-exe

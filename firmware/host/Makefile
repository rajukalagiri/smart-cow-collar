# Host tests for the v4.5 collar firmware (native gcc, no target toolchain).
# Builds the portable C sources (features, tree, guard, payload, dw12,
# i2c_bb, classifier) with the host compiler and runs them against the
# sim data / a mock DW12. The Phyplus-target sources (hal_phy6252.c,
# app_main.c) are NOT built here — they need the Keil SDK; see
# docs/BUILD.md. They ARE syntax-checked (see the `syntax-check`
# target) against minimal stub SDK headers in host/stubs/sdk/.
#
# LOCO_PY: python for check_loco.py (needs scikit-learn). System python3
# has no sklearn — point it at a venv (see README.md), e.g.:
#   make run LOCO_PY=~/workspace/.loco-venv/bin/python
# Recipes use pipefail so a failing test behind `tee` still fails `make`.
SHELL := /bin/bash
.SHELLFLAGS := -o pipefail -c
LOCO_PY ?= python3
CC      ?= gcc
CFLAGS  ?= -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter
SRC     := ../src
STUBS   := stubs
INCLUDES := -I$(SRC)
# Stub SDK headers (same declarations as the real SDK, host-only).
STUBSDK := -I$(STUBS)/sdk

all: test_features test_classifier test_guard test_guard_safer test_payload test_dw12 test_hal test_flash_store test_shift test_start_delay test_factory_cal test_rotation test_app_main test_app_main_safer

test_features: test_features.c $(SRC)/features.c $(SRC)/tree.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test_classifier: test_classifier.c $(SRC)/features.c $(SRC)/tree.c $(SRC)/classifier.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test_guard: test_guard.c $(SRC)/guard.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

# Safer variant: same test, U6 supervisor path compiled in.
test_guard_safer: test_guard.c $(SRC)/guard.c
	$(CC) $(CFLAGS) -DCOLLAR_VARIANT_SAFER=1 $(INCLUDES) -o $@ $^ -lm

test_payload: test_payload.c $(SRC)/payload.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test_dw12: test_dw12.c $(SRC)/dw12.c $(SRC)/i2c_bb.c $(SRC)/hal_gpio_fast.c $(STUBS)/hal_stub.c
	$(CC) $(CFLAGS) $(INCLUDES) $(STUBSDK) -I$(STUBS) -o $@ $^ -lm

test_hal: test_hal.c $(SRC)/hal_gpio_fast.c $(STUBS)/hal_stub.c
	$(CC) $(CFLAGS) $(INCLUDES) $(STUBSDK) -I$(STUBS) -o $@ $^ -lm

test_flash_store: test_flash_store.c $(SRC)/flash_store.c $(STUBS)/hal_stub.c
	$(CC) $(CFLAGS) $(INCLUDES) $(STUBSDK) -I$(STUBS) -o $@ $^ -lm

test_shift: test_shift.c $(SRC)/dw12.c $(SRC)/i2c_bb.c $(SRC)/hal_gpio_fast.c $(SRC)/features.c $(SRC)/tree.c $(SRC)/classifier.c $(STUBS)/hal_stub.c
	$(CC) $(CFLAGS) $(INCLUDES) $(STUBSDK) -I$(STUBS) -o $@ $^ -lm

test_start_delay: test_start_delay.c $(SRC)/start_delay.c
	$(CC) $(CFLAGS) $(INCLUDES) $(STUBSDK) -I$(STUBS) -o $@ $^ -lm

test_factory_cal: test_factory_cal.c $(SRC)/factory_cal.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

test_rotation: test_rotation.c $(SRC)/features.c $(SRC)/tree.c
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $^ -lm

# App end to end (fix round v4.4-fw-3): the real app_main.c against
# stubbed target HAL (stubs/app_stub.c) + the GPIO/SNV mock.
# Cheapest and Safer builds (P34 IRQ only exists in Safer).
# retain_seq.c (fix round v4.5-fw-1, A4) is part of the app build.
test_app_main: test_app_main.c $(SRC)/app_main.c $(SRC)/guard.c $(SRC)/classifier.c $(SRC)/features.c $(SRC)/tree.c $(SRC)/payload.c $(SRC)/flash_store.c $(SRC)/start_delay.c $(SRC)/factory_cal.c $(SRC)/dw12.c $(SRC)/i2c_bb.c $(SRC)/hal_gpio_fast.c $(SRC)/retain_seq.c $(STUBS)/hal_stub.c $(STUBS)/app_stub.c
	$(CC) $(CFLAGS) $(INCLUDES) $(STUBSDK) -I$(STUBS) -o $@ $^ -lm

test_app_main_safer: test_app_main.c $(SRC)/app_main.c $(SRC)/guard.c $(SRC)/classifier.c $(SRC)/features.c $(SRC)/tree.c $(SRC)/payload.c $(SRC)/flash_store.c $(SRC)/start_delay.c $(SRC)/factory_cal.c $(SRC)/dw12.c $(SRC)/i2c_bb.c $(SRC)/hal_gpio_fast.c $(SRC)/retain_seq.c $(STUBS)/hal_stub.c $(STUBS)/app_stub.c
	$(CC) $(CFLAGS) -DCOLLAR_VARIANT_SAFER=1 $(INCLUDES) $(STUBSDK) -I$(STUBS) -o $@ $^ -lm

# Syntax-check the target-only sources against the stub SDK headers.
# This parses (does not link) hal_phy6252.c + app_main.c exactly as the
# Keil project would see them, minus the real SDK. A pass here does NOT
# mean the Keil build passes — see docs/BUILD.md.
syntax-check:
	$(CC) -fsyntax-only -std=gnu11 -Wall -Wextra -Wno-unused-parameter \
		$(INCLUDES) $(STUBSDK) \
		$(SRC)/hal_phy6252.c $(SRC)/app_main.c \
		$(SRC)/hal_gpio_fast.c \
		$(SRC)/i2c_bb.c $(SRC)/dw12.c $(SRC)/guard.c $(SRC)/payload.c \
		$(SRC)/classifier.c $(SRC)/flash_store.c $(SRC)/start_delay.c \
		$(SRC)/factory_cal.c $(SRC)/retain_seq.c

run: all syntax-check
	./test_features data | tee test_features.log
	$(LOCO_PY) check_loco.py data/c_features.csv | tee check_loco.log
	./test_classifier data | tee test_classifier.log
	./test_guard | tee test_guard.log
	./test_guard_safer | tee test_guard_safer.log
	./test_payload | tee test_payload.log
	./test_dw12 | tee test_dw12.log
	./test_hal | tee test_hal.log
	./test_flash_store | tee test_flash_store.log
	./test_shift data | tee test_shift.log
	./test_start_delay | tee test_start_delay.log
	./test_factory_cal | tee test_factory_cal.log
	./test_rotation | tee test_rotation.log
	./test_app_main | tee test_app_main.log
	./test_app_main_safer | tee test_app_main_safer.log

clean:
	rm -f test_features test_classifier test_guard test_guard_safer test_payload test_dw12 test_hal test_flash_store test_shift test_start_delay test_factory_cal test_rotation test_app_main test_app_main_safer *.log

.PHONY: all run clean syntax-check

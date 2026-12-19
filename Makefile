# Makefile - hệ thống mô phỏng chăm sóc vườn cây tự động
#
#   make             build device_sim, controller (nếu đã có main.c)
#   make test        build và chạy mọi test trong tests/unit và tests/integration
#   make coverage    báo cáo coverage tổng; thêm HTML nếu có gcovr
#   make coverage-unit kiểm tra coverage riêng unit test > 90%
#   make loadtest    build và chạy tests/load/loadtest.c
#   make clean       xóa thư mục build/
#   make help        in trợ giúp
#
# Thêm một module mới chỉ cần tạo file .c trong src/common, src/device hoặc src/controller
# và file test tests/unit/test_<tên>.c. Makefile tự nhận, không cần sửa.

CC      ?= gcc
COV     ?= 0
COV_MIN ?= 0

# _POSIX_C_SOURCE cho poll/getaddrinfo/..., _DEFAULT_SOURCE cho các hàm BSD (vd: usleep)
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE \
           -Wall -Wextra -Wpedantic -Wshadow -Iinclude -Itests -MMD -MP
LDFLAGS :=
LDLIBS  := -lm -pthread

ifeq ($(COV),1)
BUILD   := build/cov
CFLAGS  += -O0 -g --coverage
LDFLAGS += --coverage
else
BUILD   := build
CFLAGS  += -O2 -g
endif

COMMON_SRC := $(wildcard src/common/*.c)
DEVICE_SRC := $(filter-out src/device/main.c,$(wildcard src/device/*.c))
CTRL_SRC   := $(filter-out src/controller/main.c,$(wildcard src/controller/*.c))
LIB_SRC    := $(COMMON_SRC) $(DEVICE_SRC) $(CTRL_SRC)
LIB_OBJ    := $(LIB_SRC:%.c=$(BUILD)/%.o)

UNIT_SRC   := $(wildcard tests/unit/test_*.c)
UNIT_BIN   := $(UNIT_SRC:%.c=$(BUILD)/%)
INTEG_SRC  := $(wildcard tests/integration/test_*.c)
INTEG_BIN  := $(INTEG_SRC:%.c=$(BUILD)/%)

PROGS :=
ifneq ($(wildcard src/device/main.c),)
PROGS += $(BUILD)/device_sim
endif
ifneq ($(wildcard src/controller/main.c),)
PROGS += $(BUILD)/controller
endif

.PHONY: all test unit coverage coverage-unit loadtest clean clean-cov help

all: $(PROGS)

$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/device_sim: src/device/main.c $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

$(BUILD)/controller: src/controller/main.c $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

# Mỗi file tests/{unit,integration}/test_*.c thành một chương trình test độc lập
$(BUILD)/tests/unit/test_server_dispatch: private WRAP := poll recv recvfrom sendto net_tcp_listen net_set_nonblock net_udp_bind net_bound_port net_tcp_accept net_close net_send_all simclock_real_ms device_tick device_poll_timeout device_handle_line device_log
$(BUILD)/tests/unit/test_sensor_transport: private WRAP := poll send net_recv_timeout net_tcp_connect net_set_nonblock net_close
$(BUILD)/tests/unit/test_%: tests/unit/test_%.c $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(foreach sym,$(WRAP),-Wl$(comma)--wrap=$(sym)) $(LDLIBS)

comma := ,

$(BUILD)/tests/integration/test_%: tests/integration/test_%.c $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

test: $(PROGS) $(UNIT_BIN) $(INTEG_BIN)
	@fail=0; \
	for t in $(UNIT_BIN) $(INTEG_BIN); do \
	    echo "== $$t"; \
	    ./$$t || fail=1; \
	done; \
	if [ $$fail -ne 0 ]; then echo "CÓ TEST HỎNG"; exit 1; fi; \
	echo "TẤT CẢ TEST ĐẠT"

unit: $(PROGS) $(UNIT_BIN)
	@set -e; for t in $(UNIT_BIN); do echo "== $$t"; ./$$t; done

coverage:
	$(MAKE) COV=1 clean-cov
	$(MAKE) COV=1 test
	@mkdir -p build/coverage
	@status=0; python3 tests/report_coverage.py build/cov --at-least $(COV_MIN) \
	    > build/coverage/lines.txt || status=$$?; cat build/coverage/lines.txt; exit $$status
	@if command -v gcovr >/dev/null 2>&1; then \
	    gcovr -r . --object-directory build/cov --filter 'src/' \
	        --html-details build/coverage/index.html && \
	    echo "Báo cáo HTML: build/coverage/index.html"; \
	fi

coverage-unit:
	@if [ -d build/cov-unit ]; then find build/cov-unit -name '*.gcda' -delete; fi
	$(MAKE) COV=1 BUILD=build/cov-unit unit
	python3 tests/report_coverage.py build/cov-unit --above 90

clean-cov:
	rm -rf build/cov build/coverage

loadtest: $(PROGS)
	@if [ -f tests/load/loadtest.c ]; then \
	    mkdir -p build/tests/load; \
	    $(CC) $(CFLAGS) -pthread tests/load/loadtest.c $(LIB_SRC) -o build/tests/load/loadtest $(LDLIBS) && \
	    ./build/tests/load/loadtest; \
	else \
	    echo "Chưa có tests/load/loadtest.c"; \
	fi

clean:
	rm -rf build

help:
	@sed -n '2,9p' Makefile

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

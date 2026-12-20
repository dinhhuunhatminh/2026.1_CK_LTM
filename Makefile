# Makefile - hệ thống mô phỏng chăm sóc vườn cây tự động
#
#   make             build device_sim và controller
#   make test        chạy unit test và integration test trong src/tests/
#   make coverage    báo cáo coverage tổng; thêm HTML nếu có gcovr
#   make coverage-unit kiểm tra coverage riêng unit test > 90%
#   make loadtest    build và chạy src/tests/load/loadtest.c
#   make clean       xóa thư mục build/
#   make help        in trợ giúp
#
# Mã chương trình nằm ở src/*.c, test nằm ở src/tests/.

CC      ?= gcc
COV     ?= 0
COV_MIN ?= 0

# _POSIX_C_SOURCE cho poll/getaddrinfo/..., _DEFAULT_SOURCE cho các hàm BSD (vd: usleep)
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE \
           -Wall -Wextra -Wpedantic -Wshadow -Iinclude -Isrc/tests -MMD -MP
LDFLAGS :=
LDLIBS  := -lm -pthread -lsqlite3

ifeq ($(COV),1)
BUILD   := build/cov
CFLAGS  += -O0 -g --coverage
LDFLAGS += --coverage
else
BUILD   := build
CFLAGS  += -O2 -g
endif

ENTRY_SRC  := src/device_main.c src/controller_main.c
LIB_SRC    := $(filter-out $(ENTRY_SRC),$(wildcard src/*.c))
LIB_OBJ    := $(LIB_SRC:%.c=$(BUILD)/%.o)
ENTRY_OBJ  := $(ENTRY_SRC:%.c=$(BUILD)/%.o)

UNIT_SRC   := $(wildcard src/tests/unit/test_*.c)
UNIT_BIN   := $(UNIT_SRC:src/%.c=$(BUILD)/%)
INTEG_SRC  := $(wildcard src/tests/integration/test_*.c)
INTEG_BIN  := $(INTEG_SRC:src/%.c=$(BUILD)/%)
LOAD_SRC   := src/tests/load/loadtest.c
TEST_OBJ   := $(patsubst %.c,$(BUILD)/%.o,$(UNIT_SRC) $(INTEG_SRC) $(LOAD_SRC))
PROGS      := $(BUILD)/device_sim $(BUILD)/controller
comma      := ,

.PHONY: all test unit coverage coverage-unit loadtest clean clean-cov help

all: $(PROGS)

$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/device_sim: $(BUILD)/src/device_main.o $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

$(BUILD)/controller: $(BUILD)/src/controller_main.o $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

# Mỗi file test được liên kết thành một chương trình độc lập.
$(BUILD)/tests/unit/test_server_dispatch: private WRAP := poll __poll_chk recv recvfrom sendto net_tcp_listen net_set_nonblock net_udp_bind net_bound_port net_tcp_accept net_close net_send_all simclock_real_ms device_tick device_poll_timeout device_handle_line device_log
$(BUILD)/tests/unit/test_sensor_transport: private WRAP := poll send net_recv_timeout net_tcp_connect net_set_nonblock net_close
$(BUILD)/tests/unit/test_%: $(BUILD)/src/tests/unit/test_%.o $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(foreach sym,$(WRAP),-Wl$(comma)--wrap=$(sym)) $(LDLIBS)

$(BUILD)/tests/integration/test_%: $(BUILD)/src/tests/integration/test_%.o $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

.SECONDARY: $(TEST_OBJ)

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
	@status=0; python3 src/tests/report_coverage.py build/cov --at-least $(COV_MIN) \
	    > build/coverage/lines.txt || status=$$?; cat build/coverage/lines.txt; exit $$status
	@if command -v gcovr >/dev/null 2>&1; then \
	    gcovr -r . --object-directory build/cov --filter 'src/' --exclude 'src/tests/' \
	        --html-details build/coverage/index.html && \
	    echo "Báo cáo HTML: build/coverage/index.html"; \
	fi

coverage-unit:
	@if [ -d build/cov-unit ]; then find build/cov-unit -name '*.gcda' -delete; fi
	$(MAKE) COV=1 BUILD=build/cov-unit unit
	python3 src/tests/report_coverage.py build/cov-unit --above 90

clean-cov:
	rm -rf build/cov build/coverage

$(BUILD)/tests/load/loadtest: $(BUILD)/src/tests/load/loadtest.o $(LIB_OBJ)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

loadtest: $(BUILD)/tests/load/loadtest
	./$<

clean:
	rm -rf build

help:
	@sed -n '2,9p' Makefile

-include $(LIB_OBJ:.o=.d) $(ENTRY_OBJ:.o=.d) $(TEST_OBJ:.o=.d)

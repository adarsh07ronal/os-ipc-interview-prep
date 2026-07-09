CC      = cc
CFLAGS  = -Wall -Wextra -O2 -pthread
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Linux)
  LDLIBS = -lpthread -lrt
else
  LDLIBS = -lpthread
endif

DIRS = 01_ipc_audio_microkernel 02_semaphores 03_mutual_exclusion \
       04_deadlock 05_multiprocess_comm 06_multithreading

SRCS := $(wildcard $(addsuffix /*.c,$(DIRS)))
BINS := $(SRCS:.c=)

.PHONY: all clean run-all list

all: $(BINS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

list:
	@echo $(BINS)

# Runs every demo in sequence. Some (deadlock_demo) intentionally take a
# couple of seconds because they demonstrate a timeout-based deadlock
# detector -- that's expected, not a hang.
run-all: all
	@for b in $(BINS); do \
		echo ""; echo "=== $$b ==="; \
		./$$b || echo "[$$b exited non-zero]"; \
	done

clean:
	rm -f $(BINS)
	rm -f /tmp/os_ipc_demo_fifo /tmp/os_ipc_demo.sock

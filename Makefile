CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=gnu11
LDFLAGS ?=

SRCDIR = src
SRCS = $(SRCDIR)/main.c $(SRCDIR)/util.c $(SRCDIR)/cgroup.c $(SRCDIR)/shim.c $(SRCDIR)/sandbox.c
OBJS = $(SRCS:.c=.o)

all: bin/calboxc

bin/calboxc: $(OBJS)
	mkdir -p bin
	@if $(CC) $(CFLAGS) -static -o $@ $(OBJS) $(LDFLAGS) 2>/dev/null; then \
		echo "built static calboxc"; \
	else \
		$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS); \
		echo "built dynamic calboxc"; \
	fi

$(SRCDIR)/%.o: $(SRCDIR)/%.c $(SRCDIR)/calbox.h
	$(CC) $(CFLAGS) -I$(SRCDIR) -c $< -o $@

clean:
	rm -f $(SRCDIR)/*.o
	rm -rf bin

check: all
	@echo "build ok"

test: all
	./scripts/unit_test.sh

release: all
	sha256sum bin/calboxc > bin/calboxc.sha256
	@echo "release: bin/calboxc + sha256"

.PHONY: all clean check

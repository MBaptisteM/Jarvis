CC ?= cc
INC_DIRS := $(shell find lib -type d)
# -g -fsanitize=address for debugging
CFLAGS = -Wall -Wextra -O2 -D_GNU_SOURCE $(addprefix -I,$(INC_DIRS)) -include interrupt.h
LDLIBS = -lm -pthread

MAIN_SRC = src/main.c
MAIN_BIN = bin/jarvis

LIB_SRCS = $(shell find lib -type f -name '*.c')
LIB_OBJS = $(LIB_SRCS:.c=.o)
LIB_HEADERS = $(shell find lib -type f -name '*.h')

CMD_SRCS = $(wildcard commands_src/*.c)
CMD_BINS = $(patsubst commands_src/%.c,commands/%,$(CMD_SRCS))
# Commands written in shell, copied next to the compiled ones
CMD_SCRIPTS = commands/uninstall


all: $(MAIN_BIN) $(CMD_BINS) $(CMD_SCRIPTS)


$(MAIN_BIN): $(MAIN_SRC) $(LIB_OBJS)
	mkdir -p bin
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

%.o: %.c $(LIB_HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@


commands/%: commands_src/%.c $(LIB_OBJS)
	mkdir -p commands
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(CMD_SCRIPTS): commands/%: scripts/%
	mkdir -p commands
	cp $< $@
	chmod +x $@


clean:
	rm -f $(MAIN_BIN) $(CMD_BINS) $(CMD_SCRIPTS)
	find lib -name '*.o' -delete

# Testsuite, ex : make test T="push clone:menu" (see test/README.md)
test:
	bash test/run.sh $(T)

.PHONY: all clean test

# Testy logiki rdzenia na PC (bez ESP-IDF): make -C test
CORE := ../main/core
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -I$(CORE) -I../main
CORE_SRCS := $(CORE)/format.c $(CORE)/sesja.c $(CORE)/budzenie.c $(CORE)/diody.c $(CORE)/konfig.c
SILNIK_SRCS := $(CORE)/bity.c $(CORE)/uds.c $(CORE)/silnik.c ../main/slownik_zoe.c
HDRS := $(wildcard $(CORE)/*.h)

all: test_core test_silnik test_tryb test_txstat test_io

test_core: test_core.c $(CORE_SRCS) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_core.c $(CORE_SRCS)
	./$@

test_silnik: test_silnik.c $(SILNIK_SRCS) $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_silnik.c $(SILNIK_SRCS) -lm
	./$@

test_tryb: test_tryb.c $(CORE)/tryb.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ test_tryb.c $(CORE)/tryb.c
	./$@

test_txstat: test_txstat.c $(CORE)/txstat.h
	$(CC) $(CFLAGS) -o $@ test_txstat.c
	./$@

odtworz: odtworz.c $(SILNIK_SRCS) $(CORE)/format.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ odtworz.c $(SILNIK_SRCS) $(CORE)/format.c -lm

clean:
	rm -f test_core test_silnik test_tryb test_txstat odtworz

.PHONY: all clean

test_io:
	CC="$(CC)" CFLAGS="$(CFLAGS)" python3 test_io.py

.PHONY: test_io

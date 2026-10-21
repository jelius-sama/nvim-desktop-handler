# Copyright (C) 2026 Jelius Basumatary <personal@jelius.dev>
# SPDX-License-Identifier: GPL-3.0-or-later

GOC := go
CC := gcc
CFLAGS := -O2 -Wall -Wextra
LDFLAGS := -Lbin/artifacts -lmkdir

bin/nvim-desktop-handler: bin/artifacts/nvim-desktop-handler.o bin/artifacts/libini.o bin/artifacts/liburiencode.o bin/artifacts/libmkdir.a
	@mkdir -p bin
	$(CC) $(CFLAGS) -o bin/nvim-desktop-handler bin/artifacts/libini.o bin/artifacts/liburiencode.o bin/artifacts/nvim-desktop-handler.o $(LDFLAGS)

bin/artifacts/nvim-desktop-handler.o: handler.c
	@mkdir -p bin/artifacts
	$(CC) -c -o bin/artifacts/nvim-desktop-handler.o handler.c

bin/artifacts/libini.o: lib/inih/ini.h lib/inih/ini.c
	@mkdir -p bin/artifacts
	$(CC) -c -o bin/artifacts/libini.o lib/inih/ini.c

bin/artifacts/liburiencode.o: lib/uri_encode/uri_encode.h lib/uri_encode/uri_encode.c
	@mkdir -p bin/artifacts
	$(CC) -c -o bin/artifacts/liburiencode.o lib/uri_encode/uri_encode.c

bin/artifacts/libmkdir.a: lib/mkdir/mkdir.go lib/mkdir/mkdir.h
	@mkdir -p bin/artifacts
	$(GOC) build -buildmode=c-archive -o bin/artifacts/libmkdir.a lib/mkdir/mkdir.go

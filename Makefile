bin/nvim-desktop-handler: bin/artifacts/nvim-desktop-handler.o bin/artifacts/libini.o bin/artifacts/liburiencode.o
	@mkdir -p bin
	$(CC) -O2 -Wall -Wextra $(CFLAGS) $(LDFLAGS) -o bin/nvim-desktop-handler bin/artifacts/libini.o bin/artifacts/liburiencode.o bin/artifacts/nvim-desktop-handler.o

bin/artifacts/nvim-desktop-handler.o: handler.c
	@mkdir -p bin/artifacts
	$(CC) -c -o bin/artifacts/nvim-desktop-handler.o handler.c

bin/artifacts/libini.o: lib/inih/ini.h lib/inih/ini.c
	@mkdir -p bin/artifacts
	$(CC) -c -o bin/artifacts/libini.o lib/inih/ini.c

bin/artifacts/liburiencode.o: lib/uri_encode/uri_encode.h lib/uri_encode/uri_encode.c
	@mkdir -p bin/artifacts
	$(CC) -c -o bin/artifacts/liburiencode.o lib/uri_encode/uri_encode.c

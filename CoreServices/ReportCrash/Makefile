# SPDX-License-Identifier: MPL-2.0
# CoreServices/ReportCrash/Makefile

CC ?= clang
CFLAGS ?= -O2 -Wall -Wextra
DESTDIR ?=

all: ReportCrash

ReportCrash: ReportCrash.c
	$(CC) $(CFLAGS) -o $@ ReportCrash.c -lSystem

install: ReportCrash
	install -d "$(DESTDIR)/System/Library/CoreServices"
	install -d "$(DESTDIR)/System/Library/LaunchDaemons"
	install -d "$(DESTDIR)/Library/Logs/DiagnosticReports"
	install -m 0755 ReportCrash "$(DESTDIR)/System/Library/CoreServices/ReportCrash"
	install -m 0644 com.apple.ReportCrash.plist "$(DESTDIR)/System/Library/LaunchDaemons/com.apple.ReportCrash.plist"

clean:
	rm -f ReportCrash

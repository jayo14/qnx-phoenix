QCC ?= qcc
QCC_FLAGS ?= -Vgcc_ntox86_64

CFLAGS = -Wall -O2 -I$(SRCDIR)
LDFLAGS =

SRCDIR = src
BINDIR = bin

TARGETS = $(BINDIR)/critical_brake $(BINDIR)/phoenix_cockpit $(BINDIR)/chaos_injector $(BINDIR)/ham_launcher

.PHONY: all clean run-host

all: $(TARGETS)

$(BINDIR):
	mkdir -p $(BINDIR)

$(BINDIR)/critical_brake: $(SRCDIR)/critical_brake.c $(SRCDIR)/phoenix_types.h | $(BINDIR)
	$(QCC) $(QCC_FLAGS) $(CFLAGS) -o $@ $(SRCDIR)/critical_brake.c $(LDFLAGS)

$(BINDIR)/phoenix_cockpit: $(SRCDIR)/phoenix_cockpit.c $(SRCDIR)/phoenix_types.h | $(BINDIR)
	$(QCC) $(QCC_FLAGS) $(CFLAGS) -o $@ $(SRCDIR)/phoenix_cockpit.c $(LDFLAGS)

$(BINDIR)/chaos_injector: $(SRCDIR)/chaos_injector.c $(SRCDIR)/phoenix_types.h | $(BINDIR)
	$(QCC) $(QCC_FLAGS) $(CFLAGS) -o $@ $(SRCDIR)/chaos_injector.c $(LDFLAGS)

$(BINDIR)/ham_launcher: $(SRCDIR)/ham_launcher.c $(SRCDIR)/phoenix_types.h | $(BINDIR)
	$(QCC) $(QCC_FLAGS) $(CFLAGS) -o $@ $(SRCDIR)/ham_launcher.c -lha $(LDFLAGS)

run-host:
	@echo "Building for host (gcc) to validate syntax..."
	gcc -Wall -O2 -I$(SRCDIR) -o /tmp/critical_brake $(SRCDIR)/critical_brake.c
	gcc -Wall -O2 -I$(SRCDIR) -o /tmp/phoenix_cockpit $(SRCDIR)/phoenix_cockpit.c
	gcc -Wall -O2 -I$(SRCDIR) -o /tmp/chaos_injector $(SRCDIR)/chaos_injector.c
	@echo "Host build complete (syntax check only)."

clean:
	rm -rf $(BINDIR)

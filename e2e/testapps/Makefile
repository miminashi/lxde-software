BUILDDIR ?= build
CFLAGS += -g -O0 -Wall $(shell pkg-config --cflags gtk+-3.0)
LDLIBS += $(shell pkg-config --libs gtk+-3.0)

all: $(BUILDDIR)/e2e-testapp

$(BUILDDIR)/e2e-testapp: e2e-testapp.c
	mkdir -p $(BUILDDIR)
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -rf $(BUILDDIR)

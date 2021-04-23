MACHINE = $(shell $(CC) -dumpmachine)

ifeq ($(NTPD_BACKEND),y)
BACKEND_SRC= ntpd
CFLAGS += -DNTPD_BACKEND
else
BACKEND_SRC= chrony
CFLAGS += -DCHRONY_BACKEND
endif


SRCDIR = $(realpath ../../src)
OBJDIR = $(realpath ../../output/$(MACHINE)/coverage)
INCDIR = $(realpath ../../include ../../include_priv ../include ../../include_priv/$(BACKEND_SRC))

HEADERS = $(wildcard $(INCDIR)/*.h)
SOURCES = $(wildcard $(SRCDIR)/*.c)

BACKEND_SRCDIR = $(SRCDIR)/$(BACKEND_SRC)
BACKEND_SOURCES = $(wildcard $(BACKEND_SRCDIR)/*.c)
BACKEND_OBJECTS = $(addprefix $(OBJDIR)/$(BACKEND_SRC)/,$(notdir $(BACKEND_SOURCES:.c=.o)))


CFLAGS += -Werror -Wall -Wextra -Wno-attributes\
          --std=gnu99 -g3 -Wmissing-declarations \
		  $(addprefix -I ,$(INCDIR)) -I$(OBJDIR)/.. \
		  -fkeep-inline-functions -fkeep-static-functions \
		   -Wno-format-nonliteral \
		  $(shell pkg-config --cflags cmocka) -pthread
LDFLAGS += -fkeep-inline-functions -fkeep-static-functions \
		   $(shell pkg-config --libs cmocka) -lamxc -lamxp -lamxd -lamxo -ldl -lpthread

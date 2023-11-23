MACHINE = $(shell $(CC) -dumpmachine)

SRCDIR = $(realpath ../../src)
OBJDIR = $(realpath ../../../output/$(MACHINE)/coverage)
INCDIR = $(realpath ../../include_priv)
MOCK_SRCDIR = $(realpath ../common/)

HEADERS = $(wildcard $(INCDIR)/*.h)
SOURCES = $(wildcard $(SRCDIR)/*.c)
SOURCES += $(wildcard $(MOCK_SRCDIR)/*.c)

CFLAGS += -Werror -Wall -Wextra -Wno-attributes\
          --std=gnu99 -g3 -Wmissing-declarations \
		  $(addprefix -I ,$(INCDIR)) -I$(OBJDIR)/.. \
		  -fkeep-inline-functions -fkeep-static-functions \
		   -Wno-format-nonliteral \
		  $(shell pkg-config --cflags cmocka sahtrace) -pthread \
		  -DUNIT_TEST

LDFLAGS += -fkeep-inline-functions -fkeep-static-functions \
		   $(shell pkg-config --libs cmocka) \
		   -lamxc -lamxp -lamxd -lamxo -lamxb -lamxut -lamxm \
		   -lsahtrace -ldl -lpthread -lm

WRAP_FUNC=-Wl,--wrap=

MOCK_WRAP= fopen \
		   recv \
		   send \
		   remove \
		   amxp_subproc_new \
		   amxp_subproc_start_wait \
		   amxp_subproc_get_exitstatus \
		   amxp_subproc_delete

LDFLAGS += -g $(addprefix $(WRAP_FUNC),$(MOCK_WRAP))


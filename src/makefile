include ../makefile.inc

# build destination directories
OUTPUTDIR = ../output/$(MACHINE)
OBJDIR = $(OUTPUTDIR)

# TARGETS
TARGET_SO = $(OBJDIR)/$(COMPONENT).so

# directories
# source directories
SRCDIR = .
INCDIR_PRIV = ../include_priv
INCDIRS = $(INCDIR_PRIV) $(if $(STAGINGDIR), $(STAGINGDIR)/include) $(if $(STAGINGDIR), $(STAGINGDIR)/usr/include)
STAGING_LIBDIR = $(if $(STAGINGDIR), -L$(STAGINGDIR)/lib) $(if $(STAGINGDIR), -L$(STAGINGDIR)/usr/lib)

ifeq ($(NTPD_BACKEND),y)
BACKEND_SRC= ntpd
CFLAGS += -DNTPD_BACKEND
else
BACKEND_SRC= chrony
CFLAGS += -DCHRONY_BACKEND
endif

BACKEND_SRCDIR = $(SRCDIR)/$(BACKEND_SRC)
CONFIG_SRCDIR = $(SRCDIR)/configuration

SOURCES = $(wildcard $(SRCDIR)/*.c)
CONFIG_SOURCES =  $(wildcard $(CONFIG_SRCDIR)/*.c)
BACKEND_SOURCES = $(wildcard $(BACKEND_SRCDIR)/*.c)

OBJECTS = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES:.c=.o)))
CONFIG_OBJECTS = $(addprefix $(OBJDIR)/configuration/,$(notdir $(CONFIG_SOURCES:.c=.o)))
BACKEND_OBJECTS = $(addprefix $(OBJDIR)/$(BACKEND_SRC)/,$(notdir $(BACKEND_SOURCES:.c=.o)))


# compilation and linking flags
CFLAGS += -Werror -Wall -Wextra \
          -Wformat=2 -Wshadow \
          -Wwrite-strings -Wredundant-decls \
		  -Wpedantic -Wmissing-declarations -Wno-attributes \
		  -Wno-format-nonliteral \
		  -fPIC -g3 $(addprefix -I ,$(INCDIRS))

ifeq ($(CC_NAME),g++)
    CFLAGS += -std=c++2a
else
	CFLAGS += -Wstrict-prototypes -Wold-style-definition -Wnested-externs -std=c11
endif

LDFLAGS += -shared -fPIC $(STAGING_LIBDIR) \
           -lamxc -lamxp -lamxd -lamxo -lsahtrace -pthread

CFLAGS += -DSAHTRACES_ENABLED -DSAHTRACES_LEVEL=500
# targets
all: $(TARGET_SO)

$(TARGET_SO): $(OBJECTS) $(CONFIG_OBJECTS) $(BACKEND_OBJECTS)
	$(CC) -Wl,-soname,$(COMPONENT).so -o $@ $(OBJECTS) $(CONFIG_OBJECTS) $(BACKEND_OBJECTS) $(LDFLAGS)

-include $(OBJECTS:.o=.d)
-include $(CONFIG_OBJECTS:.o=.d)
-include $(BACKEND_OBJECTS:.o=.d)

$(OBJDIR)/%.o: $(SRCDIR)/%.c | $(OBJDIR)/
	$(CC) $(CFLAGS) -c -o $@ $<
	@$(CC) $(CFLAGS) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $(<)

$(OBJDIR)/$(BACKEND_SRC)/%.o: $(BACKEND_SRC)/%.c | $(OBJDIR)/$(BACKEND_SRC)/
	$(CC) $(CFLAGS) -c -o $@ $<
	@$(CC) $(CFLAGS) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $(<)

$(OBJDIR)/configuration/%.o: configuration/%.c | $(OBJDIR)/configuration/
	$(CC) $(CFLAGS) -c -o $@ $<
	@$(CC) $(CFLAGS) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $(<)

$(OBJDIR)/:
	$(MKDIR) -p $@

$(OBJDIR)/$(BACKEND_SRC)/:
	$(MKDIR) -p $@

$(OBJDIR)/configuration/:
	$(MKDIR) -p $@

clean:
	rm -rf ../output/ ../$(COMPONENT)-*.* ../$(COMPONENT)_*.*

.PHONY: all clean

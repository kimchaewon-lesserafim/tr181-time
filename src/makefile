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
CLIENT_SRCDIR = $(SRCDIR)/client
SERVER_SRCDIR = $(SRCDIR)/server
INTERFACE_SRCDIR = $(SRCDIR)/interface

SOURCES = $(wildcard $(SRCDIR)/*.c)
CONFIG_SOURCES =  $(wildcard $(CONFIG_SRCDIR)/*.c)
CLIENT_SOURCES =  $(wildcard $(CLIENT_SRCDIR)/*.c)
SERVER_SOURCES =  $(wildcard $(SERVER_SRCDIR)/*.c)
INTERFACE_SOURCES =  $(wildcard $(INTERFACE_SRCDIR)/*.c)
BACKEND_SOURCES = $(wildcard $(BACKEND_SRCDIR)/*.c)

OBJECTS = $(addprefix $(OBJDIR)/,$(notdir $(SOURCES:.c=.o)))
CONFIG_OBJECTS = $(addprefix $(OBJDIR)/configuration/,$(notdir $(CONFIG_SOURCES:.c=.o)))
CLIENT_OBJECTS = $(addprefix $(OBJDIR)/client/,$(notdir $(CLIENT_SOURCES:.c=.o)))
SERVER_OBJECTS = $(addprefix $(OBJDIR)/server/,$(notdir $(SERVER_SOURCES:.c=.o)))
INTERFACE_OBJECTS = $(addprefix $(OBJDIR)/interface/,$(notdir $(INTERFACE_SOURCES:.c=.o)))
BACKEND_OBJECTS = $(addprefix $(OBJDIR)/$(BACKEND_SRC)/,$(notdir $(BACKEND_SOURCES:.c=.o)))


# compilation and linking flags
CFLAGS += -Werror -Wall -Wextra \
          -Wformat=2 -Wshadow \
          -Wwrite-strings -Wredundant-decls \
		  -Wmissing-declarations -Wno-attributes \
		  -Wno-format-nonliteral \
		  -fPIC -g3 $(addprefix -I ,$(INCDIRS))

ifeq ($(CC_NAME),g++)
    CFLAGS += -std=c++2a
else
	CFLAGS += -Wstrict-prototypes -Wold-style-definition -Wnested-externs -std=c11
endif

LDFLAGS += -shared -fPIC $(STAGING_LIBDIR) \
           -lamxc -lamxp -lamxd -lamxo -lsahtrace -pthread -lnetmodel

CFLAGS += -DSAHTRACES_ENABLED -DSAHTRACES_LEVEL=500
# targets
all: $(TARGET_SO)

$(TARGET_SO): $(OBJECTS) $(CONFIG_OBJECTS) $(CLIENT_OBJECTS) $(SERVER_OBJECTS) $(BACKEND_OBJECTS) $(INTERFACE_OBJECTS)
	$(CC) -Wl,-soname,$(COMPONENT).so -o $@ $(OBJECTS) $(CONFIG_OBJECTS) $(CLIENT_OBJECTS) $(SERVER_OBJECTS) $(BACKEND_OBJECTS) $(INTERFACE_OBJECTS) $(LDFLAGS)

-include $(OBJECTS:.o=.d)
-include $(CONFIG_OBJECTS:.o=.d)
-include $(CLIENT_OBJECTS:.o=.d)
-include $(SERVER_OBJECTS:.o=.d)
-include $(INTERFACE_OBJECTS:.o=.d)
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

$(OBJDIR)/client/%.o: client/%.c | $(OBJDIR)/client/
	$(CC) $(CFLAGS) -c -o $@ $<
	@$(CC) $(CFLAGS) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $(<)

$(OBJDIR)/server/%.o: server/%.c | $(OBJDIR)/server/
	$(CC) $(CFLAGS) -c -o $@ $<
	@$(CC) $(CFLAGS) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $(<)

$(OBJDIR)/interface/%.o: interface/%.c | $(OBJDIR)/interface/
	$(CC) $(CFLAGS) -c -o $@ $<
	@$(CC) $(CFLAGS) -MM -MP -MT '$(@) $(@:.o=.d)' -MF $(@:.o=.d) $(<)

$(OBJDIR)/:
	$(MKDIR) -p $@

$(OBJDIR)/$(BACKEND_SRC)/:
	$(MKDIR) -p $@

$(OBJDIR)/configuration/:
	$(MKDIR) -p $@

$(OBJDIR)/client/:
	$(MKDIR) -p $@

$(OBJDIR)/server/:
	$(MKDIR) -p $@

$(OBJDIR)/interface/:
	$(MKDIR) -p $@

clean:
	rm -rf ../output/ ../$(COMPONENT)-*.* ../$(COMPONENT)_*.*

.PHONY: all clean


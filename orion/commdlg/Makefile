CC ?= gcc
CFLAGS ?= -Wall -Wextra -std=c11
OBJDIR ?= .
ARCHIVE ?= libcommdlg.a
OBJS = $(addprefix $(OBJDIR)/,dialog.o filepicker.o msgbox.o splash.o project_gallery.o)

all: $(ARCHIVE)

$(ARCHIVE): $(OBJS)
	$(AR) rcs $@ $^

$(OBJS): $(wildcard ../*.h ../user/*.h ../kernel/*.h ../commctl/*.h *.h)

$(OBJDIR)/%.o: %.c | $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJDIR):
	mkdir -p $@

clean:
	rm -f $(OBJS) $(ARCHIVE)

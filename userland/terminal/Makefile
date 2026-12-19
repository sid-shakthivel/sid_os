include ../sidos.mk

TARGET := terminal

SRCS := $(wildcard *.c)
OBJS := $(SRCS:.c=.o)

CFLAGS := $(SIDOS_CFLAGS) -std=gnu17 -Wall -Wextra

.PHONY: all install clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(SIDOS_LINK) -o $@ $(OBJS) $(SIDOS_LIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

install: $(TARGET)
	mkdir -p $(SIDOS_MODULES)
	$(STRIP) -o $(SIDOS_MODULES)/$(TARGET) $(TARGET)

clean:
	rm -f $(OBJS) $(TARGET)

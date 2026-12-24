# Compiler and Linker
ARCH= aarch64-none-elf
CC = $(ARCH)-gcc
LD = $(ARCH)-ld
OBJCOPY = $(ARCH)-objcopy

# Compiler and Linker Flags
CFLAGS = -g -O2 -nostdlib -ffreestanding -Wall -Wextra -mcpu=cortex-a72 -mgeneral-regs-only -I. -I../shared -I../user
LDFLAGS = -T $(shell ls *.ld)

C_SRC = $(shell find . -name '*.c')
ASM_SRC = $(shell find . -name '*.S')
CPP_SRC = $(shell find . -name '*.cpp')
OBJ = $(C_SRC:.c=.o) $(CPP_SRC:.cpp=.o) $(ASM_SRC:.S=.o)

# Output File
TARGET = kernel.img
ELF = kernel.elf

# Build Rules
all: $(TARGET)

# boot.o is pulled in by linker.ld, so it must exist but not be in the link command
$(TARGET): boot.o $(OBJ)
	$(LD) $(LDFLAGS) -o ../$(ELF) $(OBJ) ../shared/libshared.a # ../user/libuser.a
	$(OBJCOPY) -O binary ../$(ELF) ../$(TARGET)

%.o: %.s
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.S
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.c
	$(CC) -std=gnu17 $(CFLAGS) -c $< -o $@

%.o: %.cpp
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f boot.o $(OBJ) ../$(ELF) ../$(TARGET) $(TARGET)
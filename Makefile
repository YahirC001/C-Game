RAYLIB_PATH := C:/raylib/raylib
CC := C:/raylib/w64devkit/bin/gcc.exe
CFLAGS := -s -static -O3 -std=c99 -Wall -Wshadow -Wunused-parameter -I$(RAYLIB_PATH)/src -DPLATFORM_DESKTOP
LDFLAGS := -L$(RAYLIB_PATH)/src -lraylib -lopengl32 -lgdi32 -lwinmm -lshcore -mwindows

TARGET := ClaireAndAlex.exe

all: $(TARGET)

$(TARGET): src/main.c
	$(CC) -o $(TARGET) src/main.c $(RAYLIB_PATH)/src/raylib.rc.data $(CFLAGS) $(LDFLAGS)

clean:
	del /Q $(TARGET) 2>nul || exit 0
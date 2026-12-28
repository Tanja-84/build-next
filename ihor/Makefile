# Ихор: сборка прошивки, эмулятора и страницы.  make rom | lib | host | html | test
M68K    = m68k-linux-gnu-
CFLAGS  = -m68000 -mstrict-align -fno-store-merging -O2 -std=gnu11 -ffreestanding -fomit-frame-pointer -fno-pic -fno-pie -fno-stack-protector \
          -fno-asynchronous-unwind-tables -fexec-charset=CP1251 -finput-charset=UTF-8 -fno-strict-aliasing -fshort-enums \
          -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-misleading-indentation -Wno-type-limits -ffunction-sections -fdata-sections $(DBG)
DBG    ?= -DDEBUG
SRC     = $(wildcard rom/*.c)
OBJ     = $(patsubst rom/%.c,build/obj/%.o,$(SRC)) build/obj/boot.o build/obj/bfs.o build/obj/assets.o
GENS    = $(patsubst tools/gen_%.py,build/res/%.res,$(wildcard tools/gen_*.py))

.PHONY: all rom lib assets clean
all: rom lib
rom: build/ihor.bin
lib: build/libmd.so
assets: build/assets.bin

build/obj:
	@mkdir -p build/obj build/res
build/res/z80.res: rom/z80drv.asm tools/pack.py | build/obj
	pasmo --bin rom/z80drv.asm build/z80drv.bin build/z80drv.sym
	cd tools && python3 -c "from mdart import *; save_res('z80', {'Z80DRV': open(os.path.join(BUILD,'z80drv.bin'),'rb').read()})"
build/res/%.res: tools/gen_%.py tools/mdart.py | build/obj
	cd tools && python3 gen_$*.py
build/res/font.res: tools/font_glyphs.txt
build/res/fx.res: build/res/units.res build/res/buildings.res art/icons.cpp
build/res/fly.res: build/res/fx.res build/res/scenes.res
build/res/units.res: art/units.cpp art/figures.h art/kiln.h
build/res/uports.res: build/res/units.res
build/res/portraits.res: art/portraits.cpp art/kiln.h tools/quant.py
build/res/buildings.res: art/buildings.cpp art/figures.h art/kiln.h
build/res/terrain.res: art/terrain.cpp art/kiln.h
build/res/scenes.res: art/scenes.cpp art/scene.h art/squant.cpp art/units.cpp art/buildings.cpp art/portraits.cpp art/figures.h art/kiln.h
build/res/sound.res: tools/music.py tools/songs.py tools/instruments.py tools/pcm.py rom/snd.h
build/res/maps.res: tools/maplib.py build/res/terrain.res
build/assets.bin build/assets.h: $(GENS) build/res/z80.res tools/pack.py
	cd tools && python3 pack.py
build/obj/%.o: rom/%.c $(wildcard rom/*.h) build/assets.h | build/obj
	@echo "  cc $<"
	@$(M68K)gcc $(CFLAGS) -Ibuild -c $< -o $@
build/obj/boot.o: rom/boot.s | build/obj
	@$(M68K)as -m68000 --register-prefix-optional $< -o $@
build/obj/bfs.o: rom/bfs.s | build/obj
	@$(M68K)as -m68000 --register-prefix-optional $< -o $@
build/obj/assets.o: rom/assets.s build/assets.bin | build/obj
	@$(M68K)as -m68000 $< -o $@
build/ihor.elf: $(OBJ) rom/link.ld
	@$(M68K)ld -T rom/link.ld --orphan-handling=error --gc-sections --no-warn-execstack -o $@ $(OBJ) -Map build/link.txt
build/ihor.bin: build/ihor.elf tools/mkrom.py
	@python3 tools/mkrom.py $< $@
build/libmd.so: emu/md.c emu/md.h $(wildcard emu/*.inc) | build/obj
	gcc -std=gnu11 -O3 -fPIC -shared -DMD_NATIVE -DMD_PROFILE -Wall -Wextra -Wno-misleading-indentation emu/md.c -o $@
clean:
	rm -rf build

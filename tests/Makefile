CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
         -I../src -DFIXTURE_DIR='"fixtures"' -DSNAPSHOT_DIR='"snapshots"'
SRCS = test_main.c check.c test_xbe.c test_xpr.c test_xdvdfs.c test_split.c \
       test_fatx_name.c test_progress.c test_config.c test_path.c test_title_image.c test_tray.c test_chunk.c test_batch.c test_layout.c \
       ../src/xbe.c ../src/xpr.c ../src/xdvdfs.c ../src/split.c \
       ../src/fatx_name.c ../src/progress.c ../src/config.c ../src/path.c ../src/tray.c ../src/chunk.c ../src/batch.c ../src/layout.c

EXTRACT_XISO ?= ../../nxdk/tools/extract-xiso/build/extract-xiso

run: test_runner out/hello_icon.xbe out/disc.img
	./test_runner
	rm -rf out/rebuilt_files
	$(EXTRACT_XISO) -q -x out/rebuilt.iso -d out/rebuilt_files
	diff -r out/disc_files out/rebuilt_files

out/disc.img: fixtures/make_disc.py
	mkdir -p out
	rm -rf out/disc_files
	python3 -I fixtures/make_disc.py $@ out/disc_files

out/hello_icon.xbe: fixtures/hello.xbe ../assets/title_image.xpr ../tools/add_title_image.py ../tools/set_title_id.py
	mkdir -p out
	cp fixtures/hello.xbe $@
	python3 -I ../tools/add_title_image.py $@ ../assets/title_image.xpr
	python3 -I ../tools/set_title_id.py $@ 0x44580001
	cp $@ out/again.xbe
	python3 -I ../tools/add_title_image.py out/again.xbe ../assets/title_image.xpr
	cmp $@ out/again.xbe

test_runner: $(SRCS) $(wildcard ../src/*.h) check.h
	$(CC) $(CFLAGS) -o $@ $(SRCS)

clean:
	rm -rf test_runner out

.PHONY: run clean

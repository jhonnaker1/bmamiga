#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#
# Amiberry's libretro core is built as a static library first, by
# Amiberry's own libretro/Makefile, under build/amiberry (it takes a few
# minutes the first time).
#

ROOT := $(abspath ../..)
AMIBERRY := $(ROOT)/third_party/amiberry
OUT := $(abspath build)

CC ?= cc
CXX ?= c++

# Amiberry's time and sleeps are BMAmiga's (src/port/clock.c), and its
# threads (src/port/circle/threads.c, the Pi's cooperative ones, tested
# here too).
BMA_THREADS := $(foreach f,create join detach self mutex_init mutex_destroy mutex_lock \
                 mutex_trylock mutex_unlock cond_init cond_destroy cond_signal \
                 cond_broadcast cond_wait cond_timedwait,-Dpthread_$(f)=bma_pthread_$(f)) \
               -Dsched_yield=bma_sched_yield
BMA_FLAGS := -Dclock_gettime=bma_clock_gettime -Dclock_gettime_nsec_np=bma_clock_gettime_nsec_np \
             -Dnanosleep=bma_nanosleep -Dusleep=bma_usleep $(BMA_THREADS) -DBMAMIGA_BMNET=3 \
             -DMAX_INPUT_DEVICES=8

CFLAGS = -O2 -g -std=gnu11 -I $(ROOT)/src/port -I $(AMIBERRY)/libretro \
         -I $(AMIBERRY)/libretro/libretro-common/include -I $(AMIBERRY)/src \
         -DBMAMIGA_HOST_LIBC

AMIBERRY_LIB := $(OUT)/amiberry/libamiberry.a
PORT_OBJS := $(addprefix $(OUT)/port/,platform.o keys.o osd.o menu.o clock.o bmnet.o \
               media.o profiles.o webjob.o screen_capture.o) $(OUT)/port/threads.o
# The updater (src/update/), with the card's files in the test's folder.
UPDATE_OBJS := $(addprefix $(OUT)/update/,update_boot.o update_view.o update_host.o \
                 update_apply.o update_plan.o update_manifest.o update_zip.o \
                 update_hash.o sd_fs_posix.o sd_fs_file.o)
OBJS := $(PORT_OBJS) $(UPDATE_OBJS) $(OUT)/host_sim.o $(OUT)/live.o

all: $(OUT)/bmamiga_sim

$(OUT)/bmamiga_sim: $(OBJS) $(AMIBERRY_LIB)
	$(CXX) -o $@ $(OBJS) $(AMIBERRY_LIB) -lz -liconv -lpthread -lm \
	    -framework CoreFoundation -framework DiskArbitration -framework IOKit

# The core is built again from scratch when BMA_FLAGS change (its objects
# don't depend on the flags).
$(OUT)/amiberry/flags: FORCE
	@mkdir -p $(dir $@)
	@if [ "$$(cat $@ 2>/dev/null)" != "$(BMA_FLAGS)" ]; then \
	    rm -rf $(OUT)/amiberry; mkdir -p $(OUT)/amiberry; echo "$(BMA_FLAGS)" > $@; fi

# bridge.cpp is built with the core's flags; SLiRP's and bsdsocket's socket
# calls go to bmnet (src/port/bmnet.h).
$(AMIBERRY_LIB): $(OUT)/amiberry/flags FORCE
	@$(MAKE) -s -C $(AMIBERRY)/libretro STATIC_LINKING=1 OBJDIR=$(OUT)/amiberry TARGET=$@ \
	    NLOHMANN_JSON_INCLUDE=$(ROOT)/third_party/nlohmann-json \
	    EXTRA_SOURCES=$(ROOT)/src/port/bridge.cpp \
	    CPPFLAGS="$(BMA_FLAGS)" NET_CFLAGS="-include $(ROOT)/src/port/bmnet.h" $@

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(ROOT)/src/port/bmamiga.h $(ROOT)/src/port/osd.h \
                 $(ROOT)/src/port/bmnet.h $(ROOT)/src/host.h \
                 $(ROOT)/src/port/media.h $(ROOT)/src/port/profiles.h \
                 $(ROOT)/src/port/screen_capture.h $(ROOT)/src/port/webjob.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -Wno-unused-parameter -c -o $@ $<

UPDATE_HEADERS := $(wildcard $(ROOT)/src/update/*.h) $(ROOT)/src/sdcard/sd_fs.h \
                  $(ROOT)/src/host.h $(ROOT)/src/port/bmamiga.h
$(OUT)/update/%.o: $(ROOT)/src/update/%.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

$(OUT)/update/sd_fs_posix.o: $(ROOT)/tools/sdcard/sd_fs_posix.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

$(OUT)/update/sd_fs_file.o: $(ROOT)/src/sdcard/sd_fs_file.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

$(OUT)/port/threads.o: $(ROOT)/src/port/circle/threads.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(BMA_THREADS) -I $(AMIBERRY)/libretro/libco -Wall -Wextra -c -o $@ $<

$(OUT)/host_sim.o: host_sim.c live.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/live.o: live.c live.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -DLIVE_HTML=\"$(abspath live.html)\" -c -o $@ $<

# bmnet's own test (bmnet_test.c, from BMNeXT): bmnet.c with test versions
# of the kernel's TCP and UDP. No ROMs needed.
$(OUT)/bmnet_test: bmnet_test.c $(ROOT)/src/port/bmnet.c $(ROOT)/src/port/bmnet.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) -O2 -g -std=gnu11 -DBMAMIGA_HOST_LIBC -Wall -I $(ROOT)/src/port -o $@ bmnet_test.c $(ROOT)/src/port/bmnet.c -lpthread

# The threads' own test (threads_test.c), with bmnet's waits.
$(OUT)/threads_test: threads_test.c $(ROOT)/src/port/bmnet.c $(ROOT)/src/port/bmnet.h \
                     $(ROOT)/src/port/circle/threads.c $(ROOT)/src/port/clock.c $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) -O2 -g -std=gnu11 -DBMAMIGA_HOST_LIBC -Wall $(BMA_THREADS) -I $(ROOT)/src/port \
	    -I $(AMIBERRY)/libretro/libco -o $@ threads_test.c $(ROOT)/src/port/bmnet.c \
	    $(ROOT)/src/port/circle/threads.c $(ROOT)/src/port/clock.c $(AMIBERRY)/libretro/libco/libco.c

clean:
	rm -rf $(OUT)

.PHONY: all clean FORCE

# Chocolate Duke3D as an ESP-IDF component.
#
# The game and engine sources come from the chocolate/ submodule, unchanged.
# Upstream builds with automake; this file lists the sources that a Unix
# build compiles (the Makefile.am files), without the network code and
# without the two files that need SDL_mixer: port/dsl_tanmatsu.c and
# port/music_tanmatsu.cpp take their place. shim/ has the SDL 1.2 headers
# (from sdl12-compat) and port/ implements the part of SDL 1.2 that the
# engine uses on top of the badge.

set(C ${CMAKE_CURRENT_LIST_DIR}/chocolate)
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/generated)

if(NOT EXISTS ${C}/Engine/src/engine.c)
    message(FATAL_ERROR "Chocolate Duke3D is missing. Run: git submodule update --init")
endif()

# Build a patched copy of the upstream source file ${rel}. The other
# arguments are pairs of text to find and text to put in its place. If
# upstream changes and a text is not found, the configure step stops.
function(duke_patched_copy rel)
    file(READ ${C}/${rel} text)
    set(pairs ${ARGN})
    list(LENGTH pairs n)
    math(EXPR last "${n} - 1")
    foreach(i RANGE 0 ${last} 2)
        math(EXPR j "${i} + 1")
        list(GET pairs ${i} from)
        list(GET pairs ${j} to)
        string(FIND "${text}" "${from}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "${rel} changed upstream: \"${from}\" is gone. Check the patch in ${CMAKE_CURRENT_LIST_FILE}")
        endif()
        string(REPLACE "${from}" "${to}" text "${text}")
    endforeach()
    get_filename_component(name ${rel} NAME)
    file(WRITE ${GEN}/${name}.new "${text}")
    configure_file(${GEN}/${name}.new ${GEN}/${name} COPYONLY)
endfunction()

# The Build engine. cache.c, filesystem.c and tiles.c are patched copies,
# see below.
# dummy_multi.c and network.c (with USER_DUMMY_NETWORK,
# from unix_compat.h) are the single-player stand-ins for mmulti.c.
set(engine_srcs
    ${C}/Engine/src/display.c
    ${C}/Engine/src/draw.c
    ${C}/Engine/src/dummy_multi.c
    ${C}/Engine/src/engine.c
    ${C}/Engine/src/fixedPoint_math.c
    ${C}/Engine/src/network.c
    ${GEN}/cache.c
    ${GEN}/filesystem.c
    ${GEN}/tiles.c
)

# The game. control.c, player.c, menues.c, game.c, config.c, global.c and sounds.c are patched copies, see below.
set(game_srcs
    ${C}/Game/src/actors.c
    ${C}/Game/src/animlib.c
    ${C}/Game/src/console.c
    ${GEN}/control.c
    ${C}/Game/src/cvar_defs.c
    ${C}/Game/src/cvars.c
    ${C}/Game/src/gamedef.c
    ${C}/Game/src/keyboard.c
    ${GEN}/menues.c
    ${GEN}/player.c
    ${C}/Game/src/premap.c
    ${C}/Game/src/rts.c
    ${C}/Game/src/scriplib.c
    ${C}/Game/src/sector.c
    ${GEN}/game.c
    ${GEN}/config.c
    ${GEN}/global.c
    ${GEN}/sounds.c
)

# The Apogee Sound System's digital sound half ("MultiVoc"). multivoc.c and
# mvreverb.c are patched copies, see below. Upstream's library also has usrhooks.c, which
# its linker leaves out: the game has those functions itself (sounds.c).
set(audio_srcs
    ${C}/Game/src/audiolib/fx_man.c
    ${C}/Game/src/audiolib/ll_man.c
    ${C}/Game/src/audiolib/mv_mix.c
    ${C}/Game/src/audiolib/nodpmi.c
    ${C}/Game/src/audiolib/pitch.c
    ${C}/Game/src/audiolib/user.c
    ${GEN}/multivoc.c
    ${GEN}/mvreverb.c
)

# Port code that includes the engine's own headers, and is built like the
# engine.
set(port_engine_srcs
    port/dsl_tanmatsu.c
    port/duke_pad.c
    port/duke_engine_tanmatsu.c
)

set(port_srcs
    port/audio.c
    port/autorun.c
    port/cardtest.c
    port/crashlog.c
    port/display.c
    port/duke_tanmatsu.c
    port/music_tanmatsu.cpp
    port/padscript.c
    port/sdl12_audio.c
    port/sdl12_core.c
    port/sdl12_events.c
    port/sdl12_video.c
    port/sdlog.c
    port/tpk_audio_launcher.c
    port/usb_mouse.c
    port/usb_pad.c
)

# A text to find or to put in its place cannot have a semicolon in it: CMake
# would take it for two.

# game.c:
#  - findGRPToUse() reads dirent's d_namlen, which only the BSDs have;
#  - gameexit() prints why the game stops, for a console that the badge does
#    not have. The port shows the text on the panel (port/duke_tanmatsu.c);
#  - the screenshot key makes the file name in one buffer and opens the
#    file with another;
#  - Alt with F4 leaves the game at once. The right space bar is Alt;
#  - /g (an add-on's GRP file) copies the name into 16 bytes;
#  - /x (an add-on's CON file) only takes a file next to the GRP files.
#    Nuclear Winter has its CON file in its GRP file.
duke_patched_copy(Game/src/game.c
    "dukeGRP_Match(dirEntry->d_name,dirEntry->d_namlen)" "dukeGRP_Match(dirEntry->d_name,strlen(dirEntry->d_name))"
    "printf(\"\\n%s\\n\",t)" "duke_tanmatsu_exit_reason(t)"
    "SCREENSHOTPATH, tempbuf)" "SCREENSHOTPATH, text)"
    "(qe == 0 && KB_KeyPressed(sc_LeftAlt) && KB_KeyPressed(sc_F4))" "0"
    "char  fullpathgrpfile[16]" "char  fullpathgrpfile[512]"
    "memset(fullpathgrpfile, 0, 16)" "memset(fullpathgrpfile, 0, sizeof(fullpathgrpfile))"
    "if(SafeFileExists(confilename) == 0)" "if(0)")

# The video set-up menu says in the log what it holds (debug build): which
# line the cursor is on, which resolution is chosen, and whether Enter sets
# it. The patch is in the line that the menu runs every frame.
#
# A game that is saved with the gamepad gets the level's name, and Esc puts the
# old one back. The cursor of the line to type in is always at its end.
duke_patched_copy(Game/src/menues.c
    "ud.savegame[x][0] = 0" "ud.savegame[x][0] = 0, duke_pad_save_name(ud.savegame[x])"
    "inputloc = strlen(&ud.savegame[current_menu-2000][0])" "duke_pad_save_name(ud.savegame[current_menu-2000])"
    "x = strget((320>>1),184," "inputloc = strlen(ud.savegame[current_menu-360]), x = strget((320>>1),184,"
    "//        readsavenames()" "duke_pad_save_name_undo()"
    "onbar = (probey == 3 || probey == 4)"
    "onbar = duke_tanmatsu_video_menu(lastkeysetup, current_resolution, (probey == 3 || probey == 4))")

# The gamepad (port/duke_pad.c). Its buttons set the joystick's action bits,
# which the game only looks at when its settings say that there is a joystick.
# Its sticks are added to what the keys do, before the game limits that.
duke_patched_copy(Game/src/control.c
    "if((ControllerType == controltype_keyboardandjoystick) ||" "if(1 ||")
duke_patched_copy(Game/src/player.c
    "if(vel < -MAXVEL)" "if(duke_pad_move(keymove, &vel, &svel, &angvel, &horiz), vel < -MAXVEL)")

# The cache says why it gives up, and then stops with an empty message.
duke_patched_copy(Engine/src/cache.c
    "Error(EXIT_FAILURE, \"\")" "Error(EXIT_FAILURE, \"Cache: %s\", errormessage)")

# The GRP file (port/duke_engine_tanmatsu.c):
#  - the game tells its versions apart by the checksum of the whole file,
#    which upstream reads from end to end at start-up. A file with the size
#    of an original GRP file is not read;
#  - the file of the 20th Anniversary World Tour counts as the Atomic
#    Edition's;
#  - reads go through an aligned window on the file. The window seeks by
#    itself: upstream's seek before each read would get one sector from the
#    card for nothing;
#  - a file that is read for its checksum is read into an aligned buffer,
#    and a read error ends the loop;
#  - where upstream prints a message, waits for a key and calls exit(), the
#    game stops with a message on the panel.
duke_patched_copy(Engine/src/filesystem.c
    "while((j=read(archive->fileDescriptor, crcBuffer, sizeof(crcBuffer))))" "while(!duke_tanmatsu_known_grp(archive->fileDescriptor, &archive->crc32) && (j=read(archive->fileDescriptor, crcBuffer, sizeof(crcBuffer))) > 0)"
    "crcBuffer[ 1 << 20]" "crcBuffer[ 1 << 20] __attribute__((aligned(128)))"
    "lseek(archive->fileDescriptor,\n" "(void)(archive->fileDescriptor,\n"
    "exit(0)" "Error(EXIT_FAILURE, \"A game data file could not be read.\\n\")"
    "groupefil_crc32[grpSet.num] = archive->crc32" "groupefil_crc32[grpSet.num] = archive->crc32 = duke_tanmatsu_grp_crc(archive->crc32)"
    "leng = read(archive->fileDescriptor,buffer,leng)" "leng = duke_tanmatsu_grp_read(archive->fileDescriptor, archive->fileOffsets[openFile->fd] + openFile->cursor, buffer, leng)")

# The game starts in 640x480 when it has no settings yet. 320x200 is the
# mode it was made for, and the fastest. It also starts with mouse buttons
# that do nothing: port/duke_engine_tanmatsu.c gives them the usual tasks.
# And it waits 0.75 s at every start, to let the user read a message.
duke_patched_copy(Game/src/config.c
    "MixRate = 44100" "MixRate = 22050"
    "int32 ScreenWidth = 640" "int32 ScreenWidth = 320"
    "int32 ScreenHeight = 480" "int32 ScreenHeight = 200"
    "while (clock()<i)" "while (0)"
    "CONFIG_SetupMouse(scripthandle)"
    "CONFIG_SetupMouse(scripthandle), duke_tanmatsu_mouse_defaults(), duke_tanmatsu_mode_default()")

# Error() prints why the game stops, for a console that the badge does not
# have. The port shows the text on the panel (port/duke_tanmatsu.c).
duke_patched_copy(Game/src/global.c
    "vprintf(error, argptr)" "duke_tanmatsu_error(error, argptr)")

# The engine makes its cache, for pictures and sounds, as large as all the
# pictures in the GRP file together: 20 MB for the Atomic Edition, of the
# badge's 32 MB. The DOS game ran in 8 MB.
#
# setviewtotile() lets the engine draw into a picture: the picture of a
# saved game, and the view of the low detail mode and of a dying player.
# Each row of the view is a column of the picture, so a row is as long as
# the picture is high. Upstream steps by the width (BUILD steps by the
# height): the rows overlap, and the end of the picture stays as it was. In
# the picture of a saved game that is 38%, and on the badge that is noise.
duke_patched_copy(Engine/src/tiles.c
    "cachesize = max(artsize,1048576)" "cachesize = min(max(artsize,1048576), DUKE_CACHE_SIZE)"
    "exit(0)" "Error(EXIT_FAILURE, \"A picture file could not be read.\\n\")"
    "j += tileWidth" "j += tileHeight")

# (config.c, above) Upstream mixes at 44100 Hz whatever the settings say.
# Duke's sounds are 8 to 22 kHz: mix at 22050 Hz, which halves the work, and
# let port/sdl12_audio.c bring it to the codec's 44100 Hz.

# The mixer steps to the right channel by 8 bytes: the size of a double,
# written as a number. A double is a float here
# (port/duke_audio_prefix.h): without this, the right channel of a sound is
# mixed into the left.
duke_patched_copy(Game/src/audiolib/multivoc.c
    "MV_MixDestination += 8" "MV_MixDestination += sizeof(double)")

# The sound library tells the game that a sound is done from the sound task
# (TestCallBack() in sounds.c), and the game counts its playing sounds from
# the game task, both without a lock. Count under the audio lock, which the
# callback also has (port/dsl_tanmatsu.c).
duke_patched_copy(Game/src/sounds.c
    "SoundOwner[num][Sound[num].num].i = i" "SDL_LockAudio(), SoundOwner[num][Sound[num].num].i = i"
    "Sound[num].num++" "Sound[num].num++, SDL_UnlockAudio()"
    "else Sound[num].lock++" "else (SDL_LockAudio(), Sound[num].lock++, SDL_UnlockAudio())"
    "Sound[num].lock--" "(SDL_LockAudio(), Sound[num].lock--, SDL_UnlockAudio())")

# MV_FPReverb() returns with reverbMutex locked when there is no delay
# buffer.
duke_patched_copy(Game/src/audiolib/mvreverb.c
    "printf(\"Error! MV_FPReverb() delay==0\\n\")" "printf(\"Error! MV_FPReverb() delay==0\\n\"), SDL_mutexV(reverbMutex)")

idf_component_register(
    SRCS ${engine_srcs} ${game_srcs} ${audio_srcs} ${port_engine_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS shim ${C}/Engine/src ${C}/Game/src
    PRIV_REQUIRES adlmidi badge-bsp badge_hid bootloader_support esp_driver_i2s esp_lcd esp_driver_ppa esp_mm esp_timer nvs_flash
    LDFRAGMENTS linker.lf
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    PLATFORM_UNIX
    # The engine's cache for pictures and sounds, see the patch of tiles.c
    DUKE_CACHE_SIZE=12582912
)

# Options for upstream's sources:
#  - gnu17: the code defines its own true and false, and has K&R-style
#    declarations that C23 no longer takes;
#  - no warnings: upstream code is not ours to fix;
#  - -fpermissive: GCC 14 made old C sloppiness (implicit declarations,
#    int/pointer mixes) errors; upstream's desktop compilers still accept it;
#  - -fcommon: variables are defined in headers;
#  - -fsigned-char: upstream was only ever run on x86, where char is signed.
#    On RISC-V it is unsigned;
#  - -fwrapv-pointer and -fno-aggressive-loop-optimizations: the engine does
#    pointer arithmetic past the ends of its buffers and counts on it
#    wrapping (draw.c), as upstream's configure.ac says;
#  - port/duke_prefix.h makes int32_t an int and answers the game's
#    questions on the console.
set(engine_opts
    -std=gnu17
    -w
    -fpermissive
    -fcommon
    -fsigned-char
    -fno-strict-aliasing
    -fwrapv-pointer
    -fno-aggressive-loop-optimizations
    -include ${CMAKE_CURRENT_LIST_DIR}/port/duke_prefix.h
)
set_source_files_properties(${engine_srcs} ${game_srcs} ${audio_srcs} ${port_engine_srcs}
    PROPERTIES COMPILE_OPTIONS "${engine_opts}")

# Upstream builds premap.c without optimization: "Starting a new game will
# lead to a crash if premap.o was built with -O1/-O2/-O3" (Makefile.am).
# The cause was never found. It only loads levels.
set_property(SOURCE ${C}/Game/src/premap.c APPEND PROPERTY COMPILE_OPTIONS -O0)

# The mixer and the reverb calculate every sample in double precision. The
# P4's FPU is single precision, so that is all done in software, and it does
# not keep up. Single precision is more than the 16 bit output needs:
# port/duke_audio_prefix.h makes double a float for these files.
set_property(SOURCE ${audio_srcs} APPEND PROPERTY COMPILE_OPTIONS
    -include ${CMAKE_CURRENT_LIST_DIR}/port/duke_audio_prefix.h -fsingle-precision-constant)
# The patched copy finds its headers where the original is. Only for
# #include "...": that folder has an assert.h of its own.
set_property(SOURCE ${GEN}/multivoc.c ${GEN}/mvreverb.c APPEND PROPERTY COMPILE_OPTIONS
    -iquote ${C}/Game/src/audiolib)

# VBE_setPalette() converts the palette with double constants, for every
# frame while the screen has a tint.
set_property(SOURCE ${C}/Engine/src/display.c APPEND PROPERTY COMPILE_OPTIONS -fsingle-precision-constant)

target_compile_options(${COMPONENT_LIB} PRIVATE -O2)

# exit() goes back to the launcher, and relative paths are taken from the
# game folder on the SD card (port/duke_tanmatsu.c). The game's sound
# callback runs under the audio lock (port/dsl_tanmatsu.c).
foreach(sym exit fopen open opendir stat access unlink remove rename mkdir FX_SetCallBack)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${sym}")
endforeach()
# Keep a crash report for the next run (port/crashlog.c)
if(NOT DUKE_RELEASE)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
endif()

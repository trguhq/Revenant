# Revenant Risen
#
#   make            build web/revenant.wasm (needs clang with the wasm32 target and wasm-ld)
#   make test       build and run tools/rvtest: makes 25 islands and plays each to an ending,
#                   walks through every door, and runs an hour of island life on 10
#   make meshview   build tools/meshview, which draws models, props and people to a PNG
#   make serve      serve the repository on http://localhost:8000/web/
#
# The game is C++98 without the standard library, exceptions or RTTI, so the
# same sources build for WebAssembly here and with g++ 4.x for Sun XGL.

CORE = \
	common/src/rv_base.cpp \
	common/src/rv_data.cpp \
	common/src/rv_mesh.cpp \
	common/src/rv_terrain.cpp \
	common/src/rv_sky.cpp \
	common/src/rv_model.cpp \
	common/src/rv_draw.cpp \
	common/src/rv_ui.cpp \
	common/src/rv_props.cpp \
	common/src/rv_build.cpp \
	common/src/rv_world.cpp \
	common/src/rv_audio.cpp \
	common/src/rv_char.cpp \
	common/src/rv_animal.cpp common/src/rv_life.cpp \
	common/src/rv_text.cpp \
	common/src/rv_story.cpp \
	common/src/rv_game.cpp \
	common/src/rv_karma.cpp \
	common/src/rv_love.cpp \
	common/src/rv_visit.cpp \
	common/src/rv_save.cpp \
	common/src/rv_hud.cpp \
	common/src/rv_app.cpp

HEADERS = $(wildcard common/src/*.h)

WASM_CXX = clang++
WASM_FLAGS = --target=wasm32 -std=c++98 -O2 -ffreestanding -nostdlib -fno-exceptions -fno-rtti \
	-fno-threadsafe-statics -fno-math-errno -mbulk-memory -fvisibility=hidden \
	-Wall -Wextra -Wno-unused-parameter
WASM_EXPORTS = rv_boot rv_data_file rv_start rv_frame rv_key rv_char rv_mouse rv_button \
	rv_wheel rv_focus rv_audio rv_audio_buffer rv_import rv_scratch rv_dev_visit rv_dev_thing rv_dev_examine rv_dev_bkind rv_dev_stairs rv_dev_give rv_dev_near rv_dev_ghost rv_dev_seed rv_dev_die rv_dev_love rv_dev_arrive rv_dev_hour rv_dev_look
WASM_LDFLAGS = -Wl,--no-entry -Wl,--allow-undefined -Wl,-z,stack-size=4194304 -Wl,--strip-all \
	$(addprefix -Wl$(comma)--export=,$(WASM_EXPORTS))
comma = ,

HOST_CXX = g++
HOST_FLAGS = -std=c++98 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Wno-unused-parameter

all: web/revenant.wasm

web/revenant.wasm: $(CORE) $(HEADERS) web/wasm_glue.cpp Makefile
	$(WASM_CXX) $(WASM_FLAGS) $(CORE) web/wasm_glue.cpp $(WASM_LDFLAGS) -o $@

TEST_SRC = $(filter-out common/src/rv_hud.cpp common/src/rv_app.cpp,$(CORE))

tools/rvtest: $(TEST_SRC) $(HEADERS) tools/rvtest.cpp Makefile
	$(HOST_CXX) $(HOST_FLAGS) $(TEST_SRC) tools/rvtest.cpp -o $@

# the building viewer: draws each kind of building to a PNG sheet, counts
# its triangles by detail level and looks for gaps in its walls and roofs
tools/bldview: $(TEST_SRC) $(HEADERS) tools/bldview.cpp Makefile
	$(HOST_CXX) $(HOST_FLAGS) $(TEST_SRC) tools/bldview.cpp -o $@

# the mesh viewer takes the props and people when their sources exist
MV_SRC = common/src/rv_base.cpp common/src/rv_data.cpp common/src/rv_mesh.cpp common/src/rv_model.cpp \
	$(wildcard common/src/rv_props.cpp common/src/rv_char.cpp common/src/rv_animal.cpp)
MV_DEFS = $(if $(wildcard common/src/rv_props.cpp),-DWITH_PROPS) $(if $(wildcard common/src/rv_char.cpp),-DWITH_CHAR) $(if $(wildcard common/src/rv_animal.cpp),-DWITH_ANIMAL)

tools/meshview: $(MV_SRC) $(HEADERS) tools/meshview.cpp Makefile
	$(HOST_CXX) $(HOST_FLAGS) $(MV_DEFS) $(MV_SRC) tools/meshview.cpp -o $@

meshview: tools/meshview

# every roofed kind of building, for the gap check
BLD_KINDS = church chapel mausoleum mansion witch_hut cottage inn boathouse fisher_hut lighthouse \
	folly orangery hermitage ruined_church abbey castle windmill

test: tools/rvtest tools/bldview
	./tools/rvtest -n 25 -p
	./tools/rvtest -n 20 -d
	./tools/rvtest -n 10 -l
	./tools/bldview -d0 -rcornwall -s1 -g - $(BLD_KINDS)
	./tools/bldview -d2 -rnorway -s2 -g - $(BLD_KINDS)
	./tools/bldview -d4 -rmaine -s3 -g - $(BLD_KINDS)
	./tools/bldview -d4 -rbrittany -s4 -g - $(BLD_KINDS)

serve:
	python3 -m http.server 8000

clean:
	rm -f web/revenant.wasm tools/rvtest tools/bldview tools/meshview tools/audiotest
	rm -rf build

.PHONY: all test serve clean meshview

# the sound engine's test: renders every sfx, song and ambient to WAV files
# (in build/audio by default; give an outdir to put them elsewhere)
AUDIOTEST_SRC = common/src/rv_base.cpp common/src/rv_data.cpp common/src/rv_audio.cpp tools/audiotest.cpp

tools/audiotest: $(AUDIOTEST_SRC) $(HEADERS) Makefile
	$(HOST_CXX) $(HOST_FLAGS) $(AUDIOTEST_SRC) -o $@

audiotest: tools/audiotest
	./tools/audiotest common/data

.PHONY: audiotest

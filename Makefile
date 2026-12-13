# ---------- paths ----------
DSRC  := src
DINC  := include
DTEST := tests
DEXE  := bin

EXE       ?= filipbot
TEST_EXE  := testsuite
MAGIC_EXE := gen_magics
TEXEL_EXE := tune
BINPACK_SO:=libbinpack_load.so
BINPACK_SRC:=$(DSRC)/tools/load_binpack.cpp

LIBRARIES = libraries
# eigen

EIGEN_DIR := $(LIBRARIES)/Eigen
EIGEN_URL := https://gitlab.com/libeigen/eigen/-/archive/5.0.1/eigen-5.0.1.tar.gz

ARGPARSE_DIR := $(LIBRARIES)/ArgParse
ARGPARSE_URL := https://raw.githubusercontent.com/p-ranav/argparse/refs/heads/master/include/argparse/argparse.hpp

JSON_DIR := libraries/nlohmann
JSON_URL := https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp
# ---------- NLopt ----------
NLOPT_DIR     := $(LIBRARIES)/nlopt
NLOPT_SRC     := $(NLOPT_DIR)/src
NLOPT_BUILD   := $(NLOPT_DIR)/build
NLOPT_INSTALL := $(NLOPT_DIR)/install
NLOPT_STAMP   := $(NLOPT_INSTALL)/.installed

NLOPT_INCLUDE := $(NLOPT_INSTALL)/include
NLOPT_LIB_DIR := $(NLOPT_INSTALL)/lib

NLOPT_URL := https://github.com/stevengj/nlopt.git
# ---------- PaGMO ----------

PAGMO_DIR     := $(LIBRARIES)/pagmo
PAGMO_SRC     := $(PAGMO_DIR)/src
PAGMO_BUILD   := $(PAGMO_DIR)/build
PAGMO_INSTALL := $(PAGMO_DIR)/install
PAGMO_STAMP   := $(PAGMO_INSTALL)/.installed

PAGMO_INCLUDE := $(PAGMO_INSTALL)/include
PAGMO_LIB_DIR := $(PAGMO_INSTALL)/lib


PAGMO_URL := https://github.com/esa/pagmo2.git

PAGMO_LIBS := -L$(PAGMO_LIB_DIR) \
              -Wl,-rpath,$(abspath $(PAGMO_LIB_DIR)) \
              -L$(NLOPT_LIB_DIR) \
              -Wl,-rpath,$(abspath $(NLOPT_LIB_DIR)) \
              -lpagmo -lnlopt

# ---------- build type ----------
BUILD_TYPE ?= Dev
PGO_DIR  := build/pgo
PROFRAW  := $(PGO_DIR)/default.profraw
PROFDATA := $(PGO_DIR)/default.profdata

# Optional PGO flags (set automatically by the 'pgo' target, or manually via pgo=generate / pgo=use)
pgo ?= none
ifeq ($(pgo),generate)
  PGO_FLAGS := -fprofile-generate=$(PROFRAW)
else ifeq ($(pgo),use)
  PGO_FLAGS := -fprofile-use=$(PROFDATA)
else ifeq ($(pgo),none)
  PGO_FLAGS :=
else
  $(error Invalid pgo '$(pgo)'. Must be none, generate, or use)
endif

ifeq ($(BUILD_TYPE),Release)
  FLAGS := -Wall -std=c++23 -O3 -DNDEBUG -march=native -fopenmp $(PGO_FLAGS)
else ifeq ($(BUILD_TYPE),PGO)
  FLAGS := -Wall -std=c++23 -O3 -DNDEBUG -march=native -fopenmp -fprofile-generate=$(PROFRAW)
else ifeq ($(BUILD_TYPE),Dev)
  FLAGS := -DDEBUG -g -Wall -std=c++23 -O2 -march=native -fsanitize=address
else ifeq ($(BUILD_TYPE),Debug)
  FLAGS := -DDEBUG -g -Wall -std=c++23 -O0 -march=native -fsanitize=address,undefined,bounds -fsanitize-trap=undefined -D_GLIBCXX_ASSERTIONS -fno-omit-frame-pointer
else ifeq ($(BUILD_TYPE),Profile)
   FLAGS := -Wall -std=c++23 -O3 -DNDEBUG -march=native -g -fno-omit-frame-pointer -fno-optimize-sibling-calls
else
  $(error Invalid build type '$(BUILD_TYPE)'. Must be Release, pgo, Dev, Debug or Profile)
endif

# Binary name suffix: none for release/pgo, _<type> for everything else
ifeq ($(filter $(BUILD_TYPE),Release PGO),)
  SUFFIX := _$(BUILD_TYPE)
else
  SUFFIX :=
endif

# Separate object dir per build type, so switching type never mixes objects
ifeq ($(pgo),none)
  DOBJ := build/$(BUILD_TYPE)
else
  DOBJ := build/$(BUILD_TYPE)-$(pgo)
endif

# ---------- parallelism ----------
MAKEFLAGS += -j 2

# ---------- toolchain ----------
CXX      := clang++
PROFTOOL := $(shell \
    command -v llvm-profdata 2>/dev/null || \
    command -v llvm-profdata-$$($(CXX) -dumpversion | cut -d. -f1) 2>/dev/null || \
    ls -1 /usr/lib/llvm-*/bin/llvm-profdata /usr/bin/llvm-profdata-* /opt/homebrew/opt/llvm/bin/llvm-profdata 2>/dev/null | sort -V | tail -n1 \
)
INC_DIRS := $(shell find $(DINC) -type d)
CPPFLAGS := $(addprefix -I,$(INC_DIRS)) -MMD -MP -Ilibraries -I$(EIGEN_DIR)
CXXFLAGS := $(FLAGS)
LDFLAGS  := $(FLAGS)
LIBS     := -pthread
TEST_LIBS     := -lgtest -lgtest_main

# date
BUILD_DATE := $(shell date +%y%b%d | tr '[:upper:]' '[:lower:]')
CPPFLAGS   += -DBUILD_DATE=$(BUILD_DATE)
#desc
ifdef DESC
CPPFLAGS += -DBOT_DESC=$(DESC)
TARGET   := $(BUILD_DATE)_chiral_ebt_$(DESC)
else
TARGET   := $(BUILD_DATE)_chiral_ebt
endif
# Track build metadata changes without breaking 'make clean'
BUILD_META_FILE := $(DOBJ)/.build_meta
CURRENT_META    := $(BUILD_DATE)_$(DESC)

ifneq ($(file < $(BUILD_META_FILE)),$(CURRENT_META))
  $(shell mkdir -p $(DOBJ) && printf '%s' '$(CURRENT_META)' > $(BUILD_META_FILE))
endif

$(DOBJ)/src/interface/uci_interface.o: $(BUILD_META_FILE)

# ---------- source discovery ----------
MAIN_SRC  := $(DSRC)/main.cpp
MAGIC_SRC := $(DSRC)/tools/gen_magic_nums.cpp
TEXEL_SRC := $(shell find $(DSRC)/texel -name '*.cpp' 2>/dev/null)

ALL_SRC   := $(shell find $(DSRC) -name '*.cpp')
CORE_SRC  := $(filter-out $(MAIN_SRC) $(MAGIC_SRC) $(TEXEL_SRC) $(BINPACK_SRC),$(ALL_SRC))
TEST_SRC  := $(shell find $(DTEST) -name '*.cpp')

# src/a/b.cpp -> build/<type>/src/a/b.o
to_obj = $(patsubst %.cpp,$(DOBJ)/%.o,$(1))

CORE_OBJ  := $(call to_obj,$(CORE_SRC))
MAIN_OBJ  := $(call to_obj,$(MAIN_SRC))
MAGIC_OBJ := $(call to_obj,$(MAGIC_SRC))
TEXEL_OBJ := $(call to_obj,$(TEXEL_SRC))
TEST_OBJ  := $(call to_obj,$(TEST_SRC))
BINPACK_OBJ = $(call to_obj,$(BINPACK_SRC))


ALL_OBJ := $(CORE_OBJ) $(MAIN_OBJ) $(MAGIC_OBJ) $(TEXEL_OBJ) $(TEST_OBJ)
$(ALL_OBJ): | $(JSON_DIR)/json.hpp $(EIGEN_DIR)
# add eigen include only to texel objects.
$(TEXEL_OBJ): CPPFLAGS += \
	-I$(EIGEN_DIR) \
	-I$(ARGPARSE_DIR) \
	-I$(PAGMO_INCLUDE) \
	-I$(NLOPT_INCLUDE) \
	-fpermissive

$(TEXEL_OBJ): | $(EIGEN_DIR) $(ARGPARSE_DIR) $(PAGMO_STAMP)

$(EIGEN_DIR):
	@echo "Downloading Eigen header-only library..."
	@mkdir -p libraries
	@if command -v curl >/dev/null; then \
		curl -L $(EIGEN_URL) -o libraries/eigen.tar.gz; \
	elif command -v wget >/dev/null; then \
		wget $(EIGEN_URL) -O libraries/eigen.tar.gz; \
	else \
		echo "Error: Neither curl nor wget found." >&2; exit 1; \
	fi
	@tar -xzf libraries/eigen.tar.gz -C libraries/
	@mv libraries/eigen-* $(EIGEN_DIR)
	@rm libraries/eigen.tar.gz
	@echo "Eigen downloaded successfully."

$(JSON_DIR)/json.hpp:
	@mkdir -p $(JSON_DIR)
	@echo "Downloading nlohmann/json..."
	@curl -L $(JSON_URL) -o $@

$(ARGPARSE_DIR):
	@echo "Downloading argparse library...".PHONY.PHONY: src/uci_interface.o: src/uci_interface.o
	@mkdir -p $(ARGPARSE_DIR)/argparse
	@if command -v curl >/dev/null; then \
		curl -L $(ARGPARSE_URL) -o $(ARGPARSE_DIR)/argparse/argparse.hpp;\
	elif command -v wget >/dev/null; then \
		wget $(ARGPARSE_URL) -o $(ARGPARSE_DIR)/argparse/argparse.hpp;\
	else \
		echo "Error: Neither curl nor wget found" >&2; exit 1; \
	fi
	@echo "Argparse downloaded successfully."
# ---------- Build NLopt ----------

$(NLOPT_SRC)/CMakeLists.txt:
	@mkdir -p $(NLOPT_DIR)
	git clone --depth 1 $(NLOPT_URL) $(NLOPT_SRC)

$(NLOPT_STAMP): $(NLOPT_SRC)/CMakeLists.txt
	@echo "Building NLopt..."

	cmake -S $(NLOPT_SRC) -B $(NLOPT_BUILD) \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX=$(abspath $(NLOPT_INSTALL))

	cmake --build $(NLOPT_BUILD) --parallel 2
	cmake --install $(NLOPT_BUILD)

	@touch $(NLOPT_STAMP)
	@echo "NLopt installed successfully."

# ---------- NNUE Data Loader ----------
NNUE_LOADER_DIR   := $(LIBRARIES)/nnue_loader
NNUE_LOADER_BUILD := $(NNUE_LOADER_DIR)/build
NNUE_LOADER_STAMP := $(NNUE_LOADER_BUILD)/.built
NNUE_LOADER_SO    := $(NNUE_LOADER_BUILD)/libtraining_data_loader.so

NNUE_LOADER_LIBS  := -L$(abspath $(NNUE_LOADER_BUILD)) \
                     -Wl,-rpath,$(abspath $(NNUE_LOADER_BUILD)) \
                     -ltraining_data_loader -lpthread

$(NNUE_LOADER_STAMP):
	@echo "Building nnue_loader..."
	cmake -S $(NNUE_LOADER_DIR) -B $(NNUE_LOADER_BUILD) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(NNUE_LOADER_BUILD) --parallel 2
	@touch $(NNUE_LOADER_STAMP)

# ---------- PaGMO installation ----------

$(PAGMO_SRC)/CMakeLists.txt:
	@echo "Downloading PaGMO..."
	@mkdir -p $(PAGMO_DIR)
	git clone --depth 1 $(PAGMO_URL) $(PAGMO_SRC)
	@echo "PaGMO downloaded successfully."

$(PAGMO_STAMP): $(PAGMO_SRC)/CMakeLists.txt $(NLOPT_STAMP)
	@echo "Building PaGMO with NLopt..."

	cmake -S $(PAGMO_SRC) -B $(PAGMO_BUILD) \
		-DCMAKE_CXX_COMPILER=$(CXX) \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX=$(abspath $(PAGMO_INSTALL)) \
		-DCMAKE_INSTALL_LIBDIR=lib \
		-DCMAKE_PREFIX_PATH=$(abspath $(NLOPT_INSTALL)) \
		-DPAGMO_BUILD_TESTS=OFF \
		-DPAGMO_BUILD_TUTORIALS=OFF \
		-DPAGMO_WITH_EIGEN3=OFF \
		-DPAGMO_WITH_NLOPT=ON \
		-DPAGMO_WITH_IPOPT=OFF

	cmake --build $(PAGMO_BUILD) --parallel 2
	cmake --install $(PAGMO_BUILD)

	@touch $(PAGMO_STAMP)
	@echo "PaGMO installed successfully."

.PHONY: pagmo
pagmo: $(PAGMO_STAMP)

# embed weights into binary
WEIGHTS_FILE ?=nets/model_512_relu_epoch.dat
NETWORK_ID ?=0b_512_1
GEN_SRC      := build/nnue_weights_embedded.cpp
CORE_OBJ     += build/nnue_weights_embedded.o
WEIGHTS_HDR  := eval/nnue/weights.h

.PHONY: gen-weights .FORCE-nnue
gen-weights: $(GEN_SRC)
$(GEN_SRC): $(if $(WEIGHTS_FILE),$(WEIGHTS_FILE),) .FORCE-nnue
	@mkdir -p $(dir $@)
	@if [ -z "$(WEIGHTS_FILE)" ] && [ -z "$(NETWORK_ID)" ]; then \
		printf '#include "%s"\n\nnamespace Eval::NNUE {\nextern const std::string_view nnue_weights{};\nextern const std::string_view nnue_net_id{};\n} // namespace Eval::NNUE\n' "$(WEIGHTS_HDR)" > $@; \
	elif [ -n "$(WEIGHTS_FILE)" ] && [ -n "$(NETWORK_ID)" ]; then \
		if [ ! -f "$(WEIGHTS_FILE)" ]; then \
			echo "Error: WEIGHTS_FILE '$(WEIGHTS_FILE)' not found." >&2; \
			exit 1; \
		fi; \
		ESCAPED_ID=$$(printf '%s' "$(NETWORK_ID)" | sed 's/\\/\\\\/g; s/"/\\"/g'); \
		printf '#include "%s"\n#include <cstddef>\n\nnamespace Eval::NNUE {\nalignas(64) static constexpr unsigned char raw_weights[] = {\n' "$(WEIGHTS_HDR)" > $@; \
		od -An -tx1 -v "$(WEIGHTS_FILE)" | awk '{ for (i = 1; i <= NF; i++) { printf "0x%s,", $$i; if (++c % 16 == 0) printf "\n"; } } END { if (c % 16 != 0) printf "\n"; }' >> $@; \
		printf '\n};\nextern const std::string_view nnue_weights{reinterpret_cast<const char*>(raw_weights), sizeof(raw_weights)};\nextern const std::string_view nnue_net_id{"%s"};\n} // namespace Eval::NNUE\n' "$$ESCAPED_ID" >> $@; \
	else \
		echo "Error: WEIGHTS_FILE and NETWORK_ID must either both be provided or both be empty." >&2; \
		exit 1; \
	fi

# ---------- targets ----------
.PHONY: all test runtest magic binpack tune gen-weights run clean FORCE pgo

all: $(DEXE)/$(EXE)$(SUFFIX)

# ---- link into build/<type>/ ----
$(DOBJ)/$(EXE): $(CORE_OBJ) $(MAIN_OBJ)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LIBS)

$(DOBJ)/$(MAGIC_EXE): $(CORE_OBJ) $(MAGIC_OBJ)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LIBS)

$(DOBJ)/$(TEXEL_EXE): $(CORE_OBJ) $(TEXEL_OBJ) | $(PAGMO_STAMP)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LIBS) $(PAGMO_LIBS)

$(DOBJ)/$(TEST_EXE): $(CORE_OBJ) $(TEST_OBJ)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LIBS) $(TEST_LIBS)

$(BINPACK_OBJ): | $(NNUE_LOADER_STAMP)
$(BINPACK_OBJ): CPPFLAGS += -I$(NNUE_LOADER_DIR) -I$(NNUE_LOADER_DIR)/lib -fPIC
$(CORE_OBJ): CPPFLAGS += -fPIC

$(DOBJ)/$(BINPACK_SO): $(BINPACK_OBJ) $(CORE_OBJ) | $(NNUE_LOADER_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(LDFLAGS) -shared -o $@ $(BINPACK_OBJ) $(CORE_OBJ) $(LIBS) $(NNUE_LOADER_LIBS)


# ---- copy into bin/ (FORCE makes it copy every time) ----
$(DEXE)/%$(SUFFIX): $(DOBJ)/% FORCE
	@mkdir -p $(DEXE)
	@cmp -s $< $@ || cp -f $< $@

FORCE:

# One rule compiles everything (src, src/subdirs, tests, tests/subdirs)
$(DOBJ)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

# Header dependency tracking
-include $(ALL_OBJ:.o=.d)

# ---------- PGO release workflow ----------
pgo:
	@test -n "$(PROFTOOL)" || { echo "Error: llvm-profdata not found." >&2; exit 1; }
	@echo "=== [1/4] Building instrumented binary ==="
	@rm -rf $(PGO_DIR) build/release-use
	@$(MAKE) BUILD_TYPE=PGO all
	@echo "=== [2/4] Running self-play workload to collect profile ==="
	@printf "position startpos\nself 200\nquit\n" | LLVM_PROFILE_FILE="$(PGO_DIR)/default_%p.profraw" ./$(DEXE)/$(EXE) > /dev/null
	@echo "=== [3/4] Merging raw profile data ==="
	@$(PROFTOOL) merge -output=$(PROFDATA) $(PGO_DIR)/*.profraw
	@echo "=== [4/4] Recompiling optimized release binary ==="
	@$(MAKE) BUILD_TYPE=Release pgo=use all
	@echo "=== PGO Release build complete: $(DEXE)/$(EXE) ==="

# ---------- convenience ----------
filter ?= *

test: $(DEXE)/$(TEST_EXE)$(SUFFIX)
magic: $(DEXE)/$(MAGIC_EXE)$(SUFFIX)
tune: $(DEXE)/$(TEXEL_EXE)$(SUFFIX)
binpack: $(DOBJ)/$(BINPACK_SO)

clean:
	rm -rf build $(DEXE)/$(EXE)$(SUFFIX) $(DEXE)/$(TEST_EXE)$(SUFFIX) $(DEXE)/$(MAGIC_EXE)$(SUFFIX) $(DEXE)/$(TEXEL_EXE)$(SUFFIX)
clean_all:
	rm -rf build $(DEXE)/$(EXE)$(SUFFIX) $(DEXE)/$(TEST_EXE)$(SUFFIX) $(DEXE)/$(MAGIC_EXE)$(SUFFIX) $(DEXE)/$(TEXEL_EXE)$(SUFFIX) libraries


# Makefile for Stutter interpretor.
#
# Use "make" for debug build, or "make release" for release build.
#
# Requires:
# - C++ compiler supporting C++17 or above (tested with GCC and Clang).
# - GNU Multiple Precision Arithmetic Library: https://gmplib.org/

# Output executable name.
TARGET = stutter.exe

# Directory for holding debug build artifacts, including output executable.
BUILD_DIR = build

# Directory for holding release build artifacts, including output executable.
RELEASE_BUILD_DIR = release_build

# Directory for holding coverage build artifacts.
COVERAGE_BUILD_DIR = coverage_build

# List of source files for the main executable.
SRCS = main.cc approx.cc builtins.cc eval.cc handler.cc number.cc parser.cc printer.cc rolling_sum.cc runner.cc value.cc
OBJS = $(addprefix $(BUILD_DIR)/, $(SRCS:.cc=.o))
RELEASE_OBJS = $(addprefix $(RELEASE_BUILD_DIR)/, $(SRCS:.cc=.o))

# Compiler options.
#
# Note that we don't use link-time optimization (-flto), since GMP 6.3.0
# claims to have found some GCC bugs with LTO.
#
# If you are using GCC versions between 7.1 and 10.5 you will need to add
# "-std=c++17", since the default is C++14.  GCC 6.5 and earlier does not
# support C++17.  Same goes for Clang versions between 5.0.0 and 15.0.0.
# Clang 4.0.1 and earlier does not support C++17.
#
# GCC 11.1 (released in 2021) and Clang 16.0.0 (released in 2023) have C++17
# enabled by default.  Since C++17 has been the default for a few years, I
# have not set "-std=c++17" below.  This is so that we use the latest
# standard by default.
CFLAGS = -march=native -O2 -Wall -Wextra -Werror -pedantic
LFLAGS =
RELEASE_CFLAGS = $(CFLAGS) -DNDEBUG
RELEASE_LFLAGS = $(LFLAGS) -DNDEBUG

# Use MingW compilers on cygwin, otherwise use g++.
ifeq ($(OSTYPE),cygwin)
CC = x86_64-w64-mingw32-g++
LD = x86_64-w64-mingw32-g++
STRIP = x86_64-w64-mingw32-strip
# Force static linking on mingw.  See gmpxx_wrapper.h for additional info.
LFLAGS += -static
else
CC = g++
LD = g++
STRIP = strip
endif

# Link with GNU MP for all executables that depend on value.cc
GNUMP_LIBS = -lgmpxx -lgmp

# Compile rules.  Note that changing any .h file causes all objects to
# be rebuilt.  It's easier to do this than to figure out the recursive
# dependencies across includes.
$(BUILD_DIR)/%.o: %.cc $(wildcard *.h) | make_build_dir
	$(CC) -c $(CFLAGS) $< -o $@

$(BUILD_DIR)/%.test_passed: $(BUILD_DIR)/%.exe
	./$< && touch $@

$(RELEASE_BUILD_DIR)/%.o: %.cc $(wildcard *.h) | make_release_build_dir
	$(CC) -c $(RELEASE_CFLAGS) $< -o $@

# Main executable.
all: $(BUILD_DIR)/$(TARGET)

$(BUILD_DIR)/$(TARGET): $(OBJS)
	$(LD) $(LFLAGS) $^ $(GNUMP_LIBS) -o $@
	$(STRIP) $@

release: $(RELEASE_BUILD_DIR)/$(TARGET)

$(RELEASE_BUILD_DIR)/$(TARGET): $(RELEASE_OBJS)
	$(LD) $(RELEASE_LFLAGS) $^ $(GNUMP_LIBS) -o $@
	$(STRIP) $@

# Tests.
test: \
	$(BUILD_DIR)/compile_all.test_passed \
	$(BUILD_DIR)/approx_test.test_passed \
	$(BUILD_DIR)/builtins_test.test_passed \
	$(BUILD_DIR)/eval_test.test_passed \
	$(BUILD_DIR)/handler_test.test_passed \
	$(BUILD_DIR)/number_test.test_passed \
	$(BUILD_DIR)/parser_test.test_passed \
	$(BUILD_DIR)/printer_test.test_passed \
	$(BUILD_DIR)/rolling_sum_test.test_passed \
	$(BUILD_DIR)/runner_test.test_passed \
	$(BUILD_DIR)/value_test.test_passed \
	$(BUILD_DIR)/main_test.test_passed \
	$(BUILD_DIR)/end_to_end_test.test_passed

# Running the test to test various compiler combinations depends on
# input source files, but generating the test makefile to run this
# test does not, since generation depends on the list of files but not
# their contents.  This is why this rule here depends on $(SRCS) but
# the next rule depends on Makefile.  Doing it this way saves a few
# seconds in generating the test makefile.
$(BUILD_DIR)/compile_all.test_passed: $(BUILD_DIR)/test_compile_all.makefile $(SRCS) $(wildcard *.h)
	$(MAKE) -f $< && touch $@

$(BUILD_DIR)/test_compile_all.makefile: generate_test_compile_makefile.sh Makefile | make_build_dir
	bash $< $(BUILD_DIR) $(SRCS) : $(wildcard *.h) > $@

$(BUILD_DIR)/approx_test.exe: $(BUILD_DIR)/approx_test.o $(BUILD_DIR)/approx.o
	$(LD) $(LFLAGS) $^ $(GNUMP_LIBS) -o $@

$(BUILD_DIR)/builtins_test.exe: $(BUILD_DIR)/builtins_test.o $(BUILD_DIR)/builtins.o
	$(LD) $(LFLAGS) $^ -o $@

$(BUILD_DIR)/eval_test.exe: $(BUILD_DIR)/eval_test.o $(BUILD_DIR)/approx.o $(BUILD_DIR)/builtins.o $(BUILD_DIR)/eval.o $(BUILD_DIR)/number.o $(BUILD_DIR)/value.o
	$(LD) $(LFLAGS) $^ $(GNUMP_LIBS) -o $@

$(BUILD_DIR)/handler_test.exe: $(BUILD_DIR)/handler_test.o $(BUILD_DIR)/builtins.o $(BUILD_DIR)/handler.o $(BUILD_DIR)/parser.o $(BUILD_DIR)/rolling_sum.o
	$(LD) $(LFLAGS) $^ -o $@

$(BUILD_DIR)/number_test.exe: $(BUILD_DIR)/number_test.o $(BUILD_DIR)/approx.o $(BUILD_DIR)/number.o
	$(LD) $(LFLAGS) $^ $(GNUMP_LIBS) -o $@

$(BUILD_DIR)/parser_test.exe: $(BUILD_DIR)/parser_test.o $(BUILD_DIR)/parser.o $(BUILD_DIR)/rolling_sum.o
	$(LD) $(LFLAGS) $^ -o $@

$(BUILD_DIR)/printer_test.exe: $(BUILD_DIR)/printer_test.o $(BUILD_DIR)/builtins.o $(BUILD_DIR)/parser.o $(BUILD_DIR)/printer.o $(BUILD_DIR)/rolling_sum.o
	$(LD) $(LFLAGS) $^ -o $@

$(BUILD_DIR)/rolling_sum_test.exe: $(BUILD_DIR)/rolling_sum_test.o $(BUILD_DIR)/rolling_sum.o
	$(LD) $(LFLAGS) $^ -o $@

$(BUILD_DIR)/runner_test.exe: $(BUILD_DIR)/runner_test.o $(BUILD_DIR)/approx.o $(BUILD_DIR)/builtins.o $(BUILD_DIR)/eval.o $(BUILD_DIR)/handler.o $(BUILD_DIR)/number.o $(BUILD_DIR)/parser.o $(BUILD_DIR)/printer.o $(BUILD_DIR)/rolling_sum.o $(BUILD_DIR)/runner.o $(BUILD_DIR)/value.o
	$(LD) $(LFLAGS) $^ $(GNUMP_LIBS) -o $@

$(BUILD_DIR)/value_test.exe: $(BUILD_DIR)/value_test.o $(BUILD_DIR)/approx.o $(BUILD_DIR)/number.o $(BUILD_DIR)/value.o
	$(LD) $(LFLAGS) $^ $(GNUMP_LIBS) -o $@

$(BUILD_DIR)/main_test.test_passed: $(BUILD_DIR)/$(TARGET)
	( ./$< --version | grep -qF Stutter ) && touch $@

$(BUILD_DIR)/end_to_end_test.test_passed: end_to_end_test.txt.txt $(BUILD_DIR)/$(TARGET)
	( $(BUILD_DIR)/$(TARGET) $< | diff /dev/null - ) && touch $@

debug_dependencies: $(BUILD_DIR)/dependencies.png
	magick $< six:-

$(BUILD_DIR)/dependencies.png: $(BUILD_DIR)/dependencies.dot
	dot -Tpng -o $@ $<

$(BUILD_DIR)/dependencies.dot: generate_dependency_dot.sh $(SRCS) $(wildcard *.h) | make_build_dir
	bash $^ > $@

debug_coverage: generate_coverage_makefile.pl Makefile | make_coverage_build_dir
	cp -f *.cc *.h $(COVERAGE_BUILD_DIR)/
	perl $^ > $(COVERAGE_BUILD_DIR)/Makefile
	$(MAKE) -C $(COVERAGE_BUILD_DIR)

# Maintenance rules.
make_build_dir: $(BUILD_DIR)

$(BUILD_DIR):
	mkdir -p $@

make_release_build_dir: $(RELEASE_BUILD_DIR)

$(RELEASE_BUILD_DIR):
	mkdir -p $@

make_coverage_build_dir: $(COVERAGE_BUILD_DIR)

$(COVERAGE_BUILD_DIR):
	mkdir -p $@

clean:
	-rm -rf $(BUILD_DIR) $(RELEASE_BUILD_DIR) $(COVERAGE_BUILD_DIR)

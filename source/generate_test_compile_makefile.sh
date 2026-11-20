#!/bin/bash
# Generate makefile to try compiling each file against various combinations
# of compilers and standards.
#
#   ./generate_test_compile_makefile.sh output_dir *.cc : *.h > Makefile
#   make -f Makefile
#
# Minimum supported version is C++17.
#
# test_compile_all.sh does roughly the same thing, but this script is
# preferred since it integrates better with make:
#
# - Test compilations are done only for the .cc files that were
#   changed, as opposed to recompiling all .cc files all the time.
#
# - Make will schedule the test compilations together with other build
#   commands that are happening in parallel.
#
# Generating the makefile costs ~10 extra seconds, but that's offset
# by the time savings from not compiling all the unchanged .cc files.

set -euo pipefail

if [[ $# -lt 3 ]]; then
   echo "$0 {build_dir} {cc_files_to_build} : {header_dependencies}"
   exit 1
fi

# Set output directory where all the build artifacts will be placed.
build_dir=$1
shift

# Set rule dependencies.  This is a list of .cc files to be tested,
# followed by a ':', followed by a list of extra dependencies.
#
# The extra dependencies will not be tested, but will be added to the
# build rules of each .cc file.  This is used to re-test building .cc
# files when one of the header files changed.
file_pattern=""
header_dependencies=""
done_with_files=0
for i in $@; do
   if [[ "$i" == ":" ]]; then
      done_with_files=1
      continue
   fi
   if [[ "$done_with_files" == 1 ]]; then
      header_dependencies="${header_dependencies} $i"
   else
      file_pattern="${file_pattern} $i"
   fi
done

# Get list of files that require sys headers.  These won't compile with MingW.
declare -A require_sys
for f in $(grep -l "#include.*sys/" $file_pattern /dev/null); do
   require_sys[$f]=1
done

# Warning settings.
silences=""
warnings="-Wall -Wextra -Werror -pedantic $silences"

# Initialize options for each compiler we want to test.
#
# Besides flags related to compiler warnings, we need the "-I." to add current
# directory to the include path.  This is so that "#include __FILE__" would
# work even if the input source files are accessed with relative path.
declare -A cflags
cflags[g++]="$warnings -I."
cflags[clang++]="$warnings -I."
cflags[x86_64-w64-mingw32-g++]="$warnings -I."

# Output toplevel rule.  This is done as the first step so that the first
# target would be the rule that builds everything, but since we haven't
# enumerated all the targets that will be built, we will make it depend
# on another target at the end.
echo "all: ${build_dir}/test_compile.all"

# Generate rules for each C++ compiler+standard combination.
targets=""
for cc in ${!cflags[@]}; do
   if ! ( $cc --version > /dev/null 2>&1 ); then
      continue
   fi

   for input in $file_pattern; do
      if [[ ! -s $input ]]; then
         continue
      fi

      # Add rules for each standard plus GNU extensions.
      for std in {c++,gnu++}{17,20,23,26}; do
         # Skip files that includes sys headers for mingw.
         if [[ "$cc" = *"mingw"* ]]; then
            if [[ ${require_sys[$input]+_} ]]; then
               continue
            fi
         fi
         output="${build_dir}/test_compile.${input}.${cc}.${std}"

         echo ""
         echo "${output}: ${input} ${header_dependencies}"
         /bin/echo -e "\t${cc} ${cflags[$cc]} --std=$std -c $input -o /dev/null && touch \$@"
         targets="${targets} ${output}"
      done
   done
done

# Output target that references all build outputs.
echo ""
echo "${build_dir}/test_compile.all: ${targets}"
/bin/echo -e "\ttouch \$@"

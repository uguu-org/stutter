#!/bin/bash
# Try compiling sources against various C++ compiler + standard combinations.
#
#   ./test_compile_all.sh *.cc
#
# Minimum supported version is C++17.
#
# This script works by collecting all compilation commands into a temporary
# shell script, and then use xargs to run all commands in parallel.  For a
# different method that's better integrated with make, see
# generate_test_compile_makefile.sh

set -euo pipefail

cpu_count=$(cat /proc/cpuinfo | grep "^processor" | wc -l)

# Use files listed on command line, if specified.
file_pattern=*.cc
if [[ $#ARGV > 1 ]]; then
   file_pattern=$@
fi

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

# Generate commands for each C++ compiler+standard combination.
commands=$(mktemp)
found_compilers=0
for cc in ${!cflags[@]}; do
   if ! ( $cc --version > /dev/null 2>&1 ); then
      continue
   fi
   found_compilers=1

   for input in $file_pattern; do
      if [[ ! -s $input ]]; then
         continue
      fi

      # Add commands for each standard plus GNU extensions.
      for std in {c++,gnu++}{17,20,23,26}; do
         # Skip files that includes sys headers for mingw.
         if [[ "$cc" = *"mingw"* ]]; then
            if [[ ${require_sys[$input]+_} ]]; then
               continue
            fi
         fi

         # Compile the code without linking ("-c"), and write the object
         # file to /dev/null.
         #
         # We can save a few seconds by telling the compiler to stop before
         # assembly by replacing "-c" with "-S", but it's not clear if we
         # would be skipping some checks with that.  The difference is about
         # 120 seconds versus 123 seconds, so it didn't seem worthwhile.
         echo "$cc ${cflags[$cc]} --std=$std -c $input -o /dev/null" \
            >> $commands
      done
   done
done

# Run commands.
if [[ -s $commands ]]; then
   xargs -a $commands -d '\n' -P $cpu_count -n 1 bash -c
else
   if [[ $found_compilers -eq 0 ]]; then
      echo "Did not find any usable compilers"
   else
      echo "No files matched"
   fi
   rm $commands
   exit 1
fi

# Cleanup.
rm $commands
exit 0

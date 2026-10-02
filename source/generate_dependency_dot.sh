#!/bin/bash
# Generate dot graph showing direct dependencies.
#
# This differs from "g++ -MM" in that it only shows dependencies due to
# direct #includes, and not transitive dependencies.

if [[ $# -eq 0 ]]; then
   echo "$0 *.cc * .h"
   exit 1
fi

# Output header.
echo "digraph G {"

# 1. Find all user includes (#include"" as opposed to #include<>).
# 2. Rewrite line to show "file -> dependency".
# 3. Remove "same_file -> same_file" edges (from file.cc->file.h includes).
# 4. Keep unique edges.
grep '#include *"' $* \
   | sed -e 's/^\(.*\)\.\(cc\|h\):#include *"\(.*\)\.h"/\1 -> \3/' \
   | sed -ne '/^\(.*\) -> \1$/!p' \
   | sort -u

# Output footer.
echo "}"

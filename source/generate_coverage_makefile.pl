#!/usr/bin/perl -w
# Read Makefile and output another Makefile for building and running
# coverage tests.
#
# Output files for coverage tests will be placed in the same directory
# as the source, so it would be a good idea to copy all the source
# files to a separate directory first to facilitate cleanup.
#
# Also note that mixing coverage builds with regular builds is a bad
# idea (GCC appears to get stuck when encountering such a mix), so
# directory for coverage tests should be separate from directory for
# regular tests.

use strict;

# Compiler/linker options.
#
# Note that optimization is disabled so that we get better line numbers.
# The downside is that the tests run significantly slower, but since we
# are not constantly running coverage tests all time, it seems like a
# reasonable tradeoff.
my $cflags = "-coverage -march=native";
my $libs = "-lgmpxx -lgmp";

# gcov options.
my $gcov_flags = "--relative-only --demangled-names";

# Collect rules.
my @tests = ();
my @rules = ();
my %objects = ();
while( my $line = <> )
{
   if( $line =~ /^\$\(BUILD_DIR\)\/(\S+_test)\.exe: (.*)/ )
   {
      my ($target, $dependencies) = ($1, $2);
      $dependencies =~ s/\$\(BUILD_DIR\)\///g;

      push @tests, "$target.test_passed";
      push @rules,
           "$target.exe: $dependencies\n" .
           "\tg++ $cflags \$\^ $libs -o \$\@\n\n";

      while( $dependencies =~ s/(\S+)\.o// )
      {
         $objects{$1} = 1;
      }
   }
}

print "%.test_passed: %.exe\n",
      "\t./\$< && touch \$\@\n\n",
      "all: ", (join " ", @tests), "\n",
      "\tgcov $gcov_flags ",
      (join " ", map {"$_.cc"} sort keys %objects), "\n\n",
      @rules;

# Output build rules for each object file.
#
# We don't use a "%o:%cc" pattern rule here because we want different
# build rules for test versus non-test .cc files:
#
# - We want to disable assert() for non-test .cc files, because we
#   want to flag code that is only reachable via assert.
#
# - We can't simply define NDEBUG for all .cc files, because most of
#   the test code are wrapped inside assert() macros.  Thus we output
#   separate build rules for each .cc file to account for the
#   difference in NDEBUG definitions.
foreach my $f (sort keys %objects)
{
   print "$f.o: $f.cc\n";
   if( $f =~ /_test$/ )
   {
      print "\tg++ $cflags -c \$< -o \$\@\n\n";
   }
   else
   {
      print "\tg++ $cflags -DNDEBUG -c \$< -o \$\@\n\n";
   }
}

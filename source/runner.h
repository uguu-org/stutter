#ifndef RUNNER_H_
#define RUNNER_H_

#include<iostream>
#include<string>
#include<vector>

#include"eval.h"
#include"parser.h"

namespace stutter {

struct ProgramOptions
{
   // Initialize options from command line.
   static ProgramOptions *Init(int argc, char **argv, std::ostream &error);

   // List of source files to process.  Empty string means read from stdin.
   std::vector<std::string> program_files;

   // Language flavor.  See parser.h for syntax details.
   enum class LanguageMode
   {
      Stutter,  // Use StutterParser (tokenize by repetition).
      Fluent,   // Use FluentParser (tokenize by whitespace).
   };
   LanguageMode language_mode = LanguageMode::Stutter;

   // What to do with input programs.
   enum class OperationMode
   {
      // Run the program, dumping stack on exit.
      Run,

      // Run the program, dumping stack after two consecutive newlines.
      // This is useful for interactive debugging where it might be
      // desirable to occasionally paste in lines of code.
      RunBlock,

      // Run the program, dumping stack after every newline.  This is
      // useful for running the interpreter as a calculator.
      RunLine,

      // Print each instruction as they are executed.
      Trace,

      // Show command line help.
      Help,

      // Show version string.
      Version,

      // Output text needed to reproduce the same program for the selected
      // language flavor.
      PrintStutter,
      PrintFluent,
      PrettyPrintFluent,

      // Strip text that aren't parsed as tokens from input, and write
      // updated program to stdout.  This is only used inside Init()
      // function, and will be translated to either PrintStutter or
      // PrintFluent depending on language_mode.
      Strip,

      // Syntax highlighter.  Original program is printed to stdout
      // with ANSI escape codes inserted for color.  If the source
      // code already contains escape codes or other binary data, the
      // output will be a weird mix.
      Color,
   };
   OperationMode operation_mode = OperationMode::Run;

   // For PrintStutter, PrintFluent, and PrettyPrintFluent modes, try
   // to keep output line width to be less than or equal to this many
   // columns.  Lines may be broken earlier due to tokenization
   // requirements.
   //
   // This defaults to a smallish value since long lines are more
   // expensive to parse for the Stutter parser.  80 was chosen to
   // match common terminal width.
   int width = 80;

   // For Run and Trace modes, stop running after reaching this many steps.
   // A negative number means unlimited number of steps.
   int max_steps = -1;

   // For Run and Trace modes, stop running when more than this many number
   // of values are allocated.  This is meant to be a simple defense against
   // runaway programs that uses too much memory.  Caveats:
   //
   // - Memory can still be exhausted by using large values.  An easy way to
   //   allocate a large value is to left-shift a large number by a couple
   //   million bits.
   //
   // - Duplicate values are not counted, so a program could create billions
   //   of references to the same value and they would still only count as
   //   one.
   //
   // Ideally, we want to use something like setrlimit to set a more
   // accurate memory limit, but that's not available on MingW, so we
   // implement this global counter as a first line of defense.  We don't
   // need this to be perfect, just enough so that users feel comfortable
   // feeding random garbage to the interpreter with some assurance that it
   // won't cause a local denial of service.
   //
   // Unlike max_steps, this does not default to infinity.  Because a
   // program that uses too much memory can make the system unresponsive,
   // it's harder to kill a memory hog than a slow slug, hence a default
   // finite limit.  640K ought to be enough for anybody.
   int max_values = 640 * 1024;
};

// Same as main() for usual C++ programs, but accepts alternative
// input/output streams to simplify testing.
int Main(int argc, char **argv, std::istream &input, std::ostream &output);

}  // namespace stutter

#endif  // RUNNER_H_

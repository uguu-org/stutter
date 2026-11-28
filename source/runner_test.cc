#include"runner.h"

#include<assert.h>
#include<memory>
#include<string>
#include<vector>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

// Adapter to initialize (argc, argv) pair from vector.
struct Argv
{
   explicit Argv(const std::vector<std::string> &args0)
      : args(args0),
        argc(static_cast<int>(args.size() + 1)),
        argv(new char*[argc])
   {
      argv[0] = nullptr;
      for(size_t i = 0; i < args.size(); i++)
         argv[i + 1] = const_cast<char*>(args[i].c_str());
   }

   const std::vector<std::string> args;
   const int argc;
   std::unique_ptr<char*[]> argv;
};

// Adapter to generate command line from a vector.
static ProgramOptions *InitFromVector(const std::vector<std::string> &args,
                                      std::ostream &error)
{
   Argv a(args);
   return ProgramOptions::Init(a.argc, a.argv.get(), error);
}

static void TestInitOptions()
{
   std::ostringstream error;

   std::unique_ptr<ProgramOptions> options(InitFromVector({}, error));
   assert(error.str() == "");
   assert(options->language_mode == ProgramOptions::LanguageMode::Stutter);
   assert(options->operation_mode == ProgramOptions::OperationMode::Run);
   assert(options->program_files.size() == 1);
   assert(options->program_files.front() == "-");

   options.reset(InitFromVector({"program"}, error));
   assert(error.str() == "");
   assert(options->language_mode == ProgramOptions::LanguageMode::Stutter);
   assert(options->operation_mode == ProgramOptions::OperationMode::Run);
   assert(options->program_files.size() == 1);
   assert(options->program_files.front() == "program");

   options.reset(InitFromVector({"prog1", "prog2"}, error));
   assert(error.str() == "");
   assert(options->language_mode == ProgramOptions::LanguageMode::Stutter);
   assert(options->operation_mode == ProgramOptions::OperationMode::Run);
   assert(options->program_files.size() == 2);
   assert(options->program_files[0] == "prog1");
   assert(options->program_files[1] == "prog2");

   options.reset(InitFromVector({"-f", "program"}, error));
   assert(error.str() == "");
   assert(options->language_mode == ProgramOptions::LanguageMode::Fluent);
   assert(options->program_files.size() == 1);
   assert(options->program_files.front() == "program");

   options.reset(InitFromVector({"-h"}, error));
   assert(error.str() == "");
   assert(options->operation_mode == ProgramOptions::OperationMode::Help);

   options.reset(InitFromVector({"program", "--", "-h"}, error));
   assert(error.str() == "");
   assert(options->program_files.size() == 2);
   assert(options->program_files[0] == "program");
   assert(options->program_files[1] == "-h");

   options.reset(InitFromVector({"--stutter", "--strip"}, error));
   assert(error.str() == "");
   assert(options->operation_mode ==
          ProgramOptions::OperationMode::PrintStutter);
   options.reset(InitFromVector({"--fluent", "--strip"}, error));
   assert(error.str() == "");
   assert(options->operation_mode ==
          ProgramOptions::OperationMode::PrintFluent);
   options.reset(InitFromVector({"-ppf"}, error));
   assert(error.str() == "");
   assert(options->operation_mode ==
          ProgramOptions::OperationMode::PrettyPrintFluent);

   options.reset(InitFromVector({"-w", "1"}, error));
   assert(error.str() == "");
   assert(options->width == 1);
   options.reset(InitFromVector({"-w=2"}, error));
   assert(error.str() == "");
   assert(options->width == 2);
   options.reset(InitFromVector({"--width", "3"}, error));
   assert(error.str() == "");
   assert(options->width == 3);
   options.reset(InitFromVector({"--width=4"}, error));
   assert(error.str() == "");
   assert(options->width == 4);
   options.reset(InitFromVector({"-w", "-1"}, error));
   assert(error.str().find("Invalid") != std::string::npos);
   assert(options == nullptr);
   error.str("");
   options.reset(InitFromVector({"--width"}, error));
   assert(error.str().find("--width requires integer argument") !=
          std::string::npos);
   assert(options == nullptr);
   error.str("");

   options.reset(InitFromVector({"-n", "1"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 1);
   options.reset(InitFromVector({"--n", "2"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 2);
   options.reset(InitFromVector({"-n=3"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 3);
   options.reset(InitFromVector({"--n=4"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 4);
   options.reset(InitFromVector({"-step", "5"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 5);
   options.reset(InitFromVector({"--step", "6"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 6);
   options.reset(InitFromVector({"-step=7"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 7);
   options.reset(InitFromVector({"-step=8"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 8);
   options.reset(InitFromVector({"-steps=9"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 9);
   options.reset(InitFromVector({"-steps=10"}, error));
   assert(error.str() == "");
   assert(options->max_steps == 10);
   options.reset(InitFromVector({"-step"}, error));
   assert(error.str().find("-step requires integer argument") !=
          std::string::npos);
   assert(options == nullptr);
   error.str("");

   options.reset(InitFromVector({"-m", "1"}, error));
   assert(error.str() == "");
   assert(options->max_values == 1);
   options.reset(InitFromVector({"--m", "2"}, error));
   assert(error.str() == "");
   assert(options->max_values == 2);
   options.reset(InitFromVector({"-m=3"}, error));
   assert(error.str() == "");
   assert(options->max_values == 3);
   options.reset(InitFromVector({"--m=4"}, error));
   assert(error.str() == "");
   assert(options->max_values == 4);
   options.reset(InitFromVector({"-value", "5"}, error));
   assert(error.str() == "");
   assert(options->max_values == 5);
   options.reset(InitFromVector({"--value", "6"}, error));
   assert(error.str() == "");
   assert(options->max_values == 6);
   options.reset(InitFromVector({"-value=7"}, error));
   assert(error.str() == "");
   assert(options->max_values == 7);
   options.reset(InitFromVector({"-value=8"}, error));
   assert(error.str() == "");
   assert(options->max_values == 8);
   options.reset(InitFromVector({"-values=9"}, error));
   assert(error.str() == "");
   assert(options->max_values == 9);
   options.reset(InitFromVector({"-values=10"}, error));
   assert(error.str() == "");
   assert(options->max_values == 10);
   options.reset(InitFromVector({"-value"}, error));
   assert(error.str().find("-value requires integer argument") !=
          std::string::npos);
   assert(options == nullptr);
   error.str("");
   options.reset(InitFromVector({"-value=-1"}, error));
   assert(error.str().find("Invalid") != std::string::npos);
   assert(options == nullptr);
   error.str("");

   options.reset(InitFromVector({"--bad-flag"}, error));
   assert(error.str().find("Unrecognized flag") != std::string::npos);
   assert(options == nullptr);
   error.str("");
}

static void TestHelpText()
{
   std::istringstream input;
   std::ostringstream output;

   {
      Argv a({"--version"});
      assert(Main(a.argc, a.argv.get(), input, output) == 0);
      assert(output.str().find("Stutter") != std::string::npos);
   }

   {
      Argv a({"--help"});
      assert(Main(a.argc, a.argv.get(), input, output) == 0);
      assert(output.str().find("command line help") != std::string::npos);
   }

   {
      Argv a({"--width", "invalid"});
      assert(Main(a.argc, a.argv.get(), input, output) != 0);
      assert(output.str().find("Invalid") != std::string::npos);
   }
}

static void TestStutterRun()
{
   std::istringstream input(R"(
11
22
+++

4455+++
+++
)");
   std::ostringstream output;

   Argv a({});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "12");
}

static void TestStutterRunBlock()
{
   std::istringstream input(R"(
11
22
+++

4455+++
+++
)");
   std::ostringstream output;

   Argv a({"--run-block"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "3\n9\n");
}

static void TestStutterRunLine()
{
   std::istringstream input(R"(
11
22
+++

4455+++
+++
)");
   std::ostringstream output;

   Argv a({"--run-line"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "1\n2\n9\n");
}

static void TestStutterRunMaxSteps()
{
   std::istringstream input("11 22 33");
   std::ostringstream output;

   Argv a({"--step=2"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("Step count exceeded") != std::string::npos);
   assert(output.str().find("12") != std::string::npos);
   assert(output.str().find("123") == std::string::npos);
}

static void TestStutterRunMaxValues()
{
   std::istringstream input("11 22 33 44 55 66 77 88 99 00 11 22 33 44 55");
   std::ostringstream output;

   Argv a({"--value=10"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("Live value count exceeded") != std::string::npos);
}

static void TestStutterTrace()
{
   std::istringstream input("1/21/21/31/3---");
   std::ostringstream output;

   Argv a({"--trace"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("NumberSub") != std::string::npos);
   assert(output.str().find("stack[0]=[1/6]") != std::string::npos);
}

static void TestStutterPrint()
{
   std::istringstream input(R"(
11
22
+++

4455+++
+++
)");
   std::ostringstream output;

   Argv a({"--stutter", "--strip"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "1122+++4455+++ +++\n");
}

static void TestStutterColor()
{
   std::istringstream input(R"(
11
22
+++

4455+++
+++
)");
   std::ostringstream output;

   Argv a({"--color"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("m1\x1b") != std::string::npos);
   assert(output.str().find("m++\x1b") != std::string::npos);
}

static void TestFluentRun()
{
   std::istringstream input(R"(
1
2
+!

4 5 +!
+!
)");
   std::ostringstream output;

   Argv a({"--fluent"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "12");
}

static void TestFluentRunBlock()
{
   std::istringstream input(R"(
1
2
+!

4 5 +!
+!
)");
   std::ostringstream output;

   Argv a({"--fluent", "--run-block"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "3\n9\n");
}

static void TestFluentRunLine()
{
   std::istringstream input(R"(
1
2
+!

4 5 +!
+!
)");
   std::ostringstream output;

   Argv a({"--fluent", "--run-line"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "1\n2\n9\n");
}

static void TestFluentRunMaxSteps()
{
   std::istringstream input("1 2 3");
   std::ostringstream output;

   Argv a({"--fluent", "--steps=2"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("Step count exceeded") != std::string::npos);
   assert(output.str().find("12") != std::string::npos);
   assert(output.str().find("123") == std::string::npos);
}

static void TestFluentRunMaxValues()
{
   std::istringstream input("1 2 3 4 5 6 7 8 9 0 1 2 3 4 5");
   std::ostringstream output;

   Argv a({"--fluent", "--values=10"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("Live value count exceeded") != std::string::npos);
}

static void TestFluentTrace()
{
   std::istringstream input("1/2 1/3 -!");
   std::ostringstream output;

   Argv a({"--fluent", "--trace"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("NumberSub") != std::string::npos);
   assert(output.str().find("stack[0]=[1/6]") != std::string::npos);
}

static void TestFluentPrint()
{
   std::istringstream input(R"(
1
2
+!

4 5 +!
+!
)");
   std::ostringstream output;

   Argv a({"--fluent", "--strip"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() == "1 2 +! 4 5 +! +!\n");
}

static void TestFluentPrettyPrint()
{
   std::istringstream input(R"(
1122{{{33!!44!!{{{556677}}};}}}
)");
   std::ostringstream output;

   Argv a({"--stutter", "--pretty-print-fluent"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str() ==
          "1 2\n"
          "{!\n"
          "\t3 !\n"
          "\t4 !\n"
          "\t{!\n"
          "\t\t5 6 7\n"
          "\t}!\n"
          "}!\n");
}

static void TestFluentColor()
{
   std::istringstream input(R"(
1
2
+!

4 5 +!
+!
)");
   std::ostringstream output;

   Argv a({"--fluent", "--color"});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
   assert(output.str().find("m1\x1b") != std::string::npos);
   assert(output.str().find("m!\x1b") != std::string::npos);
}

static void TestFluentSamplePrograms()
{
   using TestCase = struct
   {
      const char *input;
      const char *output;
   };
   static const TestCase kProgram[] =
   {
      {"", ""},
      {"1 2 +!", "3"},
      {"1! 1 +! 1 )! 1!", "2"},
      {"! a )! 2 {! 1 $~ a }! a!", "12"},
      {"0 true false ?!", "false"},
      {"1 true false ?!", "true"},
      {"true false +0 3 1 @&! ?!", "false"},
      {"true false {} 3 1 @&! ?!", "true"},
      {"true T )! false F )! 1 T F ?!", "T"},
      {"true T )! false F )! 1 T F ?!!", "true"},
      {"true T )! false F )! 0 T F ?!", "F"},
      {"true T )! false F )! 0 T F ?!!", "false"},
      {"1 {! true }! {! false }! ?!!", "true"},
      {"0 {! true }! {! false }! ?!!", "false"},
      {"1 {! }! {! false }! ?!!", ""},
      {"1 ` {! false }! ?!!", ""},
      {"0 {! true }! {! }! ?!!", ""},
      {"0 {! true }! ` ?!!", ""},
      {"applied x )!    !    a )! {! x a }! !!", "applied"},
      {"applied x )! {! ! }! a )! {! x a }! !!", "xa"},
   };

   Argv a({"--fluent", "--steps=100", "--values=100"});
   int mismatched_output = 0;
   for(int i = 0; i < static_cast<int>(sizeof(kProgram) / sizeof(TestCase));
       i++)
   {
      std::istringstream input(kProgram[i].input);
      std::ostringstream output;
      assert(Main(a.argc, a.argv.get(), input, output) == 0);
      if( output.str() != kProgram[i].output )
      {
         printf("kProgram[%d]:\n", i);

         // Retry in trace mode.
         std::istringstream t_input(kProgram[i].input);
         Argv t({"--fluent", "--steps=100", "--values=100", "--trace"});
         Main(t.argc, t.argv.get(), t_input, std::cout);

         printf("input = %s\n"
                "expected output = %s\n"
                "actual output   = %s\n",
                kProgram[i].input,
                kProgram[i].output,
                output.str().c_str());
         mismatched_output++;
      }
   }
   assert(mismatched_output == 0);
}

static void TestFileOpenSuccess(const char *test_data_file)
{
   std::istringstream input;
   std::ostringstream output;
   Argv a({"--fluent", "--color", test_data_file});
   assert(Main(a.argc, a.argv.get(), input, output) == 0);
}

static void TestFileOpenFailure()
{
   std::istringstream input;
   std::ostringstream output;
   Argv a({"--fluent", "--color", "NO_SUCH_FILE"});
   assert(Main(a.argc, a.argv.get(), input, output) != 0);
   assert(output.str().find("Failed to open") != std::string::npos);
}

}  // namespace
}  // namespace stutter

int main(int argc, char **argv)
{
   stutter::TestInitOptions();
   stutter::TestHelpText();
   stutter::TestStutterRun();
   stutter::TestStutterRunBlock();
   stutter::TestStutterRunLine();
   stutter::TestStutterRunMaxSteps();
   stutter::TestStutterRunMaxValues();
   stutter::TestStutterTrace();
   stutter::TestStutterPrint();
   stutter::TestStutterColor();
   stutter::TestFluentRun();
   stutter::TestFluentRunBlock();
   stutter::TestFluentRunLine();
   stutter::TestFluentRunMaxSteps();
   stutter::TestFluentRunMaxValues();
   stutter::TestFluentTrace();
   stutter::TestFluentPrint();
   stutter::TestFluentPrettyPrint();
   stutter::TestFluentColor();
   stutter::TestFluentSamplePrograms();

   // For tests that involve reading files, we will use the test executable
   // itself since it's guaranteed to exist and readable.  This works
   // because our parser accepts arbitrary byte streams, and we use the
   // "--color" mode to make sure we aren't executing random bytes.
   assert(argc > 0);
   stutter::TestFileOpenSuccess(argv[0]);
   stutter::TestFileOpenFailure();
   return 0;
}

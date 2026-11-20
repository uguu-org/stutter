#include"runner.h"

#include<assert.h>
#include<stdlib.h>
#include<fstream>
#include<iostream>
#include<string>
#include<unordered_map>
#include<variant>

#include"common.h"
#include"handler.h"
#include"printer.h"

namespace stutter {
namespace {

// Numeric command line options.
enum class NumericOption { Steps, Values, Width };

// Numeric command line parse result.
enum class NumericOptionStatus { OK, Skipped, MissingArg, InvalidArg };

// Set a single numeric option and return parse status.
static NumericOptionStatus SetNumericOption(NumericOption field,
                                            const char *value,
                                            ProgramOptions *options)
{
   switch( field )
   {
      case NumericOption::Steps:
         options->max_steps = atoi(value);
         return NumericOptionStatus::OK;
      case NumericOption::Values:
         options->max_values = atoi(value);
         return options->max_values > 0 ? NumericOptionStatus::OK
                                        : NumericOptionStatus::InvalidArg;
      case NumericOption::Width:
         options->width = atoi(value);
         return options->width > 0 ? NumericOptionStatus::OK
                                   : NumericOptionStatus::InvalidArg;
   }
   UNREACHABLE();
}

// Optionally parse and set a numeric option.
static NumericOptionStatus ParseNumericOption(int argc,
                                              char **argv,
                                              std::string_view input_flag,
                                              std::string_view expected_flag,
                                              NumericOption field,
                                              int *i,
                                              ProgramOptions *options)
{
   if( input_flag.substr(0, expected_flag.size()) != expected_flag )
      return NumericOptionStatus::Skipped;
   if( const size_t e = input_flag.find('='); e != std::string_view::npos )
      return SetNumericOption(field, argv[*i] + e + 1, options);
   if( (*i) + 1 < argc )
      return SetNumericOption(field, argv[++*i], options);
   return NumericOptionStatus::MissingArg;
}

class Runner
{
public:
   Runner() = delete;

   // Initialize built-ins.
   Runner(const ProgramOptions &options, std::istream *i, std::ostream *o);

   // Load and run input.  Caller maintains ownership of "input".
   void Run(Parser *input);

   // Flush evaluation stack.
   void Flush(bool append_newline);

   // Write evaluation stack with indices.
   void DebugFlush();

private:
   // Evaluation environment.
   Env env_;

   // Maximum number of steps to run.
   const int max_steps_;

   // Maximum number of live values.
   const int max_values_;

   // If true, output instruction info before running them.
   const bool show_trace_;
};

// Show version string.
static void ShowVersion(std::ostream &output)
{
   output << "Stutter 1.01\n";
}

// Show command line help.
static void ShowHelp(std::ostream &output)
{
   ShowVersion(output);
   output << R"(
Usage:

   stutter [flags] [program files]

   All command line arguments are optional.  If no program files are
   specified, stdin is used.

Language options:

   --stutter

      Select "Stutter" dialect (default).

      + Line-based parser, newlines are never matched in tokens.
      + Replication-based tokenizer: double text are interpreted as nouns,
        triple text are interpreted as verbs.

   -f or --fluent

      Select "Fluent" dialect (alternative).

      + Line-based parser, newlines are never matched in tokens.
      + Whitespace-based tokenizer: tokens are separated by whitespaces,
        except text that are enclosed in single or double quotes.
      + Backslash causes next character to be interpreted literally, except
        newlines.
      + Nonempty tokens with trailing "!" (but not trailing "\!") are
        interpreted as verbs, other tokens are interpreted as nouns.
      + Lines beginning with '#' (plus leading spaces) are silently ignored.
        '#' in other places are handled like regular tokens.

Mode options:

   -r or --run

      Set operation mode to run input programs.  This is the default
      operation mode.

      Programs are interpreted line by line, and stack is flushed to
      stdout on exit.

   -i or --run-block

      Similar to --run, but stack is flushed on seeing two consecutive
      newlines from input, with an extra newline appended to output.
      This is intended for interactive use.

   -l or --run-line

      Similar to --run, but stack is flushed after every newline from
      input, with an extra newline appended to output.  This is
      intended for interactive use.

   -t or --trace

      Similar to --run, but output extra debugging information before
      and after executing each instruction.  Also, write leftover stack
      with stack indices at the end of program.

   -n {number} or --steps {number}

      For "--run" and "--trace", stop running after reaching this many
      steps.  Default is unlimited.

   -m {number} or --values {number}

      Stop running if program has more than this many values are live.
      Default is 640K.

   -ps or --print-stutter

      Output Stutter program that is functionally equivalent to the
      input program.

   -pf or --print-fluent

      Output Fluent program that is functionally equivalent to the
      input program.

   -ppf or --pretty-print-fluent

      Same as --print-fluent, but also add extra indentations and
      newlines to improve readability.

   -s or --strip

      Strip text that aren't parsed as tokens from input, and write
      updated program to stdout.  This is identical to specifying
      "--stutter --print-stutter" or "--fluent --print-fluent".

   -w {number} or --width {number}

      For "--print-stutter", "--print-fluent", "--pretty-print-fluent",
      and "--strip", try to limit of output bytes per line to this
      number.  Default is 80.

   -c or --color

      Print original program to stdout, with ANSI escape codes
      inserted to show parser state.  This doesn't quite work if the
      original source code already contain ANSI escape codes or other
      binary data, since original text will be copied as-is and may
      interfere with the newly inserted ANSI codes.

   -h or --help

      Output command line help and exit.

   -v or --version

      Output version information and exit.
)";
}

// Create parser based on language mode.
static Parser *NewParser(const ProgramOptions &options, std::istream &input)
{
   switch( options.language_mode )
   {
      case ProgramOptions::LanguageMode::Stutter:
         return new StutterParser(input);
      case ProgramOptions::LanguageMode::Fluent:
         return new FluentParser(input);
   }
   UNREACHABLE();
}

// Run syntax coloring operation.
template<class Colorizer>
static void PerformSyntaxColoring(Parser *parser, std::ostream &output)
{
   Colorizer colorizer(output);
   parser->set_comment_handler(
      [&colorizer](std::string_view comment)
      {
         colorizer.HandleComment(comment);
      });
   parser->set_token_handler(
      [&colorizer](std::string_view lexeme,
                   std::string_view token,
                   Parser::TokenType type)
      {
         colorizer.HandleToken(lexeme, token, type);
      });

   while( parser->Next().type != Parser::TokenType::End )
      continue;
}

// Run user-specified operation with an initialized parser.
static void PerformOperation(const ProgramOptions &options,
                             Runner *runner,
                             Printer *printer,
                             Parser *parser,
                             std::ostream &output)
{
   assert(runner == nullptr || printer == nullptr);

   std::unique_ptr<Parser> owned_parser(parser);
   switch( options.operation_mode )
   {
      case ProgramOptions::OperationMode::Run:
      case ProgramOptions::OperationMode::Trace:
         assert(runner != nullptr);
         runner->Run(parser);
         return;

      case ProgramOptions::OperationMode::RunBlock:
         assert(runner != nullptr);
         {
            FlushAfterEveryParagraph handler(
               [&runner]() { runner->Flush(true); });
            parser->set_comment_handler(
               [&handler](std::string_view comment)
               {
                  handler.HandleComment(comment);
               });
            parser->set_token_handler(
               [&handler](std::string_view, std::string_view, Parser::TokenType)
               {
                  handler.HandleToken();
               });
            runner->Run(parser);
         }
         return;

      case ProgramOptions::OperationMode::RunLine:
         assert(runner != nullptr);
         {
            FlushAfterEveryLine handler(
               [&runner]() { runner->Flush(true); });
            parser->set_comment_handler(
               [&handler](std::string_view comment)
               {
                  handler.HandleComment(comment);
               });
            runner->Run(parser);
         }
         return;

      case ProgramOptions::OperationMode::PrintStutter:
      case ProgramOptions::OperationMode::PrintFluent:
      case ProgramOptions::OperationMode::PrettyPrintFluent:
         assert(printer != nullptr);
         printer->Process(owned_parser.release());
         return;

      case ProgramOptions::OperationMode::Color:
         switch( options.language_mode )
         {
            case ProgramOptions::LanguageMode::Stutter:
               PerformSyntaxColoring<StutterColor>(parser, output);
               return;
            case ProgramOptions::LanguageMode::Fluent:
               PerformSyntaxColoring<FluentColor>(parser, output);
               return;
         }
         UNREACHABLE();

      case ProgramOptions::OperationMode::Strip:
      case ProgramOptions::OperationMode::Help:
      case ProgramOptions::OperationMode::Version:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Open and process a single input file.  Returns false on error.
static bool ProcessSource(const ProgramOptions &options,
                          const std::string &source,
                          Runner *runner,
                          Printer *printer,
                          std::istream &input,
                          std::ostream &output)
{
   assert(runner == nullptr || printer == nullptr);
   if( source == "-" )
   {
      PerformOperation(
         options, runner, printer, NewParser(options, input), output);
   }
   else
   {
      std::ifstream input_file;
      input_file.open(source, std::ios::binary);
      if( !input_file.is_open() )
      {
         output << "Failed to open " << source << '\n';
         return false;
      }
      PerformOperation(
         options, runner, printer, NewParser(options, input_file), output);
      input_file.close();
   }
   return true;
}

}  // namespace

// Initialize options from command line.
ProgramOptions *ProgramOptions::Init(int argc, char **argv, std::ostream &error)
{
   using SetMode = std::variant<ProgramOptions::LanguageMode,
                                ProgramOptions::OperationMode>;
   using FlagToMode = std::unordered_map<std::string_view, SetMode>;

   // Table of flag names to option settings.  The flags below are listed
   // with two leading dashes, but actually we accept either 1 or 2 leading
   // dashes for any command line flag.
   static const FlagToMode kFlagTable =
   {
      // There is no short flag name for "--stutter".  This is so that
      // we can use "-s" as the short flag name for "--strip".
      {"--stutter",       ProgramOptions::LanguageMode::Stutter},
      {"--f",             ProgramOptions::LanguageMode::Fluent},
      {"--fluent",        ProgramOptions::LanguageMode::Fluent},
      {"--r",             ProgramOptions::OperationMode::Run},
      {"--run",           ProgramOptions::OperationMode::Run},
      {"--i",             ProgramOptions::OperationMode::RunBlock},
      {"--run-block",     ProgramOptions::OperationMode::RunBlock},
      {"--run_block",     ProgramOptions::OperationMode::RunBlock},
      {"--l",             ProgramOptions::OperationMode::RunLine},
      {"--run-line",      ProgramOptions::OperationMode::RunLine},
      {"--run_line",      ProgramOptions::OperationMode::RunLine},
      {"--t",             ProgramOptions::OperationMode::Trace},
      {"--trace",         ProgramOptions::OperationMode::Trace},
      {"--h",             ProgramOptions::OperationMode::Help},
      {"--help",          ProgramOptions::OperationMode::Help},
      {"--v",             ProgramOptions::OperationMode::Version},
      {"--version",       ProgramOptions::OperationMode::Version},
      {"--s",             ProgramOptions::OperationMode::Strip},
      {"--strip",         ProgramOptions::OperationMode::Strip},
      {"--ps",            ProgramOptions::OperationMode::PrintStutter},
      {"--print-stutter", ProgramOptions::OperationMode::PrintStutter},
      {"--print_stutter", ProgramOptions::OperationMode::PrintStutter},
      {"--pf",            ProgramOptions::OperationMode::PrintFluent},
      {"--print-fluent",  ProgramOptions::OperationMode::PrintFluent},
      {"--print_fluent",  ProgramOptions::OperationMode::PrintFluent},
      {"--ppf",           ProgramOptions::OperationMode::PrettyPrintFluent},
      {"--pretty-print-fluent",
       ProgramOptions::OperationMode::PrettyPrintFluent},
      {"--pretty_print_fluent",
       ProgramOptions::OperationMode::PrettyPrintFluent},
      {"--c",             ProgramOptions::OperationMode::Color},
      {"--color",         ProgramOptions::OperationMode::Color},
   };

   // Table of flag prefixes to numeric flags.
   using NumericFlagDefinition = struct
   {
      std::string_view prefix;
      NumericOption field;
   };
   static const NumericFlagDefinition kNumericFlagTable[] =
   {
      {"-n",      NumericOption::Steps},
      {"--n",     NumericOption::Steps},
      {"-step",   NumericOption::Steps},
      {"--step",  NumericOption::Steps},
      {"-m",      NumericOption::Values},
      {"--m",     NumericOption::Values},
      {"-value",  NumericOption::Values},
      {"--value", NumericOption::Values},
      {"-w",      NumericOption::Width},
      {"--w",     NumericOption::Width},
   };

   std::unique_ptr<ProgramOptions> options(new ProgramOptions());

   bool parse_flags = true;
   for(int i = 1; i < argc; i++)
   {
      const std::string_view a(argv[i]);
      if( !parse_flags || a.front() != '-' )
      {
         options->program_files.push_back(std::string(a));
         continue;
      }

      // Stop interpreting arguments as flags after seeing "--".
      if( a == "--" )
      {
         parse_flags = false;
         continue;
      }

      // Parse flags for changing program modes.
      FlagToMode::const_iterator f = kFlagTable.find(a);
      if( f == kFlagTable.end() )
         f = kFlagTable.find("-" + std::string(a));
      if( f != kFlagTable.end() )
      {
         if( std::holds_alternative<ProgramOptions::LanguageMode>(f->second) )
         {
            options->language_mode =
               std::get<ProgramOptions::LanguageMode>(f->second);
         }
         else
         {
            options->operation_mode =
               std::get<ProgramOptions::OperationMode>(f->second);
         }
         continue;
      }

      // Parse numeric options.
      bool parsed_numeric_flag = false;
      for(size_t j = 0;
          j < sizeof(kNumericFlagTable) / sizeof(NumericFlagDefinition);
          j++)
      {
         switch( ParseNumericOption(argc, argv, a,
                                    kNumericFlagTable[j].prefix,
                                    kNumericFlagTable[j].field,
                                    &i,
                                    options.get()) )
         {
            case NumericOptionStatus::OK:
               parsed_numeric_flag = true;
               break;
            case NumericOptionStatus::Skipped:
               continue;
            case NumericOptionStatus::MissingArg:
               error << a << " requires integer argument\n";
               return nullptr;
            case NumericOptionStatus::InvalidArg:
               error << "Invalid argument for " << a << '\n';
               return nullptr;
         }
      }
      if( parsed_numeric_flag )
         continue;

      error << "Unrecognized flag " << a << '\n';
      return nullptr;
   }

   // If no program files are specified, add "-" to mean read from stdin.
   // This means if there is already a file named "-", we would just
   // ignore it, even if user specified "-- -" on the command line.
   // Many tools seem to behave this way.
   if( options->program_files.empty() )
      options->program_files.push_back("-");

   // Translate strip mode.
   if( options->operation_mode == ProgramOptions::OperationMode::Strip )
   {
      switch( options->language_mode )
      {
         case ProgramOptions::LanguageMode::Stutter:
            options->operation_mode =
               ProgramOptions::OperationMode::PrintStutter;
            break;
         case ProgramOptions::LanguageMode::Fluent:
            options->operation_mode =
               ProgramOptions::OperationMode::PrintFluent;
            break;
      }
   }

   return options.release();
}

// Initialize built-ins.
Runner::Runner(const ProgramOptions &options, std::istream *i, std::ostream *o)
   : env_(i, o),
     max_steps_(options.max_steps),
     max_values_(options.max_values),
     show_trace_(options.operation_mode == ProgramOptions::OperationMode::Trace)
{
   InitBuiltins(&(env_.builtins));
}

// Load and run input.
void Runner::Run(Parser *parser)
{
   for(;;)
   {
      // Check limits before running any instructions.  This is so that if
      // a user set any limits to zero, the program will not start at all.
      if( max_steps_ >= 0 && env_.steps >= max_steps_ )
      {
         *(env_.output) << "\nStep count exceeded: " << env_.steps
                        << " (Current setting: --steps=" << max_steps_
                        << ")\n";
         return;
      }
      if( Value::GetLiveValueCount() > max_values_ )
      {
         *(env_.output) << "\nLive value count exceeded: "
                        << Value::GetLiveValueCount()
                        << " (Current setting: --values=" << max_values_
                        << ")\n";
         return;
      }

      if( env_.instructions.empty() )
      {
         Parser::Token token = parser->Next();
         switch( token.type )
         {
            case Parser::TokenType::Noun:
               env_.instructions.push_back(
                  std::make_pair(Value::NewScalar(token.token),
                                 InstructionType::Noun));
               env_.instructions.back().first->SetSourceLocation(token.line,
                                                                 token.column);
               break;
            case Parser::TokenType::Verb:
               env_.instructions.push_back(
                  std::make_pair(Value::NewScalar(token.token),
                                 InstructionType::Verb));
               env_.instructions.back().first->SetSourceLocation(token.line,
                                                                 token.column);
               break;
            case Parser::TokenType::End:
               return;
         }
      }
      assert(!env_.instructions.empty());

      if( show_trace_ )
      {
         PreviewStep(&env_);
         Step(&env_);
         ReviewStep(&env_);
      }
      else
      {
         Step(&env_);
      }
   }
}

// Flush evaluation stack.
void Runner::Flush(bool append_newline)
{
   if( env_.stack.Empty() )
      return;
   for(const RefValue &v : *(env_.stack.mutable_stack()))
      *(env_.output) << v->AsString();
   env_.stack.mutable_stack()->clear();
   if( append_newline )
      *(env_.output) << '\n';
}

// Write evaluation stack with indices.
void Runner::DebugFlush()
{
   for(int i = 0; i < env_.stack.Size(); i++)
   {
      *(env_.output) << "stack[" << i << "]=[";
      RefValue value = env_.stack.Get(env_.stack.Size() - i - 1);
      DebugValue(*(env_.output), value);
      *(env_.output) << "]\n";
   }
}

// Alternative main.
int Main(int argc, char **argv, std::istream &input, std::ostream &output)
{
   // Parse command line options.
   std::unique_ptr<ProgramOptions> options(
      ProgramOptions::Init(argc, argv, output));
   if( options == nullptr )
      return 1;

   // Handle informational modes.
   if( options->operation_mode == ProgramOptions::OperationMode::Help )
   {
      ShowHelp(output);
      return 0;
   }
   if( options->operation_mode == ProgramOptions::OperationMode::Version )
   {
      ShowVersion(output);
      return 0;
   }

   // Create states for run/print modes.  These states are shared across
   // multiple input files.
   std::unique_ptr<Runner> runner;
   std::unique_ptr<Printer> printer;
   switch( options->operation_mode )
   {
      case ProgramOptions::OperationMode::Run:
      case ProgramOptions::OperationMode::RunBlock:
      case ProgramOptions::OperationMode::RunLine:
      case ProgramOptions::OperationMode::Trace:
         runner.reset(new Runner(*options, &input, &output));
         break;

      case ProgramOptions::OperationMode::PrintStutter:
         printer.reset(new StutterPrinter(options->width, output));
         break;

      case ProgramOptions::OperationMode::PrintFluent:
         printer.reset(new FluentPrinter(options->width, output));
         break;

      case ProgramOptions::OperationMode::PrettyPrintFluent:
         printer.reset(new FluentPrettyPrinter(options->width, output));
         break;

      case ProgramOptions::OperationMode::Color:
         break;

      case ProgramOptions::OperationMode::Help:
      case ProgramOptions::OperationMode::Version:
      case ProgramOptions::OperationMode::Strip:
         UNREACHABLE();
   }

   // Process each input file.
   for(const std::string &source : options->program_files)
   {
      if( !ProcessSource(
             *options, source, runner.get(), printer.get(), input, output) )
      {
         return 1;
      }
   }
   if( options->operation_mode == ProgramOptions::OperationMode::Run )
   {
      runner->Flush(false);
   }
   else if( options->operation_mode == ProgramOptions::OperationMode::Trace )
   {
      runner->DebugFlush();
   }
   return 0;
}

}  // namespace stutter

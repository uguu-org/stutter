// Source printer/rewriters.
//
// This is used to support --print-stutter, --print-fluent, and
// --pretty-print-fluent modes.

#ifndef PRINTER_H_
#define PRINTER_H_

#include<memory>
#include<string>
#include<string_view>
#include<utility>
#include<vector>

#include"builtins.h"
#include"parser.h"

namespace stutter {

// Wrapper around a Parser, takes all (noun, apply verb) token pairs and
// return them as a single verb token instead.
//
// This is needed since the printers may split verbs into noun-apply
// pairs due to size considerations, and we want to consider those
// pairs as a single unit when we rewrite the input stream to try to
// reverse that split.
//
// This class is derived from Parser, but note that the handler
// functions in the Parser base class should not be set, since the
// calls will likely happen out of order.
class FuseVerbs : public Parser {
public:
   // Takes ownership of parser.
   explicit FuseVerbs(Parser *parser);

   Token Next() final;

private:
   // Check is a token is an apply verb.
   bool IsApply(const std::string &t) const;

   // Wrapped parser.
   std::unique_ptr<Parser> parser_;

   // Buffered token.  If buffer is empty, token type will be "End".
   Token buffer_;

   // Map of builtin functions.
   BuiltinMap builtins_;
};

class Printer
{
public:
   // Always end output with a newline.
   virtual ~Printer()
   {
      if( column_ > 0 )
         output_ << '\n';
   }

   // Consume tokens from "parser" and output code to output_.
   // Takes ownership of "parser".
   virtual void Process(Parser *parser) = 0;

protected:
   Printer(int width, std::ostream &output)
      : width_(width), column_(0), output_(output) {}

   // Output width.
   //
   // This is measured in number of bytes, so it only matches the
   // display width if all characters are one-cell wide.  Doing it
   // properly will require parsing terminal control codes and UTF-8
   // characters, plus some dependency on internationalization
   // libraries that changes every so often.  The most practical thing
   // to do is to not go down that slippery slope at all and document
   // that "width" only counts bytes, which is what we have done.
   const int width_;

   // Current output column position.
   int column_;

   // Output stream.
   std::ostream &output_;
};

class StutterPrinter : public Printer
{
public:
   StutterPrinter(int width, std::ostream &output);
   void Process(Parser *parser) final;

private:
   void ProcessNoun(const std::string &token);
   void ProcessVerb(const std::string &token);

   // Check if new piece of text will not disturb existing tokenization state.
   bool SafeToAppend(const std::string &text) const;

   // Output a single string.
   void OutputText(const std::string &text);

   // Apply verb.
   const std::string apply_expr_;

   // Pre-built expression that evaluates to empty string.
   const std::pair<std::string, std::string> empty_string_expr_;

   // Currently printed line.
   std::string current_line_;

   // Tokenization state of current_line_.
   //
   // Because Stutter works by matching the longest repeated string,
   // appending more strings to the same line may change tokenization.
   // We keep track of current parsing state for all the incomplete
   // lines, and insert separators before outputting a token that would
   // disturb existing tokenization.
   std::vector<int> current_parse_;
};

class FluentPrinter : public Printer
{
public:
   FluentPrinter(int width, std::ostream &output) : Printer(width, output) {}
   void Process(Parser *parser) final;
};

class FluentPrettyPrinter : public Printer
{
public:
   FluentPrettyPrinter(int width, std::ostream &output);
   void Process(Parser *parser) final;

private:
   // Output leading indentation.
   void OutputIndent();

   // Function names.
   const std::string_view apply_;

   // Indentation level.
   int indent_;
};

}  // namespace stutter

#endif  // PRINTER_H_

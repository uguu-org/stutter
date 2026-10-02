#include"printer.h"

#include<assert.h>
#include<array>
#include<sstream>

#include"common.h"

namespace stutter {
namespace {

// Generate code used to express apply function as a verb.
static std::string StutterApplyExpr()
{
   const std::string_view apply = LookupBuiltinName(Builtin::Apply);
   std::string r;
   r.reserve(apply.size() * 3);
   for(int i = 0; i < 3; i++)
      r.append(apply);
   return r;
}

// Generate code used to express empty string as a noun.
static std::pair<std::string, std::string> StutterEmptyStringExpr()
{
   // The first token can be anything that does not convert to a
   // number, and is different from the NumberToBigEndianBytes
   // function.  Single quotes is chosen here for aesthetics.
   const std::string_view op =
      LookupBuiltinName(Builtin::NumberToBigEndianBytes);
   assert(op != "'");
   std::string a = "''";

   // The second token converts the first to an empty string.
   std::string b;
   b.reserve(op.size() * 3);
   b.append(op);
   b.append(op);
   b.append(op);
   return std::make_pair(a, b);
}

// Tokenize a single line and return a list of lexeme lengths.
static std::vector<int> StutterTokenizeLine(const std::string &line)
{
   std::istringstream input(line);
   StutterParser parser(input);
   std::vector<int> lexeme_lengths;
   parser.set_comment_handler(
      [&lexeme_lengths](std::string_view t)
      {
         lexeme_lengths.push_back(static_cast<int>(t.size()));
      });
   parser.set_token_handler(
      [&lexeme_lengths](std::string_view t, std::string_view, Parser::TokenType)
      {
         lexeme_lengths.push_back(static_cast<int>(t.size()));
      });
   while( parser.Next().type != Parser::TokenType::End )
      continue;
   return lexeme_lengths;
}

// Confirm that a triple token will tokenize as a verb and not a noun.
static bool StutterWillParseAsVerb(const std::string &token)
{
   const std::string line = token + token + token;
   std::istringstream input(line);
   StutterParser parser(input);
   const Parser::Token t = parser.Next();
   return t.type == Parser::TokenType::Verb && t.token == token;
}

// Find a character that is not found in either of the input strings.
// Returns newline if all else fails.
static char StutterFindSeparator(const std::string &a, const std::string &b)
{
   // Find all characters that are used.
   std::array<bool, 256> used{};
   for(char c : a)
      used[c & 0xff] = true;
   for(char c : b)
      used[c & 0xff] = true;

   // Look for a printable character that is unused among the two
   // strings.  The list below is sorted with some personal aesthetic
   // preference but is otherwise arbitrary.
   static constexpr std::string_view kPrintable =
      R"( _;,.~`'"#$@:?!=+-*%^&|/\<>()[]{}0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ)";
   for(char c : kPrintable)
   {
      if( !used[c & 0xff] )
         return c;
   }

   // Fallback on newline.
   return '\n';
}

// Encode a single string and append output to "output", escaping
// the selected subset of characters.
static void FluentEscapeString(const std::string_view escape,
                               const std::string_view input,
                               std::string *output)
{
   for(char c : input)
   {
      if( escape.find(c) != std::string_view::npos )
         output->push_back('\\');
      output->push_back(c);
   }
}

// Encode token as a Fluent code string.
std::string FluentEncode(const Parser::Token &t)
{
   // Special case for empty strings.
   if( t.token.empty() )
   {
      switch( t.type )
      {
         case Parser::TokenType::Noun: return "\"\"";
         case Parser::TokenType::Verb: return "\"\"!";
         case Parser::TokenType::End: UNREACHABLE();
      }
      UNREACHABLE();
   }

   // Start with unquoted encoding, escaping quotes and spaces.
   assert(t.token.find('\n') == std::string::npos);
   std::string r;
   FluentEscapeString(" \f\r\t\v\\\'\"", t.token, &r);

   // Try double quote encoding, replacing "r" if it's shorter.
   std::string s = "\"";
   FluentEscapeString("\\\"", t.token, &s);
   s.push_back('"');
   if( r.size() > s.size() )
      r.swap(s);

   // Try single quote encoding, replacing "r" if it's shorter.
   s = "'";
   FluentEscapeString("\\\'", t.token, &s);
   s.push_back('\'');
   if( r.size() > s.size() )
      r.swap(s);

   // Add suffix for verbs.
   assert(!r.empty());
   switch( t.type )
   {
      case Parser::TokenType::Noun:
         // Need to escape trailing '!' if the noun ends in a '!', but we
         // make a special case for when the whole noun is just "!".  This
         // is possible since the parser will interpret a "!" as a noun of
         // "!" (as opposed to a verb of empty string).
         if( r.back() == '!' && r != "!" )
         {
            r.back() = '\\';
            r.push_back('!');
         }
         return r;

      case Parser::TokenType::Verb:
         r.push_back('!');
         return r;

      case Parser::TokenType::End:
         UNREACHABLE();
   }
   UNREACHABLE();
}

}  // namespace

//////////////////////////////////////////////////////////////////////

// Initialize builtins.
FuseVerbs::FuseVerbs(Parser *parser)
   : parser_(parser), buffer_{Parser::TokenType::End, "", 0, 0}
{
   InitBuiltins(&builtins_);
}

// Return next token.
Parser::Token FuseVerbs::Next()
{
   Token t = parser_->Next();
   switch( t.type )
   {
      case TokenType::Noun:
         if( buffer_.type != TokenType::End )
         {
            // Buffer the current noun, and return the previously
            // buffered token.
            std::swap(buffer_, t);
            return t;
         }

         // Buffer the current noun for now, and look one token ahead
         // to see if we can return the buffered noun.
         std::swap(buffer_, t);
         return Next();

      case TokenType::Verb:
         switch( buffer_.type )
         {
            case TokenType::Noun:
               if( IsApply(t.token) )
               {
                  // Return buffered noun as a verb, and clear buffer.
                  t.token.swap(buffer_.token);
                  buffer_.type = TokenType::End;
                  buffer_.token.clear();
                  return t;
               }
               FALLTHROUGH();

            case TokenType::Verb:
               // Buffer the current verb for now, and return the
               // previously buffered token.
               std::swap(buffer_, t);
               return t;

            case TokenType::End:
               // Return the current token without buffering anything.
               return t;
         }
         UNREACHABLE();

      case TokenType::End:
         // If previously buffered token is available, return that
         // token and set buffered type to "End".
         if( buffer_.type != TokenType::End )
            std::swap(buffer_, t);
         return t;
   }
   UNREACHABLE();
}

// Check is a token is an apply verb.
bool FuseVerbs::IsApply(const std::string &t) const
{
   const BuiltinMap::const_iterator f = builtins_.find(t);
   return f != builtins_.end() && f->second == Builtin::Apply;
}

//////////////////////////////////////////////////////////////////////

// Initialize function names.
StutterPrinter::StutterPrinter(int width, std::ostream &output)
   : Printer(width, output),
     apply_expr_(StutterApplyExpr()),
     empty_string_expr_(StutterEmptyStringExpr())
{
   current_line_.reserve(width_);
}

// Output code in Stutter dialect.
void StutterPrinter::Process(Parser *parser)
{
   std::unique_ptr<Parser> input(new FuseVerbs(parser));

   for(Parser::Token t = input->Next();; t = input->Next())
   {
      switch( t.type )
      {
         case Parser::TokenType::Noun:
            ProcessNoun(t.token);
            continue;
         case Parser::TokenType::Verb:
            ProcessVerb(t.token);
            continue;
         case Parser::TokenType::End:
            return;
      }
      UNREACHABLE();
   }
   UNREACHABLE();
}

// Add a noun to output line.
void StutterPrinter::ProcessNoun(const std::string &token)
{
   if( token.empty() )
   {
      OutputText(empty_string_expr_.first);
      OutputText(empty_string_expr_.second);
   }
   else
   {
      OutputText(token + token);
   }
}

// Add a verb to output line.
void StutterPrinter::ProcessVerb(const std::string &token)
{
   // Special case for empty string.
   if( token.empty() )
   {
      OutputText(empty_string_expr_.first);
      OutputText(empty_string_expr_.second);
      OutputText(apply_expr_);
      return;
   }

   // Prefer encoding verbs by tripling the token if this is shorter.
   if( token.size() * 3 <= token.size() * 2 + apply_expr_.size() &&
       StutterWillParseAsVerb(token) )
   {
      OutputText(token + token + token);
      return;
   }

   OutputText(token + token);
   OutputText(apply_expr_);
}

// Check if new piece of text will not disturb existing tokenization state.
bool StutterPrinter::SafeToAppend(const std::string &text) const
{
   const std::vector<int> r = StutterTokenizeLine(current_line_ + text);
   if( r.size() < current_parse_.size() )
      return false;
   for(size_t i = 0; i < current_parse_.size(); i++)
   {
      if( r[i] != current_parse_[i] )
         return false;
   }
   return true;
}

// Output a single string.
void StutterPrinter::OutputText(const std::string &text)
{
   // Need to verify parsing state if we are appending to a nonempty line.
   if( column_ > 0 )
   {
      const int s = static_cast<int>(text.size());
      if( column_ + s <= width_ )
      {
         if( SafeToAppend(text) )
         {
            output_ << text;
            column_ += s;
            current_line_.append(text);
            current_parse_.push_back(s);
            return;
         }

         // Appending text would break existing parse, try inserting
         // a separator between the two parts.
         //
         // We could avoid this branch entirely and always insert a
         // newline, but we make some effort to try to make better
         // use of the user-specified line width.
         if( column_ + 1 + s <= width_ )
         {
            const char separator = StutterFindSeparator(current_line_, text);
            if( separator != '\n' && SafeToAppend(separator + text) )
            {
               output_ << separator << text;
               column_ += 1 + s;
               current_line_.push_back(separator);
               current_line_.append(text);
               current_parse_.push_back(1);
               current_parse_.push_back(s);
               return;
            }
         }
      }

      // Couldn't fit text at current line due to width or parse
      // constraints.  Either way, output a newline here and print
      // the text on a separate line.
      output_ << '\n';
      column_ = 0;
      current_line_.clear();
      current_parse_.clear();
   }

   // Simple case for when we are at the start of the line.
   assert(column_ == 0);
   output_ << text;
   column_ = static_cast<int>(text.size());
   current_line_ = text;
   current_parse_.push_back(column_);
}

//////////////////////////////////////////////////////////////////////

// Output code in Fluent dialect.
void FluentPrinter::Process(Parser *parser)
{
   std::unique_ptr<Parser> input(new FuseVerbs(parser));

   for(Parser::Token t = input->Next(); t.type != Parser::TokenType::End;
       t = input->Next())
   {
      const std::string s = FluentEncode(t);
      if( column_ > 0 )
      {
         if( column_ + 1 + static_cast<int>(s.size()) <= width_ )
         {
            output_ << ' ';
            column_++;
         }
         else
         {
            output_ << '\n';
            column_ = 0;
         }
      }
      output_ << s;
      column_ += static_cast<int>(s.size());
   }
}

//////////////////////////////////////////////////////////////////////

// Initialize function names.
FluentPrettyPrinter::FluentPrettyPrinter(int width, std::ostream &output)
   : Printer(width, output),
     apply_(LookupBuiltinName(Builtin::Apply)),
     indent_(0)
{
}

// Output code in Fluent dialect, with extra heuristics to insert indents.
void FluentPrettyPrinter::Process(Parser *parser)
{
   std::unique_ptr<Parser> input(new FuseVerbs(parser));

   bool start_of_line = true;
   for(Parser::Token t = input->Next(); t.type != Parser::TokenType::End;
       t = input->Next())
   {
      // Decrease indent before end of every list.
      if( t.type == Parser::TokenType::Verb && t.token == "}" )
      {
         indent_--;
         if( indent_ < 0 )
            indent_ = 0;
      }

      const std::string s = FluentEncode(t);
      if( start_of_line )
      {
         // First token on a line.
         OutputIndent();
         output_ << s;
         column_ += static_cast<int>(s.size());
         start_of_line = false;
      }
      else
      {
         // Subsequent tokens on the same line.  Check if we need to insert
         // a separating space or a separating newline, depending on whether
         // the current token would fit.
         //
         // If current token is the start or end of a list, we always insert
         // a newline.
         if( column_ + 1 + static_cast<int>(s.size()) > width_ ||
             (t.type == Parser::TokenType::Verb &&
              (t.token == "{" || t.token == "}")) )
         {
            output_ << '\n';
            column_ = 0;
            OutputIndent();
         }
         else
         {
            output_ << ' ';
            column_++;
         }
         output_ << s;
         column_ += static_cast<int>(s.size());
      }

      // Insert newline after every verb, and after every "apply" function.
      if( t.type == Parser::TokenType::Verb || t.token == apply_ )
      {
         output_ << '\n';
         column_ = 0;
         start_of_line = true;
      }

      // Increase indent after start of every list.
      if( t.type == Parser::TokenType::Verb && t.token == "{" )
         indent_++;
   }
}

// Output leading indentation.
void FluentPrettyPrinter::OutputIndent()
{
   if( indent_ > 0 )
   {
      output_ << std::string(indent_, '\t');
      column_ += indent_;
   }
}

}  // namespace stutter

// Input wrapper, converting an input stream to tokens.

#ifndef PARSER_H_
#define PARSER_H_

#include<functional>
#include<iostream>
#include<string>
#include<string_view>
#include<utility>

#include"rolling_sum.h"

namespace stutter {

class Parser
{
public:
   enum class TokenType
   {
      Noun,    // A token that should be pushed onto the evaluation stack.
      Verb,    // A token that should be evaluated immediately.
      End      // End of input.
   };

   using Token = struct
   {
      TokenType type;
      std::string token;
      int line, column;
   };

   // (ignored text).
   using CommentHandler = std::function<void(std::string_view)>;

   // (lexeme, token, type).
   using TokenHandler =
      std::function<void(std::string_view, std::string_view, TokenType)>;

   virtual ~Parser() = default;

   // Return next token.
   virtual Token Next() = 0;

   // Set handlers to response to parser events.
   //
   // We only need the tokens for running programs, so the handlers default
   // to just ignore the incoming text.  The reason why we need these extra
   // hooks into parser events is for the debugging tools:
   //
   // - Syntax highlighting needs to be able to reconstruct the original
   //   text, so it needs more than just the tokens.
   //
   // - Interactive modes need to see the newlines in input stream to know
   //   when to flush the running stack.
   //
   // These handlers kind of made the interaction with Parsers inconsistent
   // in the sense that "Next()" is driven by caller, while these handlers
   // are driven by Parser.  A consistent interface might have everything
   // uniformly happening via callbacks, so we would just get rid of
   // "Next()" and run the evaluator via set_token_handler, but that is less
   // convenient for the common case where we just want to run a program.
   void set_token_handler(TokenHandler f) { token_handler_ = f; }
   void set_comment_handler(CommentHandler f) { comment_handler_ = f; }

protected:
   Parser() = default;

   // Lexeme handlers.
   TokenHandler token_handler_ = IgnoreToken;
   CommentHandler comment_handler_ = IgnoreComment;

   // Current token position.
   int line_number_ = 0;
   int column_number_ = 0;

private:
   static void IgnoreComment(std::string_view) {}
   static void IgnoreToken(std::string_view, std::string_view, TokenType) {}
};

// Default parser for the Stutter language:
// - Line-based parser, newlines are invisible.
// - Duplicated text are converted to nouns.
// - Triplicated text are converted to verbs.
// - Non-replicated text are ignored.
class StutterParser : public Parser
{
public:
   explicit StutterParser(std::istream &input) : input_(input) {}
   Token Next() final;

private:
   // Input stream.
   std::istream &input_;

   // Buffered text that has not yet been tokenized.
   std::string buffer_;

   // Cursor into buffer_.  We operate on the cursor instead of the line
   // buffer itself to avoid quadratic behavior from erasing line prefix.
   //
   // This measurably improves performance, but only a little bit, since
   // the cost of processing long strings will be dominated by quadratic
   // behavior from MatchPrefix.
   std::string_view line_;

   // Rolling checksum of line_, used to speed up matching.
   RollingSum checksum_;
};

// Alternative parser:
//
// - Line-based parser, newlines are invisible.
//
// - Lines beginning with '#' (plus leading spaces) are silently ignored.
//   '#' preceded by any non-whitespace character are handled like regular
//   tokens.
//
// - Tokens are separated by whitespaces.
//
// - Text inside matching single or double quotes are preserved, including
//   spaces.  Tokens never cross line boundaries, so any open quoted string
//   will be silently terminated at the end of line, even if the closing
//   quote is not seen.  This means the alternative parser is not more
//   expressive than the main parser with respect to newlines, although
//   Fluent parser can encode empty strings more easily.
//
// - Backslash causes next character to be interpreted literally, except
//   newlines (newlines are always invisible).
//
// - Tokens followed by a trailing "!" (but not a trailing "\!") are
//   interpreted as verbs, other tokens are interpreted as nouns.
//
// The default Stutter language syntax is obviously a joke, but all other
// aspects of the language are fairly practical.  This alternative parser
// exists as a convenience wrapper to exercise the practical parts of the
// language.  Since the main language is called "Stutter", this parser is
// named "Fluent" for contrast.
class FluentParser : public Parser
{
public:
   explicit FluentParser(std::istream &input) : input_(input) {}

   Token Next() final;

private:
   // Input stream.
   std::istream &input_;

   // Buffered text that has not yet been tokenized.
   std::string buffer_;

   // Cursor into buffer_.  We operate on the cursor instead of the line
   // buffer itself to avoid quadratic behavior from erasing line prefix.
   std::string_view line_;

   // True if we have not yet extracted any token from input line.
   bool fresh_line_ = true;

   // True if we saw a newline at the end of the previous line, but
   // haven't sent it to the comment handler yet.
   //
   // Note that if we used a parser to fully consume the input stream, we
   // would never reach the destructor with a newline buffered.  This is
   // because we need to do a read before we would notice the end of
   // input, and we always flush all buffered newlines before doing reads.
   bool buffered_newline_ = false;
};

}  // namespace stutter

#endif // PARSER_H_

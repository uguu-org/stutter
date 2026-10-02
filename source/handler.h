// Parser event handlers.
//
// This is used to support --run-block, --run-line, and --color modes.

#ifndef HANDLER_H_
#define HANDLER_H_

#include<functional>
#include<iostream>
#include<string>
#include<string_view>
#include<unordered_set>
#include<utility>

#include"parser.h"

namespace stutter {

// Call flush function after two consecutive newlines.
class FlushAfterEveryParagraph {
public:
   FlushAfterEveryParagraph(std::function<void()> flush) : flush_(flush) {}

   // Flush at the end, but try to avoid doing redundant flush if we
   // have already done it.
   ~FlushAfterEveryParagraph()
   {
      if( consecutive_newlines_ < 2 )
         flush_();
   }

   // Flush after two consecutive newlines, for use with
   // Parser::set_comment_handler.
   void HandleComment(std::string_view comment);

   // Reset newline counter after every token, for use with
   // Parser::set_token_handler.
   void HandleToken() { consecutive_newlines_ = 0; }

private:
   // Callback to run.
   std::function<void()> flush_;

   // Number of consecutive newlines observed.
   int consecutive_newlines_ = 0;
};

// Call flush function after every newline.
class FlushAfterEveryLine {
public:
   FlushAfterEveryLine(std::function<void()> flush) : flush_(flush) {}
   ~FlushAfterEveryLine() { flush_(); }

   // Flush if there is any newline in input, for use with
   // Parser::set_comment_handler.
   //
   // There is no handler for Parser::set_token_handler, since this class
   // only needs to see the newlines, and tokens never contain newlines.
   void HandleComment(std::string_view comment);

private:
   // Callback to run.
   std::function<void()> flush_;
};

//////////////////////////////////////////////////////////////////////

// Common syntax coloring functions.
class ColorizerBase
{
public:
   virtual ~ColorizerBase();

   // Hooks for Parser's set handler functions.
   void HandleComment(std::string_view comment);
   void HandleToken(
      std::string_view lexeme, std::string_view token, Parser::TokenType type);

protected:
   using ColorAttribute = std::pair<int, int>;

   explicit ColorizerBase(std::ostream &output);

   // Change output color.
   void SetColor(ColorAttribute a);

   // Check if a token is a builtin.
   bool IsBuiltin(std::string_view token) const
   {
      return builtins_.find(std::string(token)) != builtins_.end();
   }

   // Get color and attribute palette from token state.
   std::pair<ColorAttribute, ColorAttribute> GetPalette(
      std::string_view token, Parser::TokenType type) const;

   // Output stream.
   std::ostream &output_;

private:
   // Current color.
   ColorAttribute color_attribute_;

   // Set of builtin functions.
   std::unordered_set<std::string_view> builtins_;
};

// Syntax coloring for Stutter dialect.
class StutterColor : public ColorizerBase
{
public:
   explicit StutterColor(std::ostream &output) : ColorizerBase(output) {}

   void HandleToken(
      std::string_view lexeme, std::string_view token, Parser::TokenType type);
};

// Syntax coloring for Fluent dialect.
class FluentColor : public ColorizerBase
{
public:
   explicit FluentColor(std::ostream &output) : ColorizerBase(output) {}

   void HandleToken(
      std::string_view lexeme, std::string_view token, Parser::TokenType type);
};

}  // namespace stutter

#endif  // HANDLER_H_

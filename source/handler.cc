#include"handler.h"

#include<assert.h>

#include"builtins.h"
#include"common.h"

namespace stutter {
namespace {

// Color indices.
// https://en.wikipedia.org/wiki/ANSI_escape_code#Colors
static constexpr int kResetColor = 0;
static constexpr int kCommentColor = 90;  // Dark gray.

static constexpr int kNounMainColor = 94;  // Blue.
static constexpr int kVerbMainColor = 96;  // Cyan.
static constexpr int kNounBuiltinMainColor = 92;  // Green.
static constexpr int kVerbBuiltinMainColor = 91;  // Red.

static constexpr int kNounAltColor = kNounMainColor - 60;
static constexpr int kVerbAltColor = kVerbMainColor - 60;
static constexpr int kNounBuiltinAltColor = kNounBuiltinMainColor - 60;
static constexpr int kVerbBuiltinAltColor = kVerbBuiltinMainColor - 60;

// Attributes.
//
// Note that underline is used to highlight tokens.  This doesn't look
// as nice as bold in some cases, but it has the benefit of
// highlighting spaces that would otherwise be invisible.
static constexpr int kResetAttribute = 0;
static constexpr int kMainAttribute = 4;  // Underline.
static constexpr int kAltAttribute = kResetAttribute;

}  // namespace

//////////////////////////////////////////////////////////////////////

// Flush after two consecutive newlines.
//
// If we have already flushed once, we don't need to process the rest
// of the comment since comments can not cause any more tokens to be
// added to the stack.  Also, if we have flushed recently, we don't
// need to flush again for this line.  The redundant flush would have
// been harmless, but costs us almost nothing to avoid this function
// call, so might as well.
void FlushAfterEveryParagraph::HandleComment(std::string_view comment)
{
   for(char c : comment)
   {
      // Carriage returns are silently ignored in comments.  This is
      // so that consecutive CR-LF sequences would be recognized as
      // consecutive LF sequences.  We need this to make run-block
      // mode flush properly on MingW.
      //
      // We don't have to worry about silently ignoring syntactically
      // significant CR characters.  If they were important, they
      // would have been handled through other parser paths, and
      // wouldn't end up being passed to the comment handler.
      if( c == '\r' )
         continue;

      if( c != '\n' )
      {
         consecutive_newlines_ = 0;
         continue;
      }
      consecutive_newlines_++;
      if( consecutive_newlines_ < 2 )
         continue;
      if( consecutive_newlines_ > 2 )
         break;
      flush_();
      break;
   }
}

// Flush if there is any newline in input.
//
// If we have already flushed once, we don't need to process the rest
// of the comment since comments can not cause any more tokens to be
// added to the stack.
void FlushAfterEveryLine::HandleComment(std::string_view comment)
{
   for(char c : comment)
   {
      if( c == '\n' )
      {
         flush_();
         break;
      }
   }
}

//////////////////////////////////////////////////////////////////////

// Initialize builtins.
ColorizerBase::ColorizerBase(std::ostream &output)
   : output_(output), color_attribute_(kResetColor, kResetAttribute)
{
   InitBuiltinSet(&builtins_);
}

// Reset color when we are done.
ColorizerBase::~ColorizerBase()
{
   SetColor(std::make_pair(kResetColor, kResetAttribute));
}

// Change output color.
void ColorizerBase::SetColor(ColorAttribute a)
{
   if( color_attribute_ == a )
      return;
   color_attribute_ = a;
   if( a.first == 0 )
      output_ << "\x1b[0m";
   else
      output_ << "\x1b[" << a.second << ';' << a.first << 'm';
}

// Get color and attribute palette from token state.
std::pair<ColorizerBase::ColorAttribute, ColorizerBase::ColorAttribute>
ColorizerBase::GetPalette(std::string_view token, Parser::TokenType type) const
{
   switch( type )
   {
      case Parser::TokenType::Noun:
         return IsBuiltin(token)
            ? std::make_pair(
                 std::make_pair(kNounBuiltinMainColor, kMainAttribute),
                 std::make_pair(kNounBuiltinAltColor, kAltAttribute))
            : std::make_pair(
                 std::make_pair(kNounMainColor, kMainAttribute),
                 std::make_pair(kNounAltColor, kAltAttribute));

      case Parser::TokenType::Verb:
         return IsBuiltin(token)
            ? std::make_pair(
                 std::make_pair(kVerbBuiltinMainColor, kMainAttribute),
                 std::make_pair(kVerbBuiltinAltColor, kAltAttribute))
            : std::make_pair(
                 std::make_pair(kVerbMainColor, kMainAttribute),
                 std::make_pair(kVerbAltColor, kAltAttribute));

      case Parser::TokenType::End:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Output comment text.
void ColorizerBase::HandleComment(std::string_view comment)
{
   for(size_t i = comment.find('\n'); i != std::string_view::npos;
       i = comment.find('\n'))
   {
      // Output comment text.
      if( i > 0 )
      {
         SetColor(std::make_pair(kCommentColor, kResetAttribute));
         output_ << comment.substr(0, i);
         comment.remove_prefix(i);
      }

      // Reset color before each newline.
      SetColor(std::make_pair(kResetColor, kResetAttribute));
      assert(comment.front() == '\n');
      output_ << '\n';
      comment.remove_prefix(1);
   }
   if( !comment.empty() )
   {
      SetColor(std::make_pair(kCommentColor, kResetAttribute));
      output_ << comment;
   }
}

// Output token text.
void StutterColor::HandleToken(
   std::string_view lexeme, std::string_view token, Parser::TokenType type)
{
   assert(lexeme.size() > token.size());
   assert(lexeme.size() % token.size() == 0);
   assert(lexeme.substr(0, token.size()) == token);
   assert(type == Parser::TokenType::Noun || type == Parser::TokenType::Verb);

   const auto [main, alt] = GetPalette(token, type);
   SetColor(main);
   output_ << token;
   SetColor(alt);
   output_ << lexeme.substr(token.size());
}

// Output token text.
void FluentColor::HandleToken(
   std::string_view lexeme, std::string_view token, Parser::TokenType type)
{
   const auto [main, alt] = GetPalette(token, type);

   // Match each token character inside the lexeme.
   for(size_t i = 0, t = 0; i < lexeme.size(); i++, t++)
   {
      // Unconditionally skip first backslash in a backslash+char pair.
      if( lexeme[i] == '\\' )
      {
         SetColor(alt);
         output_ << '\\';
         i++;
      }

      // Output lexeme characters that don't align with token character.
      for(; i < lexeme.size() && lexeme[i] != token[t]; i++)
      {
         SetColor(alt);
         output_ << lexeme[i];
      }

      // Output matched token character.
      if( i < lexeme.size() )
      {
         SetColor(main);
         output_ << lexeme[i];
      }
   }
}

}  // namespace stutter

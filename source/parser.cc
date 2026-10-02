#include"parser.h"

#include<assert.h>
#include<cctype>
#include<vector>

#include"common.h"

namespace stutter {
namespace {

// End of file token.
static const Parser::Token kEndToken = { Parser::TokenType::End, "", 0, 0 };

// (repetition count, prefix length).
using RepeatedPrefix = std::pair<size_t, size_t>;

// Find longest repeated prefix.
static RepeatedPrefix MatchPrefix(const std::string_view line,
                                  const RollingSum &checksum)
{
   // Can't do any matches if string is too short.
   if( line.size() < 2 )
      return std::make_pair(0, 0);

   // Match 1-character tokens.
   size_t max_length2 = line.front() == line[1] ? 1 : 0;
   size_t max_length3 = 0;
   if( line.size() < 3 )
      goto return_matches;
   if( max_length2 != 0 && line.front() == line[2] )
      max_length3 = 1;
   if( line.size() < 4 )
      goto return_matches;

   // Match 2-character tokens.
   if( line[0] == line[2] && line[1] == line[3] )
      max_length2 = 2;
   if( line.size() < 6 )
      goto return_matches;
   if( max_length2 == 2 && line[0] == line[4] && line[1] == line[5] )
      max_length3 = 2;

   // Match 3-character tokens.
   if( line[0] == line[3] && line[1] == line[4] && line[2] == line[5] )
   {
      max_length2 = 3;
      if( line.size() >= 9 &&
          line[0] == line[6] &&
          line[1] == line[7] &&
          line[2] == line[8] )
      {
         max_length3 = 3;
      }
   }
   if( line.size() < 8 )
      goto return_matches;

   // Match tokens that are at least 4-characters long.
   {
      // Look for substrings starting with the same 4 byte sequence by
      // doing unaligned loads of uint32_t and then compare the loaded
      // integers.  Doing it this way is significantly faster than
      // calling string_view::find() with 4 byte needles.
      const uint32_t key = *reinterpret_cast<const uint32_t*>(line.data());
      std::vector<size_t> offsets;
      for(size_t i = 4; i <= line.size() / 2; i++)
      {
         if( key == *reinterpret_cast<const uint32_t*>(line.data() + i) &&
             checksum.Get(0, i) == checksum.Get(i, i) )
         {
            // Found a potential match, but don't do a full substring
            // comparison just yet.  Instead, we will save offset to
            // be verified later.
            offsets.push_back(i);
         }
      }

      // Verify offsets from longest lexeme first.  We do this in
      // reverse order since we don't need to try the shorter matches
      // if we have already found a longer match.
      //
      // Here we are using a reverse iterator to check the indices
      // from back to front.  Another way to implement this is to read
      // "offsets.back()" and call "offsets.pop_back()" at each loop
      // iteration.  Doing it that way avoids one local variable, but
      // appears to run slightly slower.
      std::vector<size_t>::const_reverse_iterator r = offsets.rbegin();
      for(; r != offsets.rend(); ++r)
      {
         const size_t x = *r;
         if( line.substr(4, x - 4) == line.substr(x + 4, x - 4) )
         {
            max_length2 = x;
            if( max_length3 < x &&
                x * 3 <= line.size() &&
                checksum.Get(0, x) == checksum.Get(x * 2, x) &&
                line.substr(0, x) == line.substr(x * 2, x) )
            {
               max_length3 = x;
            }

            // Advance the iterator before breaking out of the loop,
            // so that we can skip one loop iteration in the next loop.
            ++r;
            break;
         }
      }

      // We are sure that we couldn't match a longer noun at this point,
      // but there is still a chance where a shorter verb would consume
      // more lexeme than a longer noun.  We will check just the verbs here.
      for(; r != offsets.rend(); ++r)
      {
         const size_t x = *r;
         if( x < max_length3 || x * 3 <= max_length2 * 2 )
            break;
         if( x * 3 > line.size() )
            continue;
         if( checksum.Get(0, x) == checksum.Get(x * 2, x) &&
             line.substr(0, x) == line.substr(x, x) &&
             line.substr(0, x) == line.substr(x * 2, x) )
         {
            max_length3 = x;
            break;
         }
      }
   }

   return_matches:
   if( max_length2 > 0 )
   {
      // Prefer longer match, or prefer nouns if the match lengths are are
      // equal.  So a string like "======" would be interpreted as a noun of
      // "===", and not a verb of "==".
      //
      // It's done this way for multiple reasons:
      //
      // - "===" is a longer token than "==", and preferring a longer token
      //   adheres to the principle of always matching the longest string.
      //   In essence, we want a language that is guaranteed to match
      //   duplicate words as nouns, and matching verbs would be an
      //   occasional optimization.
      //
      // - To express "==" as a verb, one possible workaround would be to
      //   use the apply function, which would be written as "====!!!" in
      //   the source code.  Thus the preference for nouns would have costed
      //   us just one extra byte (7 bytes total).  In comparison, if the
      //   parser preferred verbs and we really wanted to express "===" as a
      //   noun, the shortest expression would have costed 4-7 extra bytes
      //   (10-13 bytes total).
      //
      // - It's possible to account for most of the inconvenience by naming
      //   the functions to avoid duplicate characters, which then avoids
      //   this parsing ambiguity.
      if( max_length2 * 2 >= max_length3 * 3 )
         return std::make_pair(2, max_length2);
      return std::make_pair(3, max_length3);
   }
   return std::make_pair(0, 0);
}

}  // namespace

// Return next token.
Parser::Token StutterParser::Next()
{
   // Loop until we get a token, or reached end of file.
   for(;;)
   {
      // Populate buffer with next line from input.
      //
      // Input is processed one line at a time, and matching never crosses
      // newline boundaries.  This means tokens never contain newline
      // characters.  But in exchange for this limitation, it makes the
      // parser more efficient because it never needs to buffer more than
      // one line worth of data, and it's more convenient for the user
      // because they can make line-based edits without having to worry
      // about accidental line duplication.
      //
      // Parsing input one line at a time also means end-of-line differences
      // in source code will generally not affect runtime behavior.
      if( line_.empty() )
      {
         buffer_.clear();
         if( !std::getline(input_, buffer_) )
            break;
         buffer_.push_back('\n');
         line_ = buffer_;
         checksum_.Study(line_);
         line_number_++;
         column_number_ = 1;
      }

      // Drop leading characters from line one character at a time until
      // we find a repeated prefix.
      while( !line_.empty() )
      {
         const RepeatedPrefix repeated_prefix = MatchPrefix(line_, checksum_);
         if( repeated_prefix.first > 0 )
         {
            const Token token =
            {
               repeated_prefix.first == 2 ? TokenType::Noun : TokenType::Verb,
               std::string(line_.substr(0, repeated_prefix.second)),
               line_number_,
               column_number_
            };

            const size_t lexeme_length =
               repeated_prefix.first * repeated_prefix.second;
            token_handler_(line_.substr(0, lexeme_length),
                           token.token,
                           token.type);
            line_.remove_prefix(lexeme_length);
            checksum_.RemovePrefix(lexeme_length);
            column_number_ += lexeme_length;
            return token;
         }
         comment_handler_(line_.substr(0, 1));
         line_.remove_prefix(1);
         checksum_.RemovePrefix(1);
         column_number_++;
      }
   }
   return kEndToken;
}

// Return next token.
Parser::Token FluentParser::Next()
{
   // List of whitespace characters.
   static constexpr char kSpaces[] = " \f\n\r\t\v";

   // Parser state.
   enum class State
   {
      Normal,
      InsideSingleQuote,
      InsideDoubleQuote,
      SeenBackslash,
      SeenBackslashInsideSingleQuote,
      SeenBackslashInsideDoubleQuote,
      SeenBang
   };

   // Loop until we get a token, or reached end of file.
   for(;;)
   {
      // Populate buffer with next line from input.
      if( line_.empty() )
      {
         buffer_.clear();
         if( buffered_newline_ )
         {
            comment_handler_("\n");
            buffered_newline_ = false;
         }
         if( !std::getline(input_, buffer_) )
            break;
         line_ = buffer_;
         fresh_line_ = true;
         line_number_++;
         column_number_ = 1;
      }

      // Strip leading whitespaces.
      const size_t first_char = line_.find_first_not_of(kSpaces);
      if( first_char == std::string::npos )
      {
         comment_handler_(line_);
         comment_handler_("\n");
         line_ = "";
         continue;
      }
      comment_handler_(line_.substr(0, first_char));
      line_.remove_prefix(first_char);
      assert(!line_.empty());
      column_number_ += first_char;

      // Ignore lines starting with '#'.
      if( fresh_line_ && line_.front() == '#' )
      {
         comment_handler_(line_);
         comment_handler_("\n");
         line_ = "";
         continue;
      }
      fresh_line_ = false;

      // Extract next token.
      assert(!std::isspace(line_.front()));
      std::string token;
      TokenType type = TokenType::Noun;
      size_t consumed_bytes = 0;
      bool consumed_extra_space = false;
      State state = State::Normal;
      for(char c : line_)
      {
         consumed_bytes++;
         switch( state )
         {
            case State::SeenBang:
               if( std::isspace(c) )
               {
                  consumed_extra_space = true;
                  goto completed_token;
               }

               // Saw something after a '!', so token is no longer a verb.
               // We will add the '!' that was buffered from previous
               // step and fall through to handle the new character.
               token.push_back('!');
               state = State::Normal;
               assert(type == TokenType::Verb);
               type = TokenType::Noun;
               FALLTHROUGH();

            case State::Normal:
               switch( c )
               {
                  case '\\': state = State::SeenBackslash; break;
                  case '\'': state = State::InsideSingleQuote; break;
                  case '"': state = State::InsideDoubleQuote; break;
                  case '!':
                     // Check to see if '!' follows some characters.  This is
                     // so that a single token of "!" is interpreted as a noun
                     // and not a verb of empty string.  If we didn't want to
                     // support this edge case, we can delete the first branch
                     // and always transition to State::SeenBang.  The reason
                     // why we went of our way to special case "!" is because
                     // generally don't want tokens of empty strings, and we
                     // don't want the Fluent dialect to be more expressive
                     // than the Stutter dialect by default.
                     //
                     // That said, Fluent does support empty string tokens
                     // because it recognizes quotes:
                     // - "" = empty string as a noun.
                     // - ""! = empty string as a verb.
                     //
                     // To achieve the equivalent with Stutter, we can make
                     // use of the fact that NaN converts to empty string:
                     // - ''""" = empty string as a noun.
                     // - ''"""!!! = empty string as a verb.
                     //
                     // In order to support ""!, here we test for the current
                     // character being first byte of the lexeme by checking
                     // consumed_bytes, as opposed to the token being empty.
                     if( consumed_bytes == 1 )
                     {
                        // Saw a '!', but there weren't any characters
                        // before it.  This '!' is interpreted as a
                        // regular character and not a trailing '!'.
                        token.push_back('!');
                     }
                     else
                     {
                        // Saw a '!' following some normal characters.
                        // tentatively set the type to verb and buffer
                        // the '!' for now.
                        state = State::SeenBang;
                        type = TokenType::Verb;
                     }
                     break;
                  default:
                     assert(type == TokenType::Noun);
                     if( std::isspace(c) )
                     {
                        consumed_extra_space = true;
                        goto completed_token;
                     }
                     token.push_back(c);
                     break;
               }
               continue;

            case State::InsideSingleQuote:
               assert(type == TokenType::Noun);
               switch( c )
               {
                  case '\'':
                     state = State::Normal;
                     break;
                  case '\\':
                     state = State::SeenBackslashInsideSingleQuote;
                     break;
                  default:
                     token.push_back(c);
                     break;
               }
               continue;

            case State::InsideDoubleQuote:
               assert(type == TokenType::Noun);
               switch( c )
               {
                  case '\"':
                     state = State::Normal;
                     break;
                  case '\\':
                     state = State::SeenBackslashInsideDoubleQuote;
                     break;
                  default:
                     token.push_back(c);
                     break;
               }
               continue;

            case State::SeenBackslash:
               assert(type == TokenType::Noun);
               token.push_back(c);
               state = State::Normal;
               continue;

            case State::SeenBackslashInsideSingleQuote:
               assert(type == TokenType::Noun);
               token.push_back(c);
               state = State::InsideSingleQuote;
               continue;

            case State::SeenBackslashInsideDoubleQuote:
               assert(type == TokenType::Noun);
               token.push_back(c);
               state = State::InsideDoubleQuote;
               continue;
         }
         UNREACHABLE();
      }

      completed_token:
      // If we found the end of the token because we saw the
      // whitespace after it, we will rollback the number of bytes
      // consumed such that the token handler doesn't see that
      // trailing space, and the comment handler will be called with
      // that extra space after we have returned the current token.
      if( consumed_extra_space )
         consumed_bytes--;

      token_handler_(line_.substr(0, consumed_bytes), token, type);
      line_.remove_prefix(consumed_bytes);
      if( line_.empty() )
      {
         // We have reached the end of the current line just after having
         // completed a token.  Because std::getline ate the newline, we
         // are missing one newline at this point.  But we can't call the
         // comment handler here because we need to return the new token
         // first, so we set a flag to handle the newline in the next
         // loop iteration.
         buffered_newline_ = true;
      }

      assert(token.size() <= consumed_bytes);
      const Token r =
      {
         type,
         token,
         line_number_,
         column_number_
      };
      column_number_ += consumed_bytes;
      return r;
   }
   return kEndToken;
}

}  // namespace stutter

#include"parser.h"

#include<assert.h>
#include<cctype>
#include<iostream>
#include<random>
#include<sstream>
#include<string_view>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

// Input stream wrapper, with exported hooks to verify parser signals.
class InputText
{
public:
   // Initialize input stream.
   explicit InputText(std::string_view text)
      : input_text_(text), stream_(input_text_) {}

   // Verify that processed text matches original text.
   //
   // We could also do this automatically in the destructor, but we
   // export a function for this for use with assert().  This gives us
   // better line numbers.
   bool CollectedTextMatched() const
   {
      // We accept up to one difference in the final trailing newline.
      // It's hard to capture this perfectly with std::getline().
      if( input_text_ == processed_text_ ||
          input_text_ + "\n" == processed_text_ )
      {
         return true;
      }

      printf("Input (%d bytes):\n"
             "%s\n"
             "Processed (%d bytes):\n"
             "%s\n",
             static_cast<int>(input_text_.size()),
             input_text_.c_str(),
             static_cast<int>(processed_text_.size()),
             processed_text_.c_str());
      return false;
   }

   // Exported hooks for Parser.
   Parser::CommentHandler GetCommentHandler()
   {
      return [this](std::string_view text)
      {
         this->processed_text_.append(text);
      };
   }
   Parser::TokenHandler GetTokenHandler()
   {
      return [this](std::string_view lexeme,
                    std::string_view /*token*/,
                    Parser::TokenType /*type*/)
      {
         this->processed_text_.append(lexeme);
         this->last_token_lexeme_ = lexeme;
      };
   }

   std::istringstream &stream() { return stream_; }
   const std::string &processed_text() const { return processed_text_; }
   const std::string &last_token_lexeme() const { return last_token_lexeme_; }

private:
   // Original input text and stream.
   const std::string input_text_;
   std::istringstream stream_;

   // Text collected via parser callbacks.
   std::string processed_text_;
   std::string last_token_lexeme_;
};

// Syntactic sugar.
static Parser::Token MakeToken(Parser::TokenType type,
                               std::string_view token,
                               int line,
                               int column)
{
   const Parser::Token r =
   {
      type,
      std::string(token),
      line,
      column
   };
   return r;
}
#define TOKEN(a, b, c, d)  MakeToken(Parser::TokenType::a, b, c, d)

// Compare two tokens and output differences.
static bool operator==(const Parser::Token &a, const Parser::Token &b)
{
   static const char *kTypeNames[3] = {"Noun", "Verb", "End"};

   bool all_matched = true;
   if( a.type != b.type )
   {
      printf("Expected type=%s, actual type=%s\n",
             kTypeNames[static_cast<int>(a.type)],
             kTypeNames[static_cast<int>(b.type)]);
      all_matched = false;
   }
   if( a.token != b.token )
   {
      printf("Expected token=\"%s\", actual token=\"%s\"\n",
             a.token.c_str(), b.token.c_str());
      all_matched = false;
   }
   if( a.line != b.line )
   {
      printf("Expected line=%d, actual line=%d\n", a.line, b.line);
      all_matched = false;
   }
   if( a.column != b.column )
   {
      printf("Expected column=%d, actual column=%d\n", a.column, b.column);
      all_matched = false;
   }
   return all_matched;
}

// Check that empty input is accepted.
static void TestStutterEmpty()
{
   std::istringstream input;
   StutterParser parser(input);
   for(int i = 0; i < 2; i++)
      assert(parser.Next() == TOKEN(End, "", 0, 0));
}

// Check that double tokens are recognized.
static void TestStutterNouns()
{
   InputText input(R"(
11
2222
33333344 55555 55555

_66
7777
7777
)");
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "1",      2, 1));
   assert(parser.Next() == TOKEN(Noun, "22",     3, 1));
   assert(parser.Next() == TOKEN(Noun, "333",    4, 1));
   assert(parser.Next() == TOKEN(Noun, "4",      4, 7));
   assert(parser.Next() == TOKEN(Noun, " 55555", 4, 9));
   assert(parser.Next() == TOKEN(Noun, "6",      6, 2));
   assert(parser.Next() == TOKEN(Noun, "77",     7, 1));
   assert(parser.Next() == TOKEN(Noun, "77",     8, 1));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Check that triple tokens are recognized.
static void TestStutterVerbs()
{
   InputText input(R"(
111
 222 222 222
_3.33.33.3
)");
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Verb, "1",    2, 1));
   assert(parser.Next() == TOKEN(Verb, " 222", 3, 1));
   assert(parser.Next() == TOKEN(Verb, "3.3",  4, 2));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Test mix of nouns and verbs.
static void TestStutterMix()
{
   InputText input(R"(
11112223333
445544554
666666
7777777
888888888
9999999999

vvvvvvvvv
nnnnnnnnnnnn
vvvvvvvvvvvvvvv
nnnnnnnnnnnnnnnn
)");
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "11",       2,  1));
   assert(parser.Next() == TOKEN(Verb, "2",        2,  5));
   assert(parser.Next() == TOKEN(Noun, "33",       2,  8));
   assert(parser.Next() == TOKEN(Noun, "4455",     3,  1));
   assert(parser.Next() == TOKEN(Noun, "666",      4,  1));
   assert(parser.Next() == TOKEN(Noun, "777",      5,  1));
   assert(parser.Next() == TOKEN(Verb, "888",      6,  1));
   assert(parser.Next() == TOKEN(Noun, "99999",    7,  1));
   assert(parser.Next() == TOKEN(Verb, "vvv",      9,  1));
   assert(parser.Next() == TOKEN(Noun, "nnnnnn",   10, 1));
   assert(parser.Next() == TOKEN(Verb, "vvvvv",    11, 1));
   assert(parser.Next() == TOKEN(Noun, "nnnnnnnn", 12, 1));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Verify that nouns are preferred over verbs.  This is actually
// already exercised in the previous test, but here we have a
// dedicated test to make the behavior explicit.
static void TestStutterPreferNounsOverVerbs()
{
   InputText input(R"(
======
123123123123123123
=======
1231231231231231231
=====
12312312312312312
)");
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "===",       2, 1));
   assert(parser.Next() == TOKEN(Noun, "123123123", 3, 1));
   assert(parser.Next() == TOKEN(Noun, "===",       4, 1));
   assert(parser.Next() == TOKEN(Noun, "123123123", 5, 1));
   assert(parser.Next() == TOKEN(Noun, "==",        6, 1));
   assert(parser.Next() == TOKEN(Noun, "123123",    7, 1));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Check that end-of-line differences are not observable.
static void TestStutterEndOfLine()
{
   InputText input("12222\n\n3334444\r\n\r\n");
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "22", 1, 2));
   assert(parser.Next() == TOKEN(Verb, "3", 3, 1));
   assert(parser.Next() == TOKEN(Noun, "44", 3, 4));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Verify that handlers are called in the correct sequence with
// respect to the tokens being returned.
static void TestStutterHandlerCallSequence()
{
   InputText input("\n11 22 \n33\n\n44\n 55 66");
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "1", 2, 1));
   assert(input.last_token_lexeme() == "11");
   assert(input.processed_text() == "\n11");
   assert(parser.Next() == TOKEN(Noun, "2", 2, 4));
   assert(input.last_token_lexeme() == "22");
   assert(input.processed_text() == "\n11 22");
   assert(parser.Next() == TOKEN(Noun, "3", 3, 1));
   assert(input.last_token_lexeme() == "33");
   assert(input.processed_text() == "\n11 22 \n33");
   assert(parser.Next() == TOKEN(Noun, "4", 5, 1));
   assert(input.last_token_lexeme() == "44");
   assert(input.processed_text() == "\n11 22 \n33\n\n44");
   assert(parser.Next() == TOKEN(Noun, "5", 6, 2));
   assert(input.last_token_lexeme() == "55");
   assert(input.processed_text() == "\n11 22 \n33\n\n44\n 55");
   assert(parser.Next() == TOKEN(Noun, "6", 6, 5));
   assert(input.last_token_lexeme() == "66");
   assert(input.processed_text() == "\n11 22 \n33\n\n44\n 55 66");
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.processed_text() == "\n11 22 \n33\n\n44\n 55 66\n");
   assert(input.CollectedTextMatched());
}

// Check that all bytes (except newline) are accepted.
static void TestStutterBinary()
{
   std::string text;
   text.reserve(256 * 5);
   for(int r = 2; r <= 3; r++)
   {
      for(int c = 0; c < 256; c++)
      {
         for(int i = 0; i < r; i++)
            text.push_back(c);
      }
   }

   InputText input(text);
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   for(int c = 0; c < 256; c++)
   {
      if( c == '\n' )
         continue;
      assert(parser.Next() ==
             TOKEN(Noun,
                   std::string(1, c),
                   c < '\n' ? 1 : 3,
                   c < '\n' ? c * 2 + 1 : (c - '\n' - 1) * 2 + 1));
   }
   for(int c = 0; c < 256; c++)
   {
      if( c == '\n' )
         continue;
      assert(parser.Next() ==
             TOKEN(Verb,
                   std::string(1, c),
                   c < '\n' ? 3 : 6,
                   c < '\n' ? (255 - '\n') * 2 + c * 3 + 1
                            : (c - '\n' - 1) * 3 + 1));
   }
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Check that random input does not cause infinite loops.
static void TestStutterRandom()
{
   std::default_random_engine prng(1);
   std::uniform_int_distribution<> dist(-4, 4);
   std::string text;
   static constexpr int kSize = 1024;
   text.reserve(kSize);
   for(int i = 0; i < kSize; i++)
   {
      const int d = dist(prng);
      text.push_back(d < 0 ? '-' : d > 0 ? '+' : '0');
   }
   text.push_back('\n');

   InputText input(text);
   StutterParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   for(;;)
   {
      const Parser::Token token = parser.Next();
      if( token.type == Parser::TokenType::End )
         break;
   }
   assert(input.CollectedTextMatched());
}

// Try parsing larger input with low probability of repeated characters.
static void TestStutterLarge()
{
   std::default_random_engine prng(2);
   std::uniform_int_distribution<> dist('a', 'z');
   std::string text;
   static constexpr int kSize = 0x10000;
   text.reserve(kSize);
   for(int i = 0; i < kSize; i++)
      text.push_back(dist(prng));

   std::istringstream input(text);
   StutterParser parser(input);
   for(;;)
   {
      const Parser::Token token = parser.Next();
      if( token.type == Parser::TokenType::End )
         break;
   }
}

//////////////////////////////////////////////////////////////////////

// Check that empty input is accepted.
static void TestFluentEmpty()
{
   std::istringstream input;
   FluentParser parser(input);
   for(int i = 0; i < 2; i++)
      assert(parser.Next() == TOKEN(End, "", 0, 0));
}

// Check that input consisting entirely of whitespaces is accepted.
static void TestFluentBlank()
{
   InputText input("\n\n"
                   "\t    \n"
                   "# comment\n"
                   "\f\v\r    \n"
                   "      # comment");
   FluentParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   for(int i = 0; i < 2; i++)
      assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Extract various tokens.
static void TestFluentNouns()
{
   InputText input(R"(
111  2   333
   444
"" "6"  "7\"7" "8'8"
'' '10'  '11\'11'     '12"12'

"open quote
'open quote

   embedded"quote"  q'  q  '

\\
\

   space\ space

trailing\

not_comment #
)");
   FluentParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "111",           2,  1));
   assert(parser.Next() == TOKEN(Noun, "2",             2,  6));
   assert(parser.Next() == TOKEN(Noun, "333",           2,  10));
   assert(parser.Next() == TOKEN(Noun, "444",           3,  4));
   assert(parser.Next() == TOKEN(Noun, "",              4,  1));
   assert(parser.Next() == TOKEN(Noun, "6",             4,  4));
   assert(parser.Next() == TOKEN(Noun, "7\"7",          4,  9));
   assert(parser.Next() == TOKEN(Noun, "8'8",           4,  16));
   assert(parser.Next() == TOKEN(Noun, "",              5,  1));
   assert(parser.Next() == TOKEN(Noun, "10",            5,  4));
   assert(parser.Next() == TOKEN(Noun, "11'11",         5,  10));
   assert(parser.Next() == TOKEN(Noun, "12\"12",        5,  23));
   assert(parser.Next() == TOKEN(Noun, "open quote",    7,  1));
   assert(parser.Next() == TOKEN(Noun, "open quote",    8,  1));
   assert(parser.Next() == TOKEN(Noun, "embeddedquote", 10, 4));
   assert(parser.Next() == TOKEN(Noun, "q  q  ",        10, 21));
   assert(parser.Next() == TOKEN(Noun, "\\",            12, 1));
   assert(parser.Next() == TOKEN(Noun, "",              13, 1));
   assert(parser.Next() == TOKEN(Noun, "space space",   15, 4));
   assert(parser.Next() == TOKEN(Noun, "trailing",      17, 1));
   assert(parser.Next() == TOKEN(Noun, "not_comment",   19, 1));
   assert(parser.Next() == TOKEN(Noun, "#",             19, 13));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

static void TestFluentQuotedNouns()
{
   InputText input(
      "\"quote\"\n"
      "\"quote-space\" \n"
      "\"quote-slash\\\"\n"
      "\"quote-slash-space\\ \"\n"
      "\"quote-slash-quote\\\"\"\n"
      " \"space-quote\"\n"
      " \"space-quote-space\" \n"
      " \"space-quote-slash\\\"\n"
      " \"space-quote-slash-space\\ \"\n"
      " \"space-quote-slash-quote\\\"\"\n"
      "\"open-quote\n"
      "\"open-quote-space \n"
      "\"open-quote-slash\\\n"
      "\"open-quote-slash-space\\ \n"
      "\"open-quote-slash-quote\\\"\n"
      " \"space-open-quote\n"
      " \"space-open-quote-space \n"
      " \"space-open-quote-slash\\\n"
      " \"space-open-quote-slash-space\\ \n"
      " \"space-open-quote-slash-quote\\\"\n"
      "#\n"
      "'quote'\n"
      "'quote-space' \n"
      "'quote-slash\\'\n"
      "'quote-slash-space\\ '\n"
      "'quote-slash-quote\\''\n"
      " 'space-quote'\n"
      " 'space-quote-space' \n"
      " 'space-quote-slash\\'\n"
      " 'space-quote-slash-space\\ '\n"
      " 'space-quote-slash-quote\\''\n"
      "'open-quote\n"
      "'open-quote-space \n"
      "'open-quote-slash\\\n"
      "'open-quote-slash-space\\ \n"
      "'open-quote-slash-quote\\'\n"
      " 'space-open-quote\n"
      " 'space-open-quote-space \n"
      " 'space-open-quote-slash\\\n"
      " 'space-open-quote-slash-space\\ \n"
      " 'space-open-quote-slash-quote\\'\n");
   FluentParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "quote",                         1,  1));
   assert(parser.Next() == TOKEN(Noun, "quote-space",                   2,  1));
   assert(parser.Next() == TOKEN(Noun, "quote-slash\"",                 3,  1));
   assert(parser.Next() == TOKEN(Noun, "quote-slash-space ",            4,  1));
   assert(parser.Next() == TOKEN(Noun, "quote-slash-quote\"",           5,  1));
   assert(parser.Next() == TOKEN(Noun, "space-quote",                   6,  2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-space",             7,  2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-slash\"",           8,  2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-slash-space ",      9,  2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-slash-quote\"",     10, 2));
   assert(parser.Next() == TOKEN(Noun, "open-quote",                    11, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-space ",             12, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-slash",              13, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-slash-space ",       14, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-slash-quote\"",      15, 1));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote",              16, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-space ",       17, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-slash",        18, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-slash-space ", 19, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-slash-quote\"",20, 2));

   assert(parser.Next() == TOKEN(Noun, "quote",                         22, 1));
   assert(parser.Next() == TOKEN(Noun, "quote-space",                   23, 1));
   assert(parser.Next() == TOKEN(Noun, "quote-slash'",                  24, 1));
   assert(parser.Next() == TOKEN(Noun, "quote-slash-space ",            25, 1));
   assert(parser.Next() == TOKEN(Noun, "quote-slash-quote'",            26, 1));
   assert(parser.Next() == TOKEN(Noun, "space-quote",                   27, 2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-space",             28, 2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-slash'",            29, 2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-slash-space ",      30, 2));
   assert(parser.Next() == TOKEN(Noun, "space-quote-slash-quote'",      31, 2));
   assert(parser.Next() == TOKEN(Noun, "open-quote",                    32, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-space ",             33, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-slash",              34, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-slash-space ",       35, 1));
   assert(parser.Next() == TOKEN(Noun, "open-quote-slash-quote'",       36, 1));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote",              37, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-space ",       38, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-slash",        39, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-slash-space ", 40, 2));
   assert(parser.Next() == TOKEN(Noun, "space-open-quote-slash-quote'", 41, 2));

   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

static void TestFluentVerbs()
{
   InputText input(R"(
noun verb! verb!!
! !! noun\!
"!"   '!'  "!!" "verb"! 'verb'!
''! ""!
!\!
\!!
\
\!
!\
)");
   FluentParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "noun",  2,  1));
   assert(parser.Next() == TOKEN(Verb, "verb",  2,  6));
   assert(parser.Next() == TOKEN(Verb, "verb!", 2,  12));
   assert(parser.Next() == TOKEN(Noun, "!",     3,  1));
   assert(parser.Next() == TOKEN(Verb, "!",     3,  3));
   assert(parser.Next() == TOKEN(Noun, "noun!", 3,  6));
   assert(parser.Next() == TOKEN(Noun, "!",     4,  1));
   assert(parser.Next() == TOKEN(Noun, "!",     4,  7));
   assert(parser.Next() == TOKEN(Noun, "!!",    4,  12));
   assert(parser.Next() == TOKEN(Verb, "verb",  4,  17));
   assert(parser.Next() == TOKEN(Verb, "verb",  4,  25));
   assert(parser.Next() == TOKEN(Verb, "",      5,  1));
   assert(parser.Next() == TOKEN(Verb, "",      5,  5));
   assert(parser.Next() == TOKEN(Noun, "!!",    6,  1));
   assert(parser.Next() == TOKEN(Verb, "!",     7,  1));
   assert(parser.Next() == TOKEN(Noun, "",      8,  1));
   assert(parser.Next() == TOKEN(Noun, "!",     9,  1));
   assert(parser.Next() == TOKEN(Noun, "!",     10, 1));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Check that end-of-line differences are not observable.
static void TestFluentEndOfLine()
{
   InputText input("1\n\n2! 33\r\n\r\n 4");
   FluentParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "1",  1, 1));
   assert(parser.Next() == TOKEN(Verb, "2",  3, 1));
   assert(parser.Next() == TOKEN(Noun, "33", 3, 4));
   assert(parser.Next() == TOKEN(Noun, "4",  5, 2));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Verify that handlers are called in the correct sequence with
// respect to the tokens being returned.
static void TestFluentHandlerCallSequence()
{
   InputText input("\n1 2 \n3\n\n4\n#\n #\n 5 6\n#\n7");
   FluentParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   assert(parser.Next() == TOKEN(Noun, "1", 2, 1));
   assert(input.last_token_lexeme() == "1");
   assert(input.processed_text() == "\n1");
   assert(parser.Next() == TOKEN(Noun, "2", 2, 3));
   assert(input.last_token_lexeme() == "2");
   assert(input.processed_text() == "\n1 2");
   assert(parser.Next() == TOKEN(Noun, "3", 3, 1));
   assert(input.last_token_lexeme() == "3");
   assert(input.processed_text() == "\n1 2 \n3");
   assert(parser.Next() == TOKEN(Noun, "4", 5, 1));
   assert(input.last_token_lexeme() == "4");
   assert(input.processed_text() == "\n1 2 \n3\n\n4");
   assert(parser.Next() == TOKEN(Noun, "5", 8, 2));
   assert(input.last_token_lexeme() == "5");
   assert(input.processed_text() == "\n1 2 \n3\n\n4\n#\n #\n 5");
   assert(parser.Next() == TOKEN(Noun, "6", 8, 4));
   assert(input.last_token_lexeme() == "6");
   assert(input.processed_text() == "\n1 2 \n3\n\n4\n#\n #\n 5 6");
   assert(parser.Next() == TOKEN(Noun, "7", 10, 1));
   assert(input.last_token_lexeme() == "7");
   assert(input.processed_text() == "\n1 2 \n3\n\n4\n#\n #\n 5 6\n#\n7");
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.processed_text() == "\n1 2 \n3\n\n4\n#\n #\n 5 6\n#\n7\n");
   assert(input.CollectedTextMatched());
}

// Check that all bytes (except newline) are accepted.
static void TestFluentBinary()
{
   std::string text;
   text.reserve(256 * 5);
   for(int r = 0; r < 2; r++)
   {
      for(int c = 0; c < 256; c++)
      {
         if( c == '\n' )
            continue;
         if( c == ' ' || c == '\'' || c == '"' || c == '\\' || c == '#' ||
             std::isspace(c) )
         {
            text.push_back('\\');
         }
         text.push_back(c);
         if( r != 0 )
            text.push_back('!');
         text.push_back('\n');
      }
   }

   InputText input(text);
   FluentParser parser(input.stream());
   parser.set_token_handler(input.GetTokenHandler());
   parser.set_comment_handler(input.GetCommentHandler());
   for(int c = 0; c < 256; c++)
   {
      if( c == '\n' )
         continue;
      assert(parser.Next() ==
             TOKEN(Noun, std::string(1, c), c < '\n' ? c + 1 : c, 1));
   }
   for(int c = 0; c < 256; c++)
   {
      if( c == '\n' )
         continue;
      assert(parser.Next() ==
             TOKEN(Verb,
                   std::string(1, c),
                   c < '\n' ? 255 + c + 1 : 255 + c,
                   1));
   }
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(parser.Next() == TOKEN(End, "", 0, 0));
   assert(input.CollectedTextMatched());
}

// Test handling of large amount of random characters.
static void TestFluentRandomLarge()
{
   std::default_random_engine prng(3);
   static constexpr std::string_view kCharSet = "abc!'\"\\ \n#";
   std::uniform_int_distribution<> dist(0, kCharSet.size() - 1);
   std::string text;
   static constexpr int kSize = 0x10000;
   text.reserve(kSize);
   for(int i = 0; i < kSize; i++)
      text.push_back(kCharSet[dist(prng)]);

   std::istringstream input(text);
   FluentParser parser(input);
   for(;;)
   {
      const Parser::Token token = parser.Next();
      if( token.type == Parser::TokenType::End )
         break;
   }
}

//////////////////////////////////////////////////////////////////////

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestStutterEmpty();
   stutter::TestStutterNouns();
   stutter::TestStutterVerbs();
   stutter::TestStutterMix();
   stutter::TestStutterPreferNounsOverVerbs();
   stutter::TestStutterEndOfLine();
   stutter::TestStutterHandlerCallSequence();
   stutter::TestStutterBinary();
   stutter::TestStutterRandom();
   stutter::TestStutterLarge();
   stutter::TestFluentEmpty();
   stutter::TestFluentBlank();
   stutter::TestFluentNouns();
   stutter::TestFluentQuotedNouns();
   stutter::TestFluentVerbs();
   stutter::TestFluentEndOfLine();
   stutter::TestFluentHandlerCallSequence();
   stutter::TestFluentBinary();
   stutter::TestFluentRandomLarge();
   return 0;
}

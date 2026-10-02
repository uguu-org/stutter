#include"printer.h"

#include<assert.h>
#include<iostream>
#include<random>
#include<sstream>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

// Compare token type and token string, ignoring line and column.
//
// We don't want to compare position information since RandomTokenGenerator
// doesn't populate those.
static bool operator==(const Parser::Token &a, const Parser::Token &b)
{
   return a.type == b.type && a.token == b.token;
}

class RandomTokenGenerator : public Parser
{
public:
   static constexpr std::string_view kCharSet = R"('"!)";

   RandomTokenGenerator(int seed, int count)
      : prng_(seed),
        char_selector_(0, kCharSet.size() - 1),
        length_selector_(1, 5),
        type_selector_(0, 1),
        output_limit_(count),
        output_count_(0)
   {
   }

   Parser::Token Next() final;

private:
   // Random token generator.
   std::default_random_engine prng_;
   std::uniform_int_distribution<> char_selector_;
   std::uniform_int_distribution<> length_selector_;
   std::uniform_int_distribution<> type_selector_;

   // Number of tokens to generate.
   const int output_limit_;

   // Number of tokens generated so far.
   int output_count_;
};

// Generate a random token.
Parser::Token RandomTokenGenerator::Next()
{
   if( output_count_++ >= output_limit_ )
   {
      const Parser::Token r = { Parser::TokenType::End, "", 0, 0 };
      return r;
   }

   std::string token(length_selector_(prng_), 0);
   for(size_t i = 0; i < token.size(); i++)
      token[i] = kCharSet[char_selector_(prng_)];

   // Make sure we don't generate a single "!", since that makes
   // re-encoding non-idempotent.
   if( token == "!" )
      token = " ";

   const Parser::Token r =
   {
      type_selector_(prng_) ? Parser::TokenType::Noun : Parser::TokenType::Verb,
      token,
      0,
      0
   };
   return r;
}

static Parser::Token MakeToken(Parser::TokenType type, std::string_view token)
{
   const Parser::Token r = { type, std::string(token), 0, 0 };
   return r;
}

static void TestFuseVerbs()
{
   std::istringstream input1(R"(
1 2 3
4! 5 6
7 8! 9!
10 ! 11 !! 12 !!
13
)");
   std::unique_ptr<Parser> parser(new FuseVerbs(new FluentParser(input1)));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "1"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "2"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "3"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Verb, "4"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "5"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "6"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "7"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Verb, "8"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Verb, "9"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "10"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "!"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Verb, "11"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Verb, "12"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Noun, "13"));
   assert(parser->Next() == MakeToken(Parser::TokenType::End, ""));
   assert(parser->Next() == MakeToken(Parser::TokenType::End, ""));

   std::istringstream input2(R"(
14! 15!
)");
   parser.reset(new FuseVerbs(new FluentParser(input2)));
   assert(parser->Next() == MakeToken(Parser::TokenType::Verb, "14"));
   assert(parser->Next() == MakeToken(Parser::TokenType::Verb, "15"));
   assert(parser->Next() == MakeToken(Parser::TokenType::End, ""));
   assert(parser->Next() == MakeToken(Parser::TokenType::End, ""));
}

static void TestStutterBasic()
{
   std::istringstream input1(R"(
1 22 333 ''
4! 55! 67! 888! ''!
9 10 9 10 9 ' ' 10
)");
   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new StutterPrinter(1024, output1));
   printer->Process(new FluentParser(input1));
   printer.reset();
   assert(output1.str() ==
          R"(112222333333''"""4445555!!!676767888888888''"""!!!)"
          R"(99101099 101099_  1010)"
          "\n");

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new StutterPrinter(1024, output2));
   printer->Process(new StutterParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());
}

static void TestStutterWrap()
{
   std::istringstream input1(R"(
1 2 3 4 5 6
77777
89 00!
123!
45 6 ''
\"
123456
7891011!
)");
   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new StutterPrinter(10, output1));
   printer->Process(new FluentParser(input1));
   printer.reset();
   assert(output1.str() ==
          "1122334455\n"
          "66\n"
          "7777777777\n"
          "89890000\n"
          "!!!\n"
          "123123123\n"
          "454566''\n"
          R"(""" "")" "\n"
          "123456123456\n"
          "78910117891011\n"
          "!!!\n");

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new StutterPrinter(10, output2));
   printer->Process(new StutterParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());
}

static void TestStutterSeparator()
{
   std::string all_printable_except_space;
   std::string escaped_all_printable;
   for(int i = 33; i < 127; i++)
   {
      all_printable_except_space.push_back(i);
      escaped_all_printable.push_back('\\');
      escaped_all_printable.push_back(i);
   }
   std::string text = "x x x x ";
   for(int i = 0; i < 4; i++)
   {
      text.push_back(' ');
      text.append(escaped_all_printable);
   }

   std::istringstream input1(text);
   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new StutterPrinter(0x10000, output1));
   printer->Process(new FluentParser(input1));
   printer.reset();
   assert(output1.str() ==
          "xx xx_xx;xx" +
          all_printable_except_space + all_printable_except_space + "\n" +
          all_printable_except_space + all_printable_except_space + " " +
          all_printable_except_space + all_printable_except_space + "\n" +
          all_printable_except_space + all_printable_except_space +
          "\n");

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new StutterPrinter(0x10000, output2));
   printer->Process(new StutterParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());
}

static void TestStutterRandomLarge()
{
   static constexpr int kSeed = 1;
   static constexpr int kSize = 0x20000;

   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new StutterPrinter(256, output1));
   printer->Process(new RandomTokenGenerator(kSeed, kSize));
   printer.reset();

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new StutterPrinter(256, output2));
   printer->Process(new StutterParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());

   std::istringstream input3(output2.str());
   FuseVerbs parser(new StutterParser(input3));
   RandomTokenGenerator generator(kSeed, kSize);
   for(int i = 0; i < kSize + 1; i++)
      assert(parser.Next() == generator.Next());
}

static void TestFluentEncode()
{
   std::istringstream input1(R"(
1 2 3! 4! 5 6! 7! 8 9 !! 10 11 12 !!
'' "" ''! ""! ! !\! \!
13\ 14 15\ \ 16 17\ \ \ 18
19\'20 21\'\'22 23\'\'\'24
25\"26 27\"\"28 29\"\"\"30
31\\32 33\\\\34 35\\\\\\36
)");
   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new FluentPrinter(1024, output1));
   printer->Process(new FluentParser(input1));
   printer.reset();
   assert(output1.str() ==
          R"(1 2 3! 4! 5 6! 7! 8 9! 10 11 12! )"
          R"("" "" ""! ""! ! !\! ! )"
          R"(13\ 14 15\ \ 16 "17   18" )"
          R"(19\'20 21\'\'22 "23'''24" )"
          R"(25\"26 27\"\"28 '29"""30' )"
          R"(31\\32 33\\\\34 35\\\\\\36)"
          "\n");

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new FluentPrinter(1024, output2));
   printer->Process(new FluentParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());
}

static void TestFluentApplyChain()
{
   std::istringstream input1("a b c ! !! ! !!");
   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new FluentPrinter(80, output1));
   printer->Process(new FluentParser(input1));
   printer.reset();
   assert(output1.str() == "a b c !! !!\n");

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new FluentPrinter(80, output2));
   printer->Process(new FluentParser(input2));
   printer.reset();
   assert(output2.str() == "a b c! !!\n");

   std::istringstream input3(output2.str());
   std::ostringstream output3;
   printer.reset(new FluentPrinter(80, output3));
   printer->Process(new FluentParser(input3));
   printer.reset();
   assert(output3.str() == output2.str());
}

template<typename P>
static void TestFluentWrapCommon()
{
   std::istringstream input1(R"(
aaaaa bbbb cccccc dddd e f gg hhhhhhh iiiiiiiiiii
)");
   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new P(10, output1));
   printer->Process(new FluentParser(input1));
   printer.reset();
   assert(output1.str() ==
          "aaaaa bbbb\n"
          "cccccc\n"
          "dddd e f\n"
          "gg hhhhhhh\n"
          "iiiiiiiiiii\n");

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new P(10, output2));
   printer->Process(new FluentParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());
}

static void TestFluentWrap()
{
   TestFluentWrapCommon<FluentPrinter>();
}

template<typename P>
static void TestFluentRandomLargeCommon()
{
   static constexpr int kSeed = 2;
   static constexpr int kSize = 0x20000;

   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new P(256, output1));
   printer->Process(new RandomTokenGenerator(kSeed, kSize));
   printer.reset();

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new P(256, output2));
   printer->Process(new FluentParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());

   std::istringstream input3(output2.str());
   FuseVerbs parser(new FluentParser(input3));
   RandomTokenGenerator generator(kSeed, kSize);
   for(int i = 0; i < kSize + 1; i++)
      assert(parser.Next() == generator.Next());
}

static void TestFluentRandomLarge()
{
   TestFluentRandomLargeCommon<FluentPrinter>();
}

static void TestFluentPrettyPrint()
{
   std::istringstream input1(R"(
1 2 3! 4\! 5 !!
666666 7777777 88888888
{! 9 10 {! 11 12...,...,. 13 ! 14...,...,...,... 15...,...,...,. }! }!
{! 16 17 { 18 19 } }!

# Add unmatched ListPack function.
}!
)");
   std::ostringstream output1;
   std::unique_ptr<Printer> printer(new FluentPrettyPrinter(16, output1));
   printer->Process(new FluentParser(input1));
   printer.reset();
   assert(output1.str() ==
          "1 2 3!\n"
          "4\\! 5!\n"
          "666666 7777777\n"
          "88888888\n"
          "{!\n"
          "\t9 10\n"
          "\t{!\n"
          "\t\t11 12...,...,.\n"
          "\t\t13 !\n"
          "\t\t14...,...,...,...\n"
          "\t\t15...,...,...,.\n"
          "\t}!\n"
          "}!\n"
          "{!\n"
          "\t16 17 { 18 19 }\n"
          "}!\n"
          "}!\n");

   std::istringstream input2(output1.str());
   std::ostringstream output2;
   printer.reset(new FluentPrettyPrinter(16, output2));
   printer->Process(new FluentParser(input2));
   printer.reset();
   assert(output1.str() == output2.str());
}

static void TestFluentPrettyPrintWrap()
{
   TestFluentWrapCommon<FluentPrettyPrinter>();
}

static void TestFluentPrettyPrintRandomLarge()
{
   TestFluentRandomLargeCommon<FluentPrettyPrinter>();
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestFuseVerbs();
   stutter::TestStutterBasic();
   stutter::TestStutterWrap();
   stutter::TestStutterSeparator();
   stutter::TestStutterRandomLarge();
   stutter::TestFluentEncode();
   stutter::TestFluentApplyChain();
   stutter::TestFluentWrap();
   stutter::TestFluentRandomLarge();
   stutter::TestFluentPrettyPrint();
   stutter::TestFluentPrettyPrintWrap();
   stutter::TestFluentPrettyPrintRandomLarge();
   return 0;
}

#include"handler.h"

#include<assert.h>
#include<memory>
#include<sstream>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

static void TestFlushAfterEveryParagraph()
{
   int flush_count = 0;
   std::unique_ptr<FlushAfterEveryParagraph> f(
      new FlushAfterEveryParagraph([&flush_count]() { flush_count++; }));
   assert(flush_count == 0);

   f->HandleComment("text");
   assert(flush_count == 0);
   f->HandleComment("\n");
   assert(flush_count == 0);
   f->HandleComment("\n");
   assert(flush_count == 1);
   f->HandleComment("\n");
   assert(flush_count == 1);

   f->HandleToken();
   f->HandleComment("\n");
   assert(flush_count == 1);
   f->HandleComment("\n");
   assert(flush_count == 2);
   f->HandleComment("\n");
   assert(flush_count == 2);

   f->HandleComment("text");
   assert(flush_count == 2);
   f->HandleComment("\n");
   assert(flush_count == 2);
   f->HandleComment("\n");
   assert(flush_count == 3);

   f->HandleComment("text\n\n");
   assert(flush_count == 4);
   f->HandleComment("text\r\n");
   assert(flush_count == 4);
   f->HandleComment("\r\n");
   assert(flush_count == 5);
   f->HandleComment("text");
   assert(flush_count == 5);
   f.reset();
   assert(flush_count == 6);
}

static void TestFlushAfterEveryLine()
{
   int flush_count = 0;
   std::unique_ptr<FlushAfterEveryLine> f(
      new FlushAfterEveryLine([&flush_count]() { flush_count++; }));
   assert(flush_count == 0);

   f->HandleComment("text");
   assert(flush_count == 0);
   f->HandleComment("\n");
   assert(flush_count == 1);
   f->HandleComment("text\n");
   assert(flush_count == 2);
   f->HandleComment("text\n\n");
   assert(flush_count == 3);
   f->HandleComment("text");
   assert(flush_count == 3);
   f.reset();
   assert(flush_count == 4);
}

static void TestStutterColor()
{
   std::ostringstream output;
   std::unique_ptr<StutterColor> colorize(new StutterColor(output));
   colorize->HandleComment("comment\n");
   colorize->HandleToken("A.A.", "A.", Parser::TokenType::Noun);
   colorize->HandleToken("B.B.B.", "B.", Parser::TokenType::Verb);
   colorize->HandleToken("<=<=", "<=", Parser::TokenType::Noun);
   colorize->HandleToken(">=>=>=", ">=", Parser::TokenType::Verb);
   colorize.reset();

   const std::string text = output.str();
   assert(text.find("comment") != std::string::npos);
   assert(text.find("mA.\x1b") != std::string::npos);
   assert(text.find("mB.\x1b") != std::string::npos);
   assert(text.find("mB.B.\x1b") != std::string::npos);
   assert(text.find("m<=\x1b") != std::string::npos);
   assert(text.find("m>=\x1b") != std::string::npos);
   assert(text.find("m>=>=\x1b") != std::string::npos);
   assert(text.substr(text.size() - 4) == "\x1b[0m");
}

static void TestFluentColor()
{
   std::ostringstream output;
   std::unique_ptr<FluentColor> colorize(new FluentColor(output));
   colorize->HandleComment("# comment\n");
   colorize->HandleToken("A.", "A.", Parser::TokenType::Noun);
   colorize->HandleToken("B.!", "B.", Parser::TokenType::Verb);
   colorize->HandleToken("<=", "<=", Parser::TokenType::Noun);
   colorize->HandleToken(">=!", ">=", Parser::TokenType::Verb);
   colorize->HandleToken("\"hoge\"'piyo'fu\\\\ga", "hogepiyofu\\ga",
                         Parser::TokenType::Noun);
   colorize.reset();

   const std::string text = output.str();
   assert(text.find("comment") != std::string::npos);
   assert(text.find("mA.\x1b") != std::string::npos);
   assert(text.find("mB.\x1b") != std::string::npos);
   assert(text.find("m!\x1b") != std::string::npos);
   assert(text.find("m>=\x1b") != std::string::npos);
   assert(text.find("m<=\x1b") != std::string::npos);
   assert(text.find("mhoge\x1b") != std::string::npos);
   assert(text.find("m\"\x1b") != std::string::npos);
   assert(text.find("m\"'\x1b") != std::string::npos);
   assert(text.find("mpiyo\x1b") != std::string::npos);
   assert(text.find("m'\x1b") != std::string::npos);
   assert(text.find("mfu\x1b") != std::string::npos);
   assert(text.find("m\\\x1b") != std::string::npos);
   assert(text.find("m\\ga\x1b") != std::string::npos);
   assert(text.substr(text.size() - 4) == "\x1b[0m");
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestFlushAfterEveryParagraph();
   stutter::TestFlushAfterEveryLine();
   stutter::TestStutterColor();
   stutter::TestFluentColor();
   return 0;
}

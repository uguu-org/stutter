#include"rolling_sum.h"

#include<assert.h>
#include<random>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

static void TestEmpty()
{
   RollingSum s;
   s.Study("");
}

static void TestGet()
{
   RollingSum s;
   s.Study("112");
   assert(s.Get(0, 1) == s.Get(1, 1));
   assert(s.Get(0, 1) != s.Get(2, 1));
   assert(s.Get(1, 1) != s.Get(2, 1));
   s.Study("1231231234");
   assert(s.Get(0, 1) == s.Get(3, 1));
   assert(s.Get(0, 2) == s.Get(3, 2));
   assert(s.Get(0, 3) == s.Get(3, 3));
   assert(s.Get(0, 4) == s.Get(3, 4));
   assert(s.Get(0, 5) == s.Get(3, 5));
   assert(s.Get(0, 6) == s.Get(3, 6));
   assert(s.Get(0, 3) != s.Get(7, 3));
}

static void TestRemovePrefix()
{
   RollingSum s;
   s.Study("1234234");
   assert(s.Get(0, 3) != s.Get(4, 3));
   s.RemovePrefix(1);
   assert(s.Get(0, 3) == s.Get(3, 3));
}

static void TestRandomLarge()
{
   std::default_random_engine prng(1);
   std::uniform_int_distribution<> dist(0xc0, 0xff);
   std::string text;

   // Enough bytes to guarantee overflow 32bits.
   static constexpr int kSize = 0x2000000;
   static_assert(static_cast<int64_t>(kSize) * 0xc0LL >= 0x100000000LL);
   text.reserve(kSize);
   for(int i = 0; i < kSize; i++)
      text.push_back(dist(prng));

   RollingSum all;
   all.Study(text);

   RollingSum sub;
   sub.Study(std::string_view(text).substr(kSize / 4));
   assert(all.Get(kSize / 4, kSize / 2) == sub.Get(0, kSize / 2));
   assert(all.Get(kSize / 4, kSize / 2) != sub.Get(1, kSize / 2));
   assert(all.Get(kSize / 4, kSize / 2) != sub.Get(0, kSize / 2 - 1));

   std::uniform_int_distribution<> random_increment(0xc000, 0x40000);
   for(int offset = 0; offset < kSize / 2 - 0x10000;)
   {
      sub.Study(std::string_view(text).substr(offset));
      assert(all.Get(0, kSize / 2) == sub.Get(0, kSize / 2));

      const int increment = random_increment(prng);
      all.RemovePrefix(increment);
      offset += increment;
   }
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestEmpty();
   stutter::TestGet();
   stutter::TestRemovePrefix();
   stutter::TestRandomLarge();
   return 0;
}

#include"approx.h"

#include<assert.h>
#include<stdio.h>
#include<random>
#include<memory>
#include<string>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

static bool Equals(const mpq_class *q, int n, int d)
{
   if( q != nullptr && cmp(q->get_num(), n) == 0 && cmp(q->get_den(), d) == 0 )
      return true;
   printf("Expected: %d / %d\n", n, d);
   if( q == nullptr )
   {
      puts("  Actual: NULL");
   }
   else
   {
      printf("  Actual: %s / %s\n",
             q->get_num().get_str().c_str(),
             q->get_den().get_str().c_str());
   }
   return false;
}

static void TestFitsInFiniteBits()
{
   assert(FitsInFiniteBits(mpq_class("0"), 1));
   assert(!FitsInFiniteBits(mpq_class("0"), 0));

   assert(FitsInFiniteBits(mpq_class("2/3"), 2));
   assert(!FitsInFiniteBits(mpq_class("3/4"), 2));
   assert(!FitsInFiniteBits(mpq_class("4/3"), 2));
   assert(FitsInFiniteBits(mpq_class("-2/3"), 2));
   assert(!FitsInFiniteBits(mpq_class("-3/4"), 2));
   assert(!FitsInFiniteBits(mpq_class("-4/3"), 2));

   assert(FitsInFiniteBits(mpq_class("3/4"), 3));
   assert(FitsInFiniteBits(mpq_class("4/3"), 3));
   assert(FitsInFiniteBits(mpq_class("-3/4"), 3));
   assert(FitsInFiniteBits(mpq_class("-4/3"), 3));
}

static void TestApproximate()
{
   // Test integers.
   std::unique_ptr<mpq_class> q(Approximate(mpq_class("2"), 2));
   assert(Equals(q.get(), 2, 1));
   q.reset(Approximate(mpq_class("-3"), 2));
   assert(Equals(q.get(), -3, 1));

   q.reset(Approximate(mpq_class("256"), 7));
   assert(q == nullptr);
   q.reset(Approximate(mpq_class("-256"), 7));
   assert(q == nullptr);

   // Test fractions.
   q.reset(Approximate(mpq_class("21/40"), 2));
   assert(Equals(q.get(), 1, 2));
   q.reset(Approximate(mpq_class("11/40"), 3));
   assert(Equals(q.get(), 2, 7));
   q.reset(Approximate(mpq_class("-701/800"), 4));
   assert(Equals(q.get(), -7, 8));
   q.reset(Approximate(mpq_class("311/503"), 4));
   assert(Equals(q.get(), 8, 13));
   q.reset(Approximate(mpq_class("142857/1000000"), 32));
   assert(Equals(q.get(), 142857, 1000000));
   q.reset(Approximate(mpq_class("142857/1000000"), 16));
   assert(Equals(q.get(), 1, 7));

   // Test non-canonicalized fractions.  We shouldn't see these when
   // Approximate() is called through numbers.cc, but just in case.
   q.reset(Approximate(mpq_class("2/4"), 2));
   assert(Equals(q.get(), 1, 2));
   q.reset(Approximate(mpq_class("-4/8"), 2));
   assert(Equals(q.get(), -1, 2));

   // Test fractions mixed with integers.
   q.reset(Approximate(mpq_class("27/8"), 4));
   assert(Equals(q.get(), 10, 3));
   q.reset(Approximate(mpq_class("761/503"), 4));
   assert(Equals(q.get(), 3, 2));
   q.reset(Approximate(mpq_class("997/503"), 4));
   assert(Equals(q.get(), 2, 1));
   q.reset(Approximate(mpq_class("-3579/1000"), 7));
   assert(Equals(q.get(), -68, 19));
   q.reset(Approximate(mpq_class("-9999/1000"), 7));
   assert(Equals(q.get(), -10, 1));

   // Test large fraction.
   static const char kCloseToZero[] = "22532202881913835323720818144131176939131198194045772484532675109152/35561936034319096806047199615671268173273393113495011393294071592846386868025";
   q.reset(Approximate(mpq_class(kCloseToZero), 31));
   assert(Equals(q.get(), 1, 1578271606));
   q.reset(Approximate(mpq_class(kCloseToZero), 16));
   assert(Equals(q.get(), 0, 1));
}

static void TestFastApproximate()
{
   // Try a positive number less than 1.
   std::unique_ptr<mpq_class> q(
      FastApproximate(mpq_class("1000000000000000000000000000001/"
                                "2000000000000000000000000000000")));
   assert(Equals(q.get(), 1, 2));

   std::unique_ptr<mpq_class> q2(FastApproximate(*q));
   assert(q2 != nullptr);
   assert(cmp(*q, *q2) == 0);

   // Try a negative number greater than -1.
   q.reset(
      FastApproximate(mpq_class("-1000000000000000000000000000001/"
                                "4000000000000000000000000000000")));
   assert(Equals(q.get(), -1, 4));

   q2.reset(FastApproximate(*q));
   assert(q2 != nullptr);
   assert(cmp(*q, *q2) == 0);

   // Try a large integer.
   static const char kLargeInt[] = "0x1000000000000000000000000000000";
   q.reset(FastApproximate(mpq_class(kLargeInt)));
   assert(q != nullptr);
   assert(cmp(q->get_num(), mpz_class(kLargeInt)) == 0);

   q2.reset(FastApproximate(*q));
   assert(q2 != nullptr);
   assert(cmp(*q, *q2) == 0);

   // Try a number that's too large to fit with the exponent used in doubles.
   q.reset(FastApproximate(mpq_class(std::string(9999, '9'))));
   assert(q == nullptr);
}

// Generate a single random integer.
template<typename R>
static std::string RandomInt(R *prng)
{
   std::uniform_int_distribution<> dist('0', '9');

   // Create string.
   static constexpr int kSize = 256;
   std::string n;
   n.reserve(kSize);
   for(int i = 0; i < kSize; i++)
      n.push_back(dist(*prng));

   // Drop leading zeroes.
   const size_t e = n.find_first_not_of('0');
   if( e == std::string::npos )
   {
      n.clear();
      n.push_back('1');
   }
   else
   {
      n.erase(0, e);
   }
   return n;
}

template<typename ApproximateFunc>
static void RandomBenchmark()
{
   std::default_random_engine prng(1);

   mpq_class threshold("0x100000000");
   mpq_inv(threshold.get_mpq_t(), threshold.get_mpq_t());
   for(int i = 0; i < 1000; i++)
   {
      const mpq_class q(RandomInt(&prng) + "/" + RandomInt(&prng));
      std::unique_ptr<mpq_class> r(ApproximateFunc::Apply(q));
      if( r != nullptr )
      {
         *r -= q;
         assert(abs(*r) < threshold);
      }
   }
}

static void TestApproximateRandom()
{
   struct RunApproximate128
   {
      static mpq_class *Apply(const mpq_class &q)
      {
         return Approximate(q, 128);
      }
   };
   RandomBenchmark<RunApproximate128>();
}

static void TestFastApproximateRandom()
{
   struct RunFastApproximate
   {
      static mpq_class *Apply(const mpq_class &q)
      {
         return FastApproximate(q);
      }
   };
   RandomBenchmark<RunFastApproximate>();
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestFitsInFiniteBits();
   stutter::TestApproximate();
   stutter::TestApproximateRandom();
   stutter::TestFastApproximate();
   stutter::TestFastApproximateRandom();
   return 0;
}

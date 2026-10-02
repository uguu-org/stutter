// This is an experiment for rolling_sum.cc
//
// Given a checksum scheme like this:
//
// h = hash(input_byte)
// checksum = sum of all h
//
// What is the likelihood that we would get a checksum collision for
// different input byte values?
//
// This utility attempts to answer this question by testing various
// short sequences of bytes, and counting number of ways that add up
// to the same sum.  It takes ~5 minutes to run.  Results:
/*
Identity
2 bytes: max=128, mean=64.38, median=64
3 bytes: max=8256, mean=3693.28, median=3136
4 bytes: max=474290, mean=179413.69, median=122034
Square
2 bytes: max=8, mean=1.50, median=1
3 bytes: max=125, mean=20.26, median=16
4 bytes: max=4846, mean=758.43, median=507
PlusOneSquare
2 bytes: max=8, mean=1.50, median=1
3 bytes: max=124, mean=20.08, median=16
4 bytes: max=4868, mean=751.81, median=501
Cube
2 bytes: max=2, mean=1.01, median=1
3 bytes: max=9, mean=1.15, median=1
4 bytes: max=94, mean=5.56, median=4
Shift1
2 bytes: max=160, mean=73.59, median=71
3 bytes: max=10039, mean=4029.99, median=3229
4 bytes: max=552320, mean=191412.10, median=116048
Shift2
2 bytes: max=103, mean=30.80, median=24
3 bytes: max=3664, mean=1354.91, median=1064
4 bytes: max=181693, mean=58938.67, median=36319
Shift3
2 bytes: max=41, mean=6.52, median=3
3 bytes: max=1155, mean=182.37, median=75
4 bytes: max=37500, mean=6103.60, median=1419
Shift4
2 bytes: max=20, mean=2.02, median=1
3 bytes: max=207, mean=8.52, median=4
4 bytes: max=3512, mean=94.29, median=24
*/

#include<stdio.h>
#include<stdint.h>
#include<algorithm>
#include<unordered_map>
#include<vector>

namespace {

// (sum, number of entries with this sum).
using SumMap = std::unordered_map<uint32_t, int>;

// Hash functions.
struct Identity
{
   static uint32_t Hash(int c) { return c; }
};
struct Square
{
   static uint32_t Hash(int c) { return c * c; }
};
struct PlusOneSquare
{
   static uint32_t Hash(int c) { return (c + 1) * (c + 1); }
};
struct Cube
{
   static uint32_t Hash(int c) { return c * c * c; }
};
struct Shift1
{
   static uint32_t Hash(int c) { return c << (c & 1); }
};
struct Shift2
{
   static uint32_t Hash(int c) { return c << (c & 3); }
};
struct Shift3
{
   static uint32_t Hash(int c) { return c << (c & 7); }
};
struct Shift4
{
   static uint32_t Hash(int c) { return c << (c & 15); }
};

// Output statistics regarding collision results.
static void OutputStats(const char *label, const SumMap &m)
{
   std::vector<int> values;
   values.reserve(m.size());

   int max = 0;
   int sum = 0;
   for(const auto &[k, v] : m)
   {
      if( max < v )
         max = v;
      values.push_back(v);
      sum += v;
   }
   std::sort(values.begin(), values.end());
   printf("%s: max=%d, mean=%.2f, median=%d\n",
          label,
          max,
          sum / static_cast<double>(m.size()),
          values[m.size() / 2]);
}

// Test sums for various combinations of values.
template<typename HashFunc>
static void CountCollisions()
{
   SumMap m;

   for(int i = 0; i < 256; i++)
   {
      const uint32_t h1 = HashFunc::Hash(i);
      for(int j = i; j < 256; j++)
      {
         const uint32_t h2 = HashFunc::Hash(j);
         const uint32_t sum = h1 + h2;
         m.insert(std::make_pair(sum, 0)).first->second++;
      }
   }
   OutputStats("2 bytes", m);
   m.clear();

   for(int i = 0; i < 256; i++)
   {
      const uint32_t h1 = HashFunc::Hash(i);
      for(int j = i; j < 256; j++)
      {
         const uint32_t h2 = HashFunc::Hash(j);
         for(int k = j; k < 256; k++)
         {
            const uint32_t h3 = HashFunc::Hash(k);
            const uint32_t sum = h1 + h2 + h3;
            m.insert(std::make_pair(sum, 0)).first->second++;
         }
      }
   }
   OutputStats("3 bytes", m);
   m.clear();

   for(int i = 0; i < 256; i++)
   {
      const uint32_t h1 = HashFunc::Hash(i);
      for(int j = i; j < 256; j++)
      {
         const uint32_t h2 = HashFunc::Hash(j);
         for(int k = j; k < 256; k++)
         {
            const uint32_t h3 = HashFunc::Hash(k);
            for(int l = k; l < 256; l++)
            {
               const uint32_t h4 = HashFunc::Hash(l);
               const uint32_t sum = h1 + h2 + h3 + h4;
               m.insert(std::make_pair(sum, 0)).first->second++;
            }
         }
      }
   }
   OutputStats("4 bytes", m);
}

}  // namespace

int main()
{
   #define TEST(hash)  puts(#hash); CountCollisions<hash>();
   TEST(Identity)
   TEST(Square)
   TEST(PlusOneSquare)
   TEST(Cube)
   TEST(Shift1)
   TEST(Shift2)
   TEST(Shift3)
   TEST(Shift4)
   return 0;
}

#include"approx.h"

#include<assert.h>
#include<math.h>
#include<algorithm>
#include<iostream>
#include<memory>

#include"common.h"

namespace stutter {
namespace {

// If true, show Stern-Brocot progress in stderr.
static constexpr bool kEnableTrace = false;

// Syntactic sugar.
static int GetSignificantBits(const mpz_t z)
{
   return static_cast<int>(mpz_sizeinbase(z, 2));
}
static bool Fits(const mpz_t z, int bits)
{
   return GetSignificantBits(z) <= bits;
}
static inline std::string ToString(const mpz_t z)
{
   return mpz_class(z).get_str();
}

// Compare two non-negative rational numbers, n1/d1 and n2/d2.
static int Compare(const mpz_t n1, const mpz_t d1,
                   const mpz_t n2, const mpz_t d2)
{
   mpz_class a, b;
   mpz_mul(a.get_mpz_t(), n1, d2);
   mpz_mul(b.get_mpz_t(), n2, d1);
   return cmp(a, b);
}

// Find lowest "k" where the comparison operator changes polarity for
//
//    n/d <=> (an + k*bn)/(ad + k*bd)
template<typename Cmp>
static uint32_t BinarySearch(const mpz_t n, const mpz_t d,
                             const mpz_t an, const mpz_t ad,
                             const mpz_t bn, const mpz_t bd,
                             int kbits)
{
   // We do binary search using a 32 bit int, as opposed to mpz_t.
   // This makes the approximation process run about twice as fast.
   //
   // The 32 bit limit means we can only shift at most 32 bits at a time,
   // but most of the time, we would be shifting only 1 or 2 bits anyway,
   // so we don't need the overhead of mpz_t.
   //
   // Now, we could be using uint64_t here to shift up to 64 bits at a time.
   // This is rarely a win because we are shifting only 1 or 2 bits most of
   // the time, so we don't need to be doing bitwise operations in 64 bits.
   // Also, mpz_mul_ui takes "long unsigned int", which is 32 bits under
   // MingW.  Passing in uint64_t to that will silently truncate without a
   // compiler warning:
   //
   //    uint64_t k = 1ULL << 32;
   //    mpz_class z(1);
   //    mpz_mul_ui(z.get_mpz_t(), z.get_mpz_t(), k);
   //    std::cout << z << '\n';  // Outputs "0", not "4294967296".
   //
   // Instead of doing 64 bits for Cygwin and 32 bits for MingW, we will go
   // with the common denominator, which is 32 bits.
   uint32_t k = 0;

   mpz_class mn, md;
   for(int i = std::min(kbits, 31); i >= 0; i--)
   {
      k |= 1 << i;
      mpz_mul_ui(mn.get_mpz_t(), bn, k);
      mpz_add(mn.get_mpz_t(), mn.get_mpz_t(), an);
      mpz_mul_ui(md.get_mpz_t(), bd, k);
      mpz_add(md.get_mpz_t(), md.get_mpz_t(), ad);
      if( kEnableTrace )
      {
         const int c = Compare(n, d, mn.get_mpz_t(), md.get_mpz_t());
         std::cerr << __func__ << ": i=" << i << ", k=" << k << ", "
                   << ToString(n) << '/' << ToString(d)
                   << (c == 0 ? " == " : c < 0 ? " < " : " > ")
                   << mn << '/' << md << '\n';
      }
      if( Cmp::CrossesThreshold(n, d, mn.get_mpz_t(), md.get_mpz_t()) )
         k &= ~(1 << i);
   }
   if( kEnableTrace )
   {
      std::cerr << __func__ << ": ("
                << ToString(an) << " + " << k << '*' << ToString(bn) << ") / ("
                << ToString(ad) << " + " << k << '*' << ToString(bd) << ")\n";
   }
   return k;
}

// Find "k" such that:
//
//    (ln+(k-1)*rn) / (ld+(k-1)*rd) < n/d < rn / rd
//
// or:
//
//    ln / ld < n/d < ((k-1)*ln + rn) / ((k-1)*ld + rd)
//
// On success, update lower or upper bound using "k", and return true.
// Otherwise, return false and leave everything unchanged.
//
// Details:
//
// A naive search in Stern-Brocot tree works like this:
//
//    while not enough bits in mn or md:
//       mn/md = (ln+rn)/(ld+rd)
//       if q < mn/md
//          rn = mn
//          rd = md
//       else q > mn/md
//          ln = mn
//          ld = md
//       else
//          mn/md is equal to q
//
// Note that in the loop above, if "q > mn/md", the upper bound rn/rd will
// remain unchanged in the next loop iteration.  The first few iteration
// look like this (subscripts here start at "1" to match the multiplier):
//
//    mn[1] = ln[1] + 1 * rn[1]
//    md[1] = ld[1] + 1 * rd[1]
//
//    assert(q > mn[1]/md[1])
//    ln[2] = mn[1] = ln[1] + 1 * rn[1]
//    ld[2] = md[1] = ld[1] + 1 * rd[1]
//    mn[2] = ln[1] + 2 * rn[1]
//    md[2] = ld[1] + 2 * rd[1]
//
//    assert(q > mn[2]/md[2])
//    ln[3] = mn[2] = ln[1] + 2 * rn[1]
//    ld[3] = md[2] = ld[1] + 2 * rd[1]
//    mn[3] = ln[1] + 3 * rn[1]
//    md[3] = ld[1] + 3 * rd[1]
//
//    ...
//
//    assert(q > mn[k-1]/md[k-1])
//    ln[k] = mn[k-1] = ln[1] + (k-1) * rn[1]
//    ld[k] = md[k-1] = ld[1] + (k-1) * rd[1]
//    mn[k] = ln[1] + k * rn[1]
//    md[k] = ld[1] + k * rd[1]
//
// If "q < mn[k]/md[k]" becomes true at this last step, we will need
// to change the search direction.
//
//    assert(ln[k-1]/ld[k-1] < mn[k-1]/mn[k-1])
//    assert(mn[k-1]/mn[k-1] < q)
//    assert(q < rn[k-1]/rn[k-1])
//
//    new_ln = mn[k-1] = ln[1] + (k-1)*rn[1]
//    new_ld = md[k-1] = ld[1] + (k-1)*rd[1]
//    (upper bound is unchanged)
//
// The steps above assumes that q is greater than the first mediant.
// If we start off on the other side, i.e. "q < mn[1]/md[1]", we will
// get a different progression:
//
//    assert(q < mn[k-1]/md[k-1])
//    rn[k] = mn[k-1] = (k-1)*ln[1] + rn[1]
//    rd[k] = md[k-1] = (k-1)*ld[1] + rd[1]
//    mn[k] = k*ln[1] + rn[1]
//    md[k] = k*ld[1] + rd[1]
//
// And the final update looks like this:
//
//    assert(mn[k-1]/md[k-1] < rn[k-1]/rd[k-1])
//    assert(q < mn[k-1]/mn[k-1])
//    assert(ln[k-1]/ln[k-1] < q)
//
//    new_rn = mn[k-1] = (k-1)*ln[1] + rn[1]
//    new_rd = md[k-1] = (k-1)*ld[1] + rd[1]
//    (lower bound is unchanged)
//
// The whole search process can be summarized as follows:
// 1. Determine if we are moving the mediant higher or lower.
// 2. Find minimum "k" such that the mediant is moved to the other
//    side of "q".
// 3. Set new upper or lower bound by computing mediant at k-1.
// 4. Repeat steps 1-3 until we got enough bits.
//
// References:
// https://en.wikipedia.org/wiki/Stern%E2%80%93Brocot_tree
// https://en.wikipedia.org/wiki/Mediant_(mathematics)
static bool AdjustBounds(mpz_t ln, mpz_t ld,
                         mpz_t rn, mpz_t rd,
                         const mpz_t n, const mpz_t d,
                         int bits)
{
   // Compute initial mediant.
   mpz_class mn, md;
   mpz_add(mn.get_mpz_t(), ln, rn);
   mpz_add(md.get_mpz_t(), ld, rd);

   // Stop early if mediant already takes up too many bits.
   if( !Fits(mn.get_mpz_t(), bits) || !Fits(md.get_mpz_t(), bits) )
      return false;

   // Determine which direction the search should go.
   const int c = Compare(n, d, mn.get_mpz_t(), md.get_mpz_t());
   if( c > 0 )
   {
      // Move mediant up by increasing lower bound.
      const int kbits =
         bits + 1 - std::max(GetSignificantBits(rn), GetSignificantBits(rd));
      if( kEnableTrace )
      {
         std::cerr << __func__
                   << ": L=" << ToString(ln) << '/' << ToString(ld)
                   << " < M=" << mn << '/' << md
                   << " < Q=" << ToString(n) << '/' << ToString(d)
                   << " < R=" << ToString(rn) << '/' << ToString(rd)
                   << " (up " << kbits + 1 << " bits)\n";
      }

      struct LessThan
      {
         static bool CrossesThreshold(const mpz_t n, const mpz_t d,
                                      const mpz_t mn, const mpz_t md)
         {
            return Compare(n, d, mn, md) < 0;
         }
      };
      uint32_t k = BinarySearch<LessThan>(n, d, ln, ld, rn, rd, kbits);
      if( k <= 1 )
      {
         // Set lower bound to initial mediant.
         mpz_swap(ln, mn.get_mpz_t());
         mpz_swap(ld, md.get_mpz_t());
         return true;
      }

      // Set lower bound to mediant after k-1 steps.
      k--;
      mpz_mul_ui(mn.get_mpz_t(), rn, k);
      mpz_add(ln, ln, mn.get_mpz_t());
      mpz_mul_ui(md.get_mpz_t(), rd, k);
      mpz_add(ld, ld, md.get_mpz_t());
      return true;
   }
   else if( c < 0 )
   {
      // Move mediant down by decreasing upper bound.
      const int kbits =
         bits + 1 - std::max(GetSignificantBits(ln), GetSignificantBits(ld));
      if( kEnableTrace )
      {
         std::cerr << __func__
                   << ": L=" << ToString(ln) << '/' << ToString(ld)
                   << " < Q=" << ToString(n) << '/' << ToString(d)
                   << " < M=" << mn << '/' << md
                   << " < R=" << ToString(rn) << '/' << ToString(rd)
                   << " (down " << kbits + 1 << " bits)\n";
      }

      struct GreaterThan
      {
         static bool CrossesThreshold(const mpz_t n, const mpz_t d,
                                      const mpz_t mn, const mpz_t md)
         {
            return Compare(n, d, mn, md) > 0;
         }
      };
      uint32_t k = BinarySearch<GreaterThan>(n, d, rn, rd, ln, ld, kbits);
      if( k <= 1 )
      {
         // Set upper bound to initial mediant.
         mpz_swap(rn, mn.get_mpz_t());
         mpz_swap(rd, md.get_mpz_t());
         return true;
      }

      // Set upper bound to mediant after k-1 steps.
      k--;
      mpz_mul_ui(mn.get_mpz_t(), ln, k);
      mpz_add(rn, rn, mn.get_mpz_t());
      mpz_mul_ui(md.get_mpz_t(), ld, k);
      mpz_add(rd, rd, md.get_mpz_t());
      return true;
   }

   if( kEnableTrace )
   {
      std::cerr << __func__
                << ": L=" << ToString(ln) << '/' << ToString(ld)
                << " < M=" << mn << '/' << md
                << " == Q=" << ToString(n) << '/' << ToString(d)
                << " < R=" << ToString(rn) << '/' << ToString(rd) << '\n';
   }
   return false;
}

// Approximate by searching in Stern-Brocot tree.
static void SternBrocotSearch(mpz_t n, mpz_t d, int bits)
{
   mpz_class ln(0), ld(1), rn(1), rd(0);
   while( AdjustBounds(ln.get_mpz_t(), ld.get_mpz_t(),
                       rn.get_mpz_t(), rd.get_mpz_t(),
                       n, d,
                       bits) )
   {
      continue;
   }

   // Compute the last mediant.
   mpz_class mn = ln + rn;
   mpz_class md = ld + rd;

   // Check whether we want to use the lower bound, upper bound, or mediant.
   const int c = Compare(n, d, mn.get_mpz_t(), md.get_mpz_t());
   if( c < 0 )
   {
      mpz_swap(n, ln.get_mpz_t());
      mpz_swap(d, ld.get_mpz_t());
   }
   else if( c > 0 )
   {
      mpz_swap(n, rn.get_mpz_t());
      mpz_swap(d, rd.get_mpz_t());
   }
   else
   {
      mpz_swap(n, mn.get_mpz_t());
      mpz_swap(d, md.get_mpz_t());
   }
}

}  // namespace

// Check of both numerator and denominator fits in the specified number of bits.
bool FitsInFiniteBits(const mpq_class &q, int bits)
{
   return Fits(q.get_num_mpz_t(), bits) && Fits(q.get_den_mpz_t(), bits);
}

// Approximate a rational number such that neither the numerator nor
// denominator exceeds the specified number of bits.
mpq_class *Approximate(const mpq_class &q, int bits)
{
   if( kEnableTrace )
      std::cerr << __func__ << '(' << q << ", " << bits << ")\n";

   assert(sgn(q) != 0);
   assert(bits > 1);

   // Split value into numerator and denominator.
   mpz_class n(q.get_num_mpz_t());
   mpz_class d(q.get_den_mpz_t());
   const bool negate = sgn(q) < 0;
   if( negate )
      mpz_neg(n.get_mpz_t(), n.get_mpz_t());

   // Check magnitude of integer part.
   if( n > d )
   {
      mpz_class i(0);
      mpz_tdiv_q(i.get_mpz_t(), n.get_mpz_t(), d.get_mpz_t());

      // Return infinity if the integer part doesn't fit in the specified
      // number of bits.
      const int i_bits = GetSignificantBits(i.get_mpz_t());
      if( i_bits > bits )
      {
         if( kEnableTrace )
         {
            std::cerr << __func__ << '(' << q << ", " << bits
                      << ") -> infinity\n";
         }
         return nullptr;
      }

      // Return just the integer part if we don't have enough bits to store
      // the fractional parts.
      if( bits - i_bits < 2 )
      {
         if( negate )
            mpz_neg(i.get_mpz_t(), i.get_mpz_t());
         mpq_class *r = new mpq_class(0);
         mpz_swap(r->get_num_mpz_t(), i.get_mpz_t());
         if( kEnableTrace )
         {
            std::cerr << __func__ << '(' << q << ", " << bits << ") -> "
                      << *r << '\n';
         }
         return r;
      }
   }

   // Do the approximation.
   SternBrocotSearch(n.get_mpz_t(), d.get_mpz_t(), bits);

   // Reassemble into fraction.
   mpq_class *r = new mpq_class(0);
   mpz_swap(r->get_num_mpz_t(), n.get_mpz_t());
   mpz_swap(r->get_den_mpz_t(), d.get_mpz_t());
   r->canonicalize();
   if( negate )
      mpz_neg(r->get_num_mpz_t(), r->get_num_mpz_t());
   if( kEnableTrace )
   {
      std::cerr << __func__ << '(' << q << ", " << bits << ") -> "
                << *r << '\n';
   }
   return r;
}

// Approximate a rational number by converting it to double and back.
mpq_class *FastApproximate(const mpq_class &q)
{
   assert(sgn(q) != 0);

   const double d = q.get_d();
   if( isinf(d) )
   {
      if( kEnableTrace )
         std::cerr << __func__ << '(' << q << ") -> " << d << " -> infinity\n";
      return nullptr;
   }
   assert(isfinite(d));

   mpq_class *r = new mpq_class(0);
   mpq_set_d(r->get_mpq_t(), d);
   if( kEnableTrace )
      std::cerr << __func__ << '(' << q << ") -> " << d << " -> " << *r << '\n';
   return r;
}

}  // namespace stutter

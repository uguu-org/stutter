#include"rolling_sum.h"

#include<assert.h>

namespace stutter {

// Recompute checksums from input string.
void RollingSum::Study(std::string_view s)
{
   start_ = 0;
   checksum_.clear();
   checksum_.reserve(s.size());

   SumType sum = 0;
   for(char c : s)
   {
      // Hash the input byte before adding.  Since our checksum
      // algorithm is just a plain sum, we would get a lot of
      // collisions of the form "a+b == c+d", despite "a!=c".  We can
      // reduce the number of collisions by applying a hash function
      // to each byte, which is what's happening here.
      //
      // The hash function is actually just squaring the byte value,
      // but this simple transformation significantly reduces the
      // number of collisions over just adding the bytes directly.
      //
      // An exploration of hash functions can be found in
      // collision_count.cc.  But note that we didn't simply pick the
      // function with the lowest average number of collisions,
      // because after some point, the computation cost of the
      // collision function becomes noticeable.  Squaring the byte
      // value appears to have the best practical performance.
      const int h = static_cast<int>(c) * static_cast<int>(c);

      // Checksum is simply the sum of all hash values.  This is
      // obviously weaker than checksum algorithms that takes position
      // into account (such as Fletcher), but it has the benefit that
      // we can easily compute the checksum of a substring if we knew
      // the checksum of the preceding string.
      sum += h;
      checksum_.push_back(sum);
   }
}

// Get checksum of some substring.
RollingSum::SumType RollingSum::Get(size_t start, size_t length) const
{
   start += start_;
   assert(length > 0);
   assert(start + length <= checksum_.size());
   if( start == 0 )
      return checksum_[length - 1];
   return checksum_[start + length - 1] - checksum_[start - 1];
}

}  // namespace stutter

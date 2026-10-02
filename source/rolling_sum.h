// Library for maintaining rolling checksums on substrings.
//
// This is used by parser.cc to quickly reject substrings that aren't exact
// matches of each other.

#ifndef ROLLING_SUM_H_
#define ROLLING_SUM_H_

#include<cstdint>
#include<string_view>
#include<vector>

namespace stutter {

class RollingSum
{
public:
   using SumType = uint32_t;

   // Recompute checksums from input string.
   void Study(std::string_view s);

   // Get checksum of some substring.
   //
   // If two substrings have different checksums, they are guaranteed to
   // be different strings.  However, two different substrings may
   // have the same checksum.
   SumType Get(size_t start, size_t length) const;

   // Adjust starting offset for future calls to Get().
   void RemovePrefix(size_t prefix_length) { start_ += prefix_length; }

private:
   // Checksums at each byte index, up to and including that byte.
   // For example, checksum_[0] contains the checksum of the first byte,
   // and checksum_[1] contains the checksum of the first two bytes.
   std::vector<SumType> checksum_;

   // Starting offset
   size_t start_;
};

}  // namespace stutter

#endif  // ROLLING_SUM_H_

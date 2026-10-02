#ifndef APPROX_H_
#define APPROX_H_

#include"gmpxx_wrapper.h"

namespace stutter {

// Check of both numerator and denominator fits in the specified number of
// bits.  Returns true if so.
bool FitsInFiniteBits(const mpq_class &q, int bits);

// Approximate a rational number such that neither the numerator nor
// denominator exceeds the specified number of bits.
//
// Returns either a new rational number, or NULL if result as an integer
// takes more than specified number of bits to represent.
mpq_class *Approximate(const mpq_class &q, int bits);

// Approximate a rational number by converting it to double and back.
// Returns NULL if result is too big for double.
mpq_class *FastApproximate(const mpq_class &q);

}  // namespace stutter

#endif  // APPROX_H_

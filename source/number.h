// Wrapper around a single numerical value.
//
// Primary motivation for this wrapper is so that all expressions always
// produce some result, even if those results are NaN.  This means any error
// during computation will be propagated, so the operators themselves don't
// need any side channel mechanism for reporting errors.

#ifndef NUMBER_H_
#define NUMBER_H_

#include<limits>
#include<memory>
#include<string>
#include<string_view>
#include"gmpxx_wrapper.h"

namespace stutter {

class Number
{
public:
   enum class Type
   {
      // A normal, finite value.  Operations on plain values usually result
      // in plain values, except due to domain error (e.g. divide by zero).
      Plain,

      // Some flavor of exceptional value.  Any operation involving an
      // exceptional value will result in another exceptional value.
      PositiveInfinity,
      NegativeInfinity,
      NotANumber
   };

   // Initialize number from a string representation.
   explicit Number(std::string_view text);

   // Initialize a plain value, taking ownership of value.
   explicit Number(mpq_class *value) : type_(Type::Plain), value_(value) {}

   // Initialize a special value.
   explicit Number(Type type) : type_(type) {}

   // Copy another number.
   explicit Number(const Number &other) : type_(other.type_)
   {
      if( type_ == Type::Plain )
         value_.reset(new mpq_class(other.value()));
   }

   // Check if value is zero.
   bool IsZero() const;
   bool IsNonZero() const { return !IsZero(); }

   // Compare number against native integer.  Returns 0 if number is
   // NaN, otherwise return negative/zero/positive number if compares
   // less/equal/greater than operand.
   //
   // Note that this function returns arbitrary negative/positive
   // numbers, unlike the static LessThan/GreaterThan/etc. functions
   // which return 0 or 1.  This is because this function returns
   // results from GMP's cmp function directly, since it's only meant
   // for internal use and isn't accessible by user programs.
   int Compare(int operand) const;

   // Get string representation.  Returned string is always nonempty.
   std::string ToString() const;

   // Convert number to a native signed integer.  Returns kConversionError
   // if it's not possible to fit the number inside the range of int.
   //
   // On systems where sizeof(int)==4, the range is [-0x7fffffff, 0x7fffffff],
   // and kConversionError is 0x80000000.
   static constexpr int kConversionError = std::numeric_limits<int>::lowest();
   int ToInt() const;

   // Create a number from a native signed integer.
   //
   // Note that this is not exactly symmetric with ToInt in that
   // kConversionError is silently ignored.  It's done this way since
   // FromInt is only called in places where we want to create a Number from
   // a known valid integer (e.g. create a scalar value from size of list).
   static Number *FromInt(int x) { return new Number(new mpq_class(x)); }

   // Convert a number to integer by truncating toward zero.
   static Number *TruncateTowardZero(const Number &n);

   // General numerical operations for "+", "-", "*", and "/" operators.
   static Number *Add(const Number &a, const Number &b);
   static Number *Sub(const Number &a, const Number &b);
   static Number *Mul(const Number &a, const Number &b);
   static Number *Div(const Number &a, const Number &b);

   // Integer division operations for "//" and "%" operators.
   // - "//" truncates toward zero.
   // - "a%b" always returns the same sign as "a".  Sign of "b" is ignored.
   static Number *IDiv(const Number &a, const Number &b);
   static Number *Mod(const Number &a, const Number &b);

   // Bitwise operators.
   // - Operating on special values always result in NaN.
   // - Non-integers are implicitly truncated to integers first.  This
   //   happens even if the operation is no-op, e.g. shift/or/xor by zero.
   // - Shifting by negative values is interpreted as shifting in the
   //   opposite direction (a << (-b) == a >> b).
   // - Shifting left by a sufficiently large amount results in infinity.
   static Number *BitwiseLeftShift(const Number &a, const Number &b);
   static Number *BitwiseRightShift(const Number &a, const Number &b);
   static Number *BitwiseAnd(const Number &a, const Number &b);
   static Number *BitwiseOr(const Number &a, const Number &b);
   static Number *BitwiseXor(const Number &a, const Number &b);

   // Comparison operators.
   // - Returns 1 if condition is true, 0 otherwise.
   // - NaN never compares equal to anything, not even another NaN.
   static Number *LessThan(const Number &a, const Number &b);
   static Number *LessThanOrEqualTo(const Number &a, const Number &b);
   static Number *EqualTo(const Number &a, const Number &b);
   static Number *NotEqualTo(const Number &a, const Number &b);
   static Number *GreaterThan(const Number &a, const Number &b)
   {
      return LessThan(b, a);
   }
   static Number *GreaterThanOrEqualTo(const Number &a, const Number &b)
   {
      return LessThanOrEqualTo(b, a);
   }

   // Convert absolute value of number to sequence of bytes.
   // - Non-integers are implicitly truncated to integers first.
   // - If input is zero, a single NUL byte is returned.
   // - If input is special, empty string is returned.
   static std::string ToBigEndianBytes(const Number &n);
   static std::string ToLittleEndianBytes(const Number &n);

   // Convert sequence of bytes to number.
   // - If input is empty, NaN is returned.
   static Number *FromBigEndianBytes(const std::string &s);
   static Number *FromLittleEndianBytes(const std::string &s);

   // Check if both numerator and denominator fits in specified number
   // of bits, returns true if so.  Caller should check the result of
   // this function first before calling ReducePrecision to avoid
   // doing redundant work.
   static bool FitsGeneric(const Number &n, int bits);

   // Same as calling FitsGeneric with the number of mantissa bits
   // used in doubles.
   static bool FitsDouble(const Number &n);

   // Create an approximation of a rational number such that neither the
   // numerator nor denominator exceeds the specified number of bits.
   // This function prioritizes accuracy and can be quite slow.
   static Number *ReducePrecision(const Number &n, int bits);

   // Create an approximation of a rational number by converting to double
   // and back.  This function prioritizes speed at the cost of accuracy
   // and flexibility.
   static Number *FastReducePrecision(const Number &n);

   // Syntactic sugar.
   inline Type type() const { return type_; }
   inline const mpq_class &value() const { return *value_; }

   static Number *Zero() { return FromInt(0); }
   static Number *One() { return FromInt(1); }
   static Number *NotANumber() { return new Number(Type::NotANumber); }
   static Number *PositiveInfinity()
   {
      return new Number(Type::PositiveInfinity);
   }
   static Number *NegativeInfinity()
   {
      return new Number(Type::NegativeInfinity);
   }

private:
   // Value state.
   Type type_;

   // Parsed value.  This is only set if type_ is Plain.
   std::unique_ptr<mpq_class> value_;
};

}  // namespace stutter

#endif  // NUMBER_H_

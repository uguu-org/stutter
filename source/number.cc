#include"number.h"

#include<assert.h>
#include<float.h>
#include<cctype>
#include<variant>

#include"approx.h"
#include"common.h"

namespace stutter {
namespace {

// Thresholds for rejecting large values.  These are used in two places:
//
// - Initializing floating point values with exponents larger than
//   kMaxExponent will result in infinity.
//
// - Left shift values with amount larger than kMaxShiftAmount will result
//   in infinity.
//
// These are the two places where we are more likely to accidentally
// allocate a lot of memory, since they deal with exponentiation.  It's
// still possible to get insanely large numbers through other means
// (e.g. by shifting left multiple times), but these thresholds should plug
// the largest holes.
//
// The values below are set to accommodate the 52nd Mersenne prime.
static constexpr int kMaxExponent = 41024320;
static constexpr int kMaxShiftAmount = 136279841;

// Macros for comparing mpq_class or mpz_class against zero.
//
// These are serve wrappers around calls to sgn(), mostly to make it easier
// to measure the performance difference between "x > 0" versus "sgn(x) > 0".
// Turns out, the latter gives us about 0.5% speedup on Mandelbrot set.
#define IS_POSITIVE(x)           (sgn(x) > 0)
#define IS_POSITIVE_OR_ZERO(x)   (sgn(x) >= 0)
#define IS_NEGATIVE(x)           (sgn(x) < 0)
#define IS_NEGATIVE_OR_ZERO(x)   (sgn(x) <= 0)
#define IS_ZERO(x)               (sgn(x) == 0)
#define IS_NONZERO(x)            (sgn(x) != 0)

// Return type for AssembleDecimalFraction.
using RationalOrSpecial = std::variant<mpq_class*, Number::Type>;

// Integer wrapper for bitwise and string conversion operations.
struct ForceInt
{
public:
   explicit ForceInt(const Number &n) : number_(n)
   {
      if( n.value().get_den() == 1 )
         return;
      truncated_value_.reset(new mpz_class());
      mpz_tdiv_q(truncated_value_->get_mpz_t(),
                 n.value().get_num_mpz_t(),
                 n.value().get_den_mpz_t());
   }

   mpz_srcptr value() const
   {
      return truncated_value_ == nullptr
         ? number_.value().get_num_mpz_t()
         : truncated_value_->get_mpz_t();
   }

private:
   const Number &number_;
   std::unique_ptr<mpz_class> truncated_value_;
};

// Remove all whitespaces, '+', and ANSI escape codes from string.
//
// Removing '+' allows us to accept strings such as "+42" and "3e+6", but
// also strings such as "++42" and "+3+e+6++".  We can make some effort to
// reject those strings (e.g. with <regex>), but since we are making an
// esoteric programming language, accepting weird input should simply be
// considered features, so we intentionally accept numbers with extra '+'.
//
// Well, removing excessive '+' might seem like a fairly normal thing to do,
// even if we are overzealous about it.  The other thing this function also
// does is to remove text that look like ANSI escape codes.  This means users
// can have ANSI colored numeric constants in their code, and this library
// will just silently ignore those.  I added this because it feels like just
// the thing that an esoteric language should do.
//
// Only ANSI codes are recognized.  This function doesn't support other
// annotations such as HTML.  Because hey, you gotta draw the line somewhere.
static std::string CleanupSpaces(std::string_view s)
{
   std::string r;
   r.reserve(s.size());

   bool inside_escape = false;
   for(char c : s)
   {
      if( inside_escape )
      {
         if( std::isalpha(c) )
            inside_escape = false;
      }
      else
      {
         if( std::isspace(c) || c == '+' )
            continue;
         if( c == '\x1b' )
         {
            inside_escape = true;
            continue;
         }
         r.push_back(c);
      }
   }
   return r;
}

// Try parsing a string as integer.  Returns NULL on error.
//
// Here we parse the string into mpz_t using the C interface, then
// convert that to C++ mpz_class.  It's done this way so that we don't
// have to deal with C++ exceptions.
static mpz_class *ParseInt(const std::string &s, int base)
{
   mpz_t z;
   if( mpz_init_set_str(z, s.c_str(), base) < 0 )
   {
      mpz_clear(z);
      return nullptr;
   }

   mpz_class *r = new mpz_class();
   mpz_swap(z, r->get_mpz_t());
   mpz_clear(z);
   return r;
}

// Assemble a decimal fraction from parts.
static RationalOrSpecial AssembleDecimalFraction(
   const std::string &integer_part,
   const std::string &fractional_part,
   const std::string &exponent_part)
{
   if( integer_part.empty() )
      return Number::Type::NotANumber;

   // Parse integer part.
   std::unique_ptr<mpz_class> a(ParseInt(integer_part, 10));
   if( a == nullptr )
      return Number::Type::NotANumber;    // "unparsable.456"
   std::unique_ptr<mpq_class> q(new mpq_class());
   assert(q->get_num() == 0);
   assert(q->get_den() == 1);
   mpz_swap(q->get_num_mpz_t(), a->get_mpz_t());

   // Parse fractional part.
   if( !fractional_part.empty() )
   {
      std::unique_ptr<mpz_class> b_numerator(ParseInt(fractional_part, 10));
      if( b_numerator == nullptr )
         return Number::Type::NotANumber;    // "123.unparsable"
      const int s = sgn(*b_numerator);
      if( s < 0 )
         return Number::Type::NotANumber;    // "123.-456"

      if( s > 0 )
      {
         // Fractional part is valid and nonzero.
         mpz_class b_denominator;
         mpz_ui_pow_ui(b_denominator.get_mpz_t(), 10, fractional_part.size());

         mpq_class b;
         mpz_swap(b.get_num_mpz_t(), b_numerator->get_mpz_t());
         mpz_swap(b.get_den_mpz_t(), b_denominator.get_mpz_t());
         b.canonicalize();

         if( integer_part.front() == '-' )
         {
            *q -= b;
         }
         else
         {
            *q += b;
         }
      }
   }

   // Parse exponent part.
   if( !exponent_part.empty() )
   {
      std::unique_ptr<mpz_class> e(ParseInt(exponent_part, 10));
      if( e == nullptr )
         return Number::Type::NotANumber;    // "123.456 E unparsable"

      // Return infinity if an exponent is sufficiently large.
      // Similarly, return zero if an exponent is sufficiently small.
      if( !(e->fits_sint_p()) )
      {
         if( IS_NEGATIVE(*e) )
            return new mpq_class(0);
         return integer_part.front() == '-' ? Number::Type::NegativeInfinity
                                            : Number::Type::PositiveInfinity;
      }
      const int s = e->get_si();
      if( s == std::numeric_limits<int>::lowest() )
         return new mpq_class(0);

      if( s < 0 )
      {
         if( s < -kMaxExponent )
            return new mpq_class(0);

         mpz_class divisor;
         mpz_ui_pow_ui(divisor.get_mpz_t(), 10, -s);
         *q /= divisor;
      }
      else if( s > 0 )
      {
         if( s > kMaxExponent )
         {
            return integer_part.front() == '-' ? Number::Type::NegativeInfinity
                                               : Number::Type::PositiveInfinity;
         }

         mpz_class multiplier;
         mpz_ui_pow_ui(multiplier.get_mpz_t(), 10, s);
         *q *= multiplier;
      }
   }

   return q.release();
}

// Try parsing a string as decimal floating point.  Returns a mpq_class
// on success, or some special number type on error.
//
// This is done by parsing the integer and fractional parts separately,
// converting the fractional parts to a decimal fraction.  We do this
// instead of using GMP's floating point conversion functions because:
//
// - GMP will try to convert a floating point to IEEE 754 first, so for a
//   string like "0.1", it will convert to a very baroque fraction about 116
//   characters long, as opposed to "1/10".
//
// - GMP's floating point functions makes accessing the exponent portion of
//   the fraction inconvenient.  So if we want to reject something like
//   1e12345678901234567890 where the exponent is too big to fit in signed
//   32 bits, we have to do some convoluted things to get the floating
//   point's magnitude after mpf_set_str has already accepted the string.
static RationalOrSpecial ParseFloat(const std::string &s)
{
   const bool negative = s.front() == '-';
   const size_t decimal_point = s.find('.');
   const size_t exponent = s.find_first_of("eE");
   if( decimal_point == std::string::npos )
   {
      if( exponent == std::string::npos )
      {
         // "123456" or "-123456"
         return AssembleDecimalFraction(s, "", "");
      }
      if( exponent == s.size() - 1 )
      {
         // "123456e"
         return Number::Type::NotANumber;
      }
      if( negative && exponent == 1 )
      {
         // "-e123456"
         return Number::Type::NotANumber;
      }

      // "123e456" or "-123e456"
      return AssembleDecimalFraction(
         s.substr(0, exponent), "", s.substr(exponent + 1));
   }
   if( exponent == std::string::npos )
   {
      if( decimal_point == 0 )
      {
         // ".123456"
         return AssembleDecimalFraction("0", s.substr(1), "");
      }
      if( negative && decimal_point == 1 )
      {
         // "-.123456"
         return AssembleDecimalFraction("-0", s.substr(2), "");
      }

      // "123.456" or "-123.456"
      return AssembleDecimalFraction(
         s.substr(0, decimal_point), s.substr(decimal_point + 1), "");
   }
   if( exponent < decimal_point )
   {
      // "e.123456"
      return Number::Type::NotANumber;
   }
   if( exponent == s.size() - 1 )
   {
      // "123456.e"
      return Number::Type::NotANumber;
   }

   assert(decimal_point != std::string::npos && exponent != std::string::npos);
   if( decimal_point == 0 )
   {
      // ".123e456"
      return AssembleDecimalFraction(
         "0",
         s.substr(decimal_point + 1, exponent - decimal_point - 1),
         s.substr(exponent + 1));
   }
   if( negative && decimal_point == 1 )
   {
      // "-.123e456"
      return AssembleDecimalFraction(
         "-0",
         s.substr(decimal_point + 1, exponent - decimal_point - 1),
         s.substr(exponent + 1));
   }

   // "12.34e56" or "-12.34e56"
   return AssembleDecimalFraction(
      s.substr(0, decimal_point),
      s.substr(decimal_point + 1, exponent - decimal_point - 1),
      s.substr(exponent + 1));
}

// Check if a string matches an exceptional value.
//
// This is done entirely by checking the first few letters in a
// case-insensitive way.
//
// This function will detect and return NaN if that's what the string
// looks like, although we don't necessarily need to do that matching
// here since those string will be parsed as NaN later.  Detecting NaN
// in this function is mostly an optimization.
Number::Type ConvertExceptionalValue(std::string_view s)
{
   if( s.size() < 3 )
      return Number::Type::Plain;
   if( (s[0] == 'i' || s[0] == 'I') &&
       (s[1] == 'n' || s[1] == 'N') &&
       (s[2] == 'f' || s[2] == 'F') )
   {
      return Number::Type::PositiveInfinity;
   }
   if( (s[0] == 'n' || s[0] == 'N') &&
       (s[1] == 'a' || s[1] == 'A') &&
       (s[2] == 'n' || s[2] == 'N') )
   {
      return Number::Type::NotANumber;
   }
   if( s.size() >= 4 &&
       s.front() == '-' &&
       (s[1] == 'i' || s[1] == 'I') &&
       (s[2] == 'n' || s[2] == 'N') &&
       (s[3] == 'f' || s[3] == 'F') )
   {
      return Number::Type::NegativeInfinity;
   }
   return Number::Type::Plain;
}

// Create a mpq_class from a mpz_class by swapping values.
static mpq_class *MoveInt(mpz_class *z)
{
   mpq_class *q = new mpq_class();
   assert(q->get_num() == 0);
   assert(q->get_den() == 1);
   mpz_swap(q->get_num_mpz_t(), z->get_mpz_t());
   return q;
}

// Helper for shift operations.  Performs left shift or right shift depending
// on whether direction is 1 or -1.
static Number *ShiftLeft(const Number &a, const Number &b, int direction)
{
   // Handle special types, mostly so that shifting by infinities will
   // result in infinities or zero, depending on direction.
   //
   // In other languages, infinities aren't integers and shifting by
   // non-integers usually result in domain error, but this language
   // tries to be more generous.
   switch( a.type() )
   {
      case Number::Type::PositiveInfinity:
         switch( b.type() )
         {
            case Number::Type::PositiveInfinity:
               return new Number(direction > 0 ? Number::Type::PositiveInfinity
                                               : Number::Type::NotANumber);
            case Number::Type::NegativeInfinity:
               return new Number(direction < 0 ? Number::Type::PositiveInfinity
                                               : Number::Type::NotANumber);
            case Number::Type::NotANumber:
               return Number::NotANumber();
            case Number::Type::Plain:
               return Number::PositiveInfinity();
         }
         UNREACHABLE();

      case Number::Type::NegativeInfinity:
         switch( b.type() )
         {
            case Number::Type::PositiveInfinity:
               return new Number(direction > 0 ? Number::Type::NegativeInfinity
                                               : Number::Type::NotANumber);
            case Number::Type::NegativeInfinity:
               return new Number(direction < 0 ? Number::Type::NegativeInfinity
                                               : Number::Type::NotANumber);
            case Number::Type::NotANumber:
               return Number::NotANumber();
            case Number::Type::Plain:
               return Number::NegativeInfinity();
         }
         UNREACHABLE();

      case Number::Type::NotANumber:
         return Number::NotANumber();

      case Number::Type::Plain:
         switch( b.type() )
         {
            case Number::Type::PositiveInfinity:
               if( direction < 0 )
                  return Number::Zero();
               return new Number(
                  IS_POSITIVE(a.value()) ? Number::Type::PositiveInfinity
                                         : Number::Type::NegativeInfinity);

            case Number::Type::NegativeInfinity:
               if( direction > 0 )
                  return Number::Zero();
               return new Number(
                  IS_POSITIVE(a.value()) ? Number::Type::PositiveInfinity
                                         : Number::Type::NegativeInfinity);

            case Number::Type::NotANumber:
               return Number::NotANumber();

            case Number::Type::Plain:
               break;
         }
         break;
   }

   const ForceInt operand(a);
   if( const int shift_value = b.ToInt();
       shift_value != Number::kConversionError &&
       abs(shift_value) <= kMaxShiftAmount )
   {
      // Shift amount is small enough.
      if( shift_value == 0 )
      {
         // Shift by zero amount.  This is normally a no-op, but we
         // still force conversion to integer for consistency with
         // other bitwise operations.
         mpq_class *q = new mpq_class();
         mpz_set(q->get_num_mpz_t(), operand.value());
         assert(q->get_den() == 1);
         return new Number(q);
      }

      mpz_class z;
      const int shift = shift_value * direction;
      if( shift > 0 )
      {
         // Shift left.
         mpz_mul_2exp(z.get_mpz_t(), operand.value(), shift);
      }
      else
      {
         // Shift right.
         mpz_tdiv_q_2exp(z.get_mpz_t(), operand.value(), -shift);
      }
      return new Number(MoveInt(&z));
   }

   // Shift amount is too large.  Return zero if input value is zero,
   // or if we are shifting right.
   if( mpz_sgn(operand.value()) == 0 || direction * sgn(b.value()) < 0 )
      return Number::Zero();

   // Shift left.
   return new Number(
      mpz_sgn(operand.value()) > 0 ? Number::Type::PositiveInfinity
                                   : Number::Type::NegativeInfinity);
}

}  // namespace

// Initialize number from a string representation.
Number::Number(std::string_view text) : type_(Type::Plain)
{
   const std::string s = CleanupSpaces(text);
   const size_t slash = s.find('/');
   if( slash == std::string::npos )
   {
      // Try parsing input as an exceptional value.
      type_ = ConvertExceptionalValue(s);
      if( type_ != Type::Plain )
         return;

      // Try parsing input as an integer.
      if( std::unique_ptr<mpz_class> z(ParseInt(s, 0)); z != nullptr )
      {
         value_.reset(MoveInt(z.get()));
         return;
      }

      // Try parsing input as a decimal floating point.
      //
      // A side effect of this fallback is that an invalid octal
      // number like "08" will be interpreted as decimal.  mpz_set_str
      // will normally reject these when it tries to detect the input
      // base (so ParseInt will fail), but we assert decimal base when
      // we do manual parsing (so ParseFloat will succeed).
      RationalOrSpecial f = ParseFloat(s);
      if( std::holds_alternative<mpq_class*>(f) )
      {
         value_.reset(std::get<mpq_class*>(f));
         return;
      }

      type_ = std::get<Number::Type>(f);
      return;
   }

   // Check that slash is not at the beginning or end of the string before
   // extracting the substrings.
   if( slash == 0 || slash == s.size() - 1 )
   {
      type_ = Type::NotANumber;
      return;
   }

   // Initialize a rational number.
   std::unique_ptr<mpz_class> numerator(ParseInt(s.substr(0, slash), 0));
   std::unique_ptr<mpz_class> denominator(ParseInt(s.substr(slash + 1), 0));
   if( numerator == nullptr || denominator == nullptr )
   {
      type_ = Type::NotANumber;
      return;
   }

   // Handle division by zero.
   if( IS_ZERO(*denominator) )
   {
      const int c = sgn(*numerator);
      if( c > 0 )
      {
         type_ = Type::PositiveInfinity;
      }
      else if( c < 0 )
      {
         type_ = Type::NegativeInfinity;
      }
      else
      {
         type_ = Type::NotANumber;
      }
      return;
   }

   assert(type_ == Type::Plain);
   value_.reset(new mpq_class());
   mpz_swap(value_->get_num_mpz_t(), numerator->get_mpz_t());
   mpz_swap(value_->get_den_mpz_t(), denominator->get_mpz_t());
   value_->canonicalize();
}

// Check if value is zero.
bool Number::IsZero() const
{
   return type_ == Type::Plain && IS_ZERO(value());
}

// Compare number against native integer.
int Number::Compare(int operand) const
{
   switch( type_ )
   {
      case Number::Type::PositiveInfinity: return 1;
      case Number::Type::NegativeInfinity: return -1;
      case Number::Type::NotANumber: return 0;
      case Number::Type::Plain: return cmp(value(), operand);
   }
   UNREACHABLE();
}

// Get string representation.
std::string Number::ToString() const
{
   switch( type_ )
   {
      case Type::PositiveInfinity: return "Infinity";
      case Type::NegativeInfinity: return "-Infinity";
      case Type::NotANumber: return "NaN";
      case Type::Plain: return value_->get_str();
   }
   UNREACHABLE();
}

// Get int representation.
int Number::ToInt() const
{
   if( type_ != Type::Plain )
      return kConversionError;

   if( const ForceInt i(*this); mpz_fits_sint_p(i.value()) )
   {
      const int value = mpz_get_si(i.value());

      // Reject lowest value negative value, since that results in a
      // situation where "value != 0 && value == -value", which may
      // have surprising behavior further down the line.
      //
      // Among the list of surprising behaviors is that we can't test
      // for "value != 0 && value == -value", because that always
      // evaluates to false.
      // https://gcc.godbolt.org/z/85fjqavcM
      if( value != std::numeric_limits<int>::lowest() )
         return value;
   }
   return kConversionError;
}

// Compute a+b.
Number *Number::Add(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
            case Type::Plain:
               return Number::PositiveInfinity();
            case Type::NegativeInfinity:
            case Type::NotANumber:
               return Number::NotANumber();
         }
         UNREACHABLE();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
            case Type::Plain:
               return Number::NegativeInfinity();
            case Type::PositiveInfinity:
            case Type::NotANumber:
               return Number::NotANumber();
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::NotANumber();
      case Type::Plain:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::PositiveInfinity();
            case Type::NegativeInfinity:
               return Number::NegativeInfinity();
            case Type::NotANumber:
               return Number::NotANumber();
            case Type::Plain:
               return new Number(new mpq_class(a.value() + b.value()));
         }
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Compute a-b.
Number *Number::Sub(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
            case Type::Plain:
               return Number::PositiveInfinity();
            case Type::PositiveInfinity:
            case Type::NotANumber:
               return Number::NotANumber();
         }
         UNREACHABLE();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
            case Type::Plain:
               return Number::NegativeInfinity();
            case Type::NegativeInfinity:
            case Type::NotANumber:
               return Number::NotANumber();
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::NotANumber();
      case Type::Plain:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::NegativeInfinity();
            case Type::NegativeInfinity:
               return Number::PositiveInfinity();
            case Type::NotANumber:
               return Number::NotANumber();
            case Type::Plain:
               return new Number(new mpq_class(a.value() - b.value()));
         }
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Compute a*b.
Number *Number::Mul(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::PositiveInfinity();
            case Type::NegativeInfinity:
               return Number::NegativeInfinity();
            case Type::Plain:
               return Mul(b, a);
            case Type::NotANumber:
               return Number::NotANumber();
         }
         UNREACHABLE();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::NegativeInfinity();
            case Type::NegativeInfinity:
               return Number::PositiveInfinity();
            case Type::Plain:
               return Mul(b, a);
            case Type::NotANumber:
               return Number::NotANumber();
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::NotANumber();
      case Type::Plain:
         if( IS_POSITIVE(a.value()) )
         {
            switch( b.type() )
            {
               case Type::PositiveInfinity:
                  return Number::PositiveInfinity();
               case Type::NegativeInfinity:
                  return Number::NegativeInfinity();
               case Type::NotANumber:
                  return Number::NotANumber();
               case Type::Plain:
                  break;
            }
         }
         else if( IS_NEGATIVE(a.value()) )
         {
            switch( b.type() )
            {
               case Type::PositiveInfinity:
                  return Number::NegativeInfinity();
               case Type::NegativeInfinity:
                  return Number::PositiveInfinity();
               case Type::NotANumber:
                  return Number::NotANumber();
               case Type::Plain:
                  break;
            }
         }
         else
         {
            // Note that zero multiplied by infinity results in NaN,
            // as opposed to zero.
            switch( b.type() )
            {
               case Type::PositiveInfinity:
               case Type::NegativeInfinity:
               case Type::NotANumber:
                  return Number::NotANumber();
               case Type::Plain:
                  return Number::Zero();
            }
            UNREACHABLE();
         }
         break;
   }
   return new Number(new mpq_class(a.value() * b.value()));
}

// Compute a/b.
Number *Number::Div(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
            case Type::NegativeInfinity:
            case Type::NotANumber:
               return Number::NotANumber();
            case Type::Plain:
               return new Number(
                  IS_POSITIVE_OR_ZERO(b.value()) ? Type::PositiveInfinity
                                                 : Type::NegativeInfinity);
         }
         UNREACHABLE();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
            case Type::NegativeInfinity:
            case Type::NotANumber:
               return Number::NotANumber();
            case Type::Plain:
               return new Number(
                  IS_POSITIVE_OR_ZERO(b.value()) ? Type::NegativeInfinity
                                                 : Type::PositiveInfinity);
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::NotANumber();
      case Type::Plain:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
            case Type::NegativeInfinity:
               return Number::Zero();
            case Type::NotANumber:
               return Number::NotANumber();
            case Type::Plain:
               break;
         }
         break;
   }
   if( IS_ZERO(b.value()) )
   {
      return new Number(
         IS_ZERO(a.value()) ? Type::NotANumber
                            : IS_POSITIVE(a.value()) ? Type::PositiveInfinity
                                                     : Type::NegativeInfinity);
   }
   return new Number(new mpq_class(a.value() / b.value()));
}

// Compute a//b.
//
// We always round toward zero (truncating), which is consistent with
// C and C++.  Most languages also round toward zero according to
// https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3724r0.html#language-support
//
// Ruby is not listed in that table, but it rounds toward negative
// infinity.  I thought about making this round toward negative infinity
// for consistency with Ruby, but personally I find rounding toward zero
// to be more intuitive (because "(-1)/2 == -(1/2)"), so here we are
// going with rounding toward zero.
Number *Number::IDiv(const Number &a, const Number &b)
{
   Number *r = Div(a, b);
   switch( r->type() )
   {
      case Type::PositiveInfinity:
      case Type::NegativeInfinity:
      case Type::NotANumber:
         return r;
      case Type::Plain:
         break;
   }
   if( r->value().get_den() == 1 )
      return r;

   mpz_t q;
   mpz_init(q);
   mpz_tdiv_q(q, r->value().get_num_mpz_t(), r->value().get_den_mpz_t());

   mpz_swap(r->value_->get_num_mpz_t(), q);
   mpz_set_ui(r->value_->get_den_mpz_t(), 1);
   mpz_clear(q);
   return r;
}

// Compute a%b.
Number *Number::Mod(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
      case Type::NegativeInfinity:
      case Type::NotANumber:
         return Number::NotANumber();
      case Type::Plain:
         break;
   }
   switch( b.type() )
   {
      case Type::PositiveInfinity:
      case Type::NegativeInfinity:
         return new Number(new mpq_class(a.value()));
      case Type::NotANumber:
         return Number::NotANumber();
      case Type::Plain:
         if( IS_ZERO(b.value().get_num()) )
            return Number::NotANumber();

         if( a.type() == Type::Plain &&
             a.value().get_den() == 1 &&
             b.value().get_den() == 1 )
         {
            // Fast path when both sides are integers.
            return new Number(
               new mpq_class(a.value().get_num() % b.value().get_num()));
         }
         break;
   }

   // Perform integer division.  Resulting type must be plain because both
   // "a" and "b" are plain, and "b" is not zero so we won't get infinities.
   Number *r = IDiv(a, b);
   assert(r->type() == Type::Plain);

   mpq_class remainder(a.value() - r->value() * b.value());
   mpq_swap(r->value_->get_mpq_t(), remainder.get_mpq_t());
   return r;
}

// Compute a<<b.
Number *Number::BitwiseLeftShift(const Number &a, const Number &b)
{
   return ShiftLeft(a, b, 1);
}

// Compute a>>b.
Number *Number::BitwiseRightShift(const Number &a, const Number &b)
{
   return ShiftLeft(a, b, -1);
}

// Compute a&b.
Number *Number::BitwiseAnd(const Number &a, const Number &b)
{
   if( a.type() != Type::Plain || b.type() != Type::Plain )
      return Number::NotANumber();
   mpz_class z;
   mpz_and(z.get_mpz_t(), ForceInt(a).value(), ForceInt(b).value());
   return new Number(MoveInt(&z));
}

// Compute a|b.
Number *Number::BitwiseOr(const Number &a, const Number &b)
{
   if( a.type() != Type::Plain || b.type() != Type::Plain )
      return Number::NotANumber();
   mpz_class z;
   mpz_ior(z.get_mpz_t(), ForceInt(a).value(), ForceInt(b).value());
   return new Number(MoveInt(&z));
}

// Compute a^b.
Number *Number::BitwiseXor(const Number &a, const Number &b)
{
   if( a.type() != Type::Plain || b.type() != Type::Plain )
      return Number::NotANumber();
   mpz_class z;
   mpz_xor(z.get_mpz_t(), ForceInt(a).value(), ForceInt(b).value());
   return new Number(MoveInt(&z));
}

// Compute a<b.
Number *Number::LessThan(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         return Number::Zero();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
            case Type::Plain:
               return Number::One();
            case Type::NegativeInfinity:
            case Type::NotANumber:
               return Number::Zero();
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::Zero();
      case Type::Plain:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::One();
            case Type::NegativeInfinity:
            case Type::NotANumber:
               return Number::Zero();
            case Type::Plain:
               return new Number(new mpq_class(
                  cmp(a.value(), b.value()) < 0 ? 1 : 0));
         }
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Compute a<=b.
Number *Number::LessThanOrEqualTo(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::One();
            case Type::NegativeInfinity:
            case Type::NotANumber:
            case Type::Plain:
               return Number::Zero();
         }
         UNREACHABLE();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
            case Type::PositiveInfinity:
            case Type::Plain:
               return Number::One();
            case Type::NotANumber:
               return Number::Zero();
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::Zero();
      case Type::Plain:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
            case Type::NotANumber:
               return Number::Zero();
            case Type::PositiveInfinity:
               return Number::One();
            case Type::Plain:
               return new Number(new mpq_class(
                  cmp(a.value(), b.value()) <= 0 ? 1 : 0));
         }
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Compute a==b.
Number *Number::EqualTo(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::One();
            case Type::NegativeInfinity:
            case Type::NotANumber:
            case Type::Plain:
               return Number::Zero();
         }
         UNREACHABLE();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
               return Number::One();
            case Type::PositiveInfinity:
            case Type::NotANumber:
            case Type::Plain:
               return Number::Zero();
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::Zero();
      case Type::Plain:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
            case Type::PositiveInfinity:
            case Type::NotANumber:
               return Number::Zero();
            case Type::Plain:
               return new Number(new mpq_class(
                  cmp(a.value(), b.value()) == 0 ? 1 : 0));
         }
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Compute a!=b.
Number *Number::NotEqualTo(const Number &a, const Number &b)
{
   switch( a.type() )
   {
      case Type::PositiveInfinity:
         switch( b.type() )
         {
            case Type::PositiveInfinity:
               return Number::Zero();
            case Type::NegativeInfinity:
            case Type::NotANumber:
            case Type::Plain:
               return Number::One();
         }
         UNREACHABLE();
      case Type::NegativeInfinity:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
               return Number::Zero();
            case Type::PositiveInfinity:
            case Type::NotANumber:
            case Type::Plain:
               return Number::One();
         }
         UNREACHABLE();
      case Type::NotANumber:
         return Number::One();
      case Type::Plain:
         switch( b.type() )
         {
            case Type::NegativeInfinity:
            case Type::PositiveInfinity:
            case Type::NotANumber:
               return Number::One();
            case Type::Plain:
               return new Number(new mpq_class(
                  cmp(a.value(), b.value()) != 0 ? 1 : 0));
         }
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Convert a number to integer by truncating toward zero.
Number *Number::TruncateTowardZero(const Number &n)
{
   if( n.type() != Type::Plain )
      return Number::NotANumber();
   const ForceInt i(n);
   mpq_class *q = new mpq_class();
   mpz_set(q->get_num_mpz_t(), i.value());
   assert(q->get_den() == 1);
   return new Number(q);
}

// Convert absolute value of number to sequence of bytes,
// most significant byte first.
std::string Number::ToBigEndianBytes(const Number &n)
{
   if( n.type() != Type::Plain )
      return std::string();
   const ForceInt i(n);
   if( mpz_sgn(i.value()) == 0 )
      return std::string(1, 0);
   size_t size;
   void *block = mpz_export(nullptr, &size, 1, 1, 0, 0, i.value());
   const std::string r(reinterpret_cast<const char*>(block), size);
   free(block);
   return r;
}

// Convert absolute value of number to sequence of bytes,
// least significant byte first.
std::string Number::ToLittleEndianBytes(const Number &n)
{
   if( n.type() != Type::Plain )
      return std::string();
   const ForceInt i(n);
   if( mpz_sgn(i.value()) == 0 )
      return std::string(1, 0);
   size_t size;
   void *block = mpz_export(nullptr, &size, -1, 1, 0, 0, i.value());
   const std::string r(reinterpret_cast<const char*>(block), size);
   free(block);
   return r;
}

Number *Number::FromBigEndianBytes(const std::string &s)
{
   if( s.empty() )
      return Number::NotANumber();
   mpq_class *q = new mpq_class();
   mpz_import(q->get_num_mpz_t(), s.size(), 1, 1, 0, 0, s.data());
   return new Number(q);
}

Number *Number::FromLittleEndianBytes(const std::string &s)
{
   if( s.empty() )
      return Number::NotANumber();
   mpq_class *q = new mpq_class();
   mpz_import(q->get_num_mpz_t(), s.size(), -1, 1, 0, 0, s.data());
   return new Number(q);
}

// Check if both numerator and denominator fits in specified number of bits.
bool Number::FitsGeneric(const Number &n, int bits)
{
   switch( n.type() )
   {
      case Number::Type::Plain:
         return FitsInFiniteBits(n.value(), bits);
      case Number::Type::PositiveInfinity:
      case Number::Type::NegativeInfinity:
      case Number::Type::NotANumber:
         return true;
   }
   UNREACHABLE();
}

// Check if both numerator and denominator fits in double mantissa bits.
bool Number::FitsDouble(const Number &n)
{
   return FitsGeneric(n, DBL_MANT_DIG);
}

// Create an approximation of a rational number, prioritizing accuracy.
Number *Number::ReducePrecision(const Number &n, int bits)
{
   switch( n.type() )
   {
      case Number::Type::Plain:
         {
            mpq_class *q = Approximate(n.value(), bits);
            if( q != nullptr )
               return new Number(q);
         }
         assert(IS_NONZERO(n.value()));
         return IS_POSITIVE(n.value()) ? PositiveInfinity()
                                       : NegativeInfinity();

      case Number::Type::PositiveInfinity: return PositiveInfinity();
      case Number::Type::NegativeInfinity: return NegativeInfinity();
      case Number::Type::NotANumber: return NotANumber();
   }
   UNREACHABLE();
}

// Create an approximation of a rational number, prioritizing speed.
Number *Number::FastReducePrecision(const Number &n)
{
   switch( n.type() )
   {
      case Number::Type::Plain:
         {
            mpq_class *q = FastApproximate(n.value());
            if( q != nullptr )
               return new Number(q);
         }
         assert(IS_NONZERO(n.value()));
         return IS_POSITIVE(n.value()) ? PositiveInfinity()
                                       : NegativeInfinity();

      case Number::Type::PositiveInfinity: return PositiveInfinity();
      case Number::Type::NegativeInfinity: return NegativeInfinity();
      case Number::Type::NotANumber: return NotANumber();
   }
   UNREACHABLE();
}

}  // namespace stutter

#include"number.h"

#include<assert.h>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

// Create a new number from string, then return the string representation of
// what was initialized.
static std::string ParseString(const char *s)
{
   Number number{s};
   return number.ToString();
}

// Take ownership of a number, convert it to string, and discard the number.
static std::string ToString(Number *n)
{
   std::unique_ptr<Number> x(n);
   assert(x != nullptr);
   return x->ToString();
}

// Check various unparsable numbers.
static void TestError()
{
   assert(ParseString("") == "NaN");
   assert(ParseString("one") == "NaN");

   assert(ParseString("/") == "NaN");
   assert(ParseString("/1") == "NaN");
   assert(ParseString("1/") == "NaN");
   assert(ParseString(" / ") == "NaN");
   assert(ParseString("1//1") == "NaN");

   assert(ParseString("-/+") == "NaN");
   assert(ParseString("+/-") == "NaN");
   assert(ParseString(" - / - ") == "NaN");
   assert(ParseString("\t+\t/\t+\t") == "NaN");

   assert(ParseString("0xg") == "NaN");
   assert(ParseString("0b2") == "NaN");
   assert(ParseString("0a") == "NaN");
}

// Check various exceptional values.
static void TestExceptions()
{
   assert(ParseString("0/0") == "NaN");
   assert(ParseString("1/0") == "Infinity");
   assert(ParseString("-1/0") == "-Infinity");

   assert(ParseString("NaN") == "NaN");
   assert(ParseString("   NaN") == "NaN");
   assert(ParseString("NaN\n") == "NaN");
   assert(ParseString("NAN") == "NaN");
   assert(ParseString("nan") == "NaN");

   assert(ParseString("Infinity") == "Infinity");
   assert(ParseString(" +Infinity") == "Infinity");
   assert(ParseString("\t-Infinity ") == "-Infinity");
   assert(ParseString("+i+n+f+i+n+i+t+y+") == "Infinity");

   assert(ParseString("INF") == "Infinity");
   assert(ParseString(" +inf") == "Infinity");
   assert(ParseString("-inf ") == "-Infinity");
   assert(ParseString("-INF ") == "-Infinity");
   assert(ParseString("- i n f i n i t y") == "-Infinity");
}

// Check various integer values.
static void TestInteger()
{
   assert(ParseString("1") == "1");
   assert(ParseString("  2") == "2");
   assert(ParseString("3  ") == "3");
   assert(ParseString(" -4 ") == "-4");
   assert(ParseString(" +5 ") == "5");
   assert(ParseString(" + 6 ") == "6");
   assert(ParseString("\t7\r\n") == "7");
   assert(ParseString("\f\v\n8 \t") == "8");

   assert(ParseString("0100") == "64");
   assert(ParseString("0b100") == "4");
   assert(ParseString("0x100") == "256");

   assert(ParseString("0b") == "0");
   assert(ParseString("0x") == "0");

   assert(ParseString("1234567890 1234567890 1234567890") ==
          "123456789012345678901234567890");

   // Invalid octal numbers are interpreted as decimal.  See comments in
   // Number constructor for why these are accepted.  Beware that this is a
   // feature due to our implementation detail and isn't commonly expected
   // behavior.  Both strtol and mpz_set_str will reject these.
   assert(ParseString("0890") == "890");
   assert(ParseString("0123456789") == "123456789");
}

// Check various rational values.
//
// This is mainly to check handling of slashes.  The numerators and
// denominators are parsed the same way, so we don't need to check
// all the
static void TestRational()
{
   assert(ParseString("1/2") == "1/2");
   assert(ParseString("- 3 / 4 ") == "-3/4");
   assert(ParseString("5 / -6 ") == "-5/6");
   assert(ParseString("3 / 9 ") == "1/3");
   assert(ParseString("-4 / -16 ") == "1/4");
   assert(ParseString("0b11 / 0x11") == "3/17");
   assert(ParseString("/") == "NaN");
}

// Check float parsing.
static void TestFloat()
{
   assert(ParseString("0.5") == "1/2");
   assert(ParseString("-0.5") == "-1/2");
   assert(ParseString("1e3") == "1000");
   assert(ParseString("1 e + 4") == "10000");
   assert(ParseString("1 E - 4") == "1/10000");
   assert(ParseString("-01E -04") == "-1/10000");

   assert(ParseString(".0") == "0");
   assert(ParseString(".") == "0");
   assert(ParseString("-.") == "0");
   assert(ParseString("+.") == "0");
   assert(ParseString(".1") == "1/10");
   assert(ParseString("1.") == "1");
   assert(ParseString("0.2") == "1/5");
   assert(ParseString("-.6") == "-3/5");
   assert(ParseString("3.19") == "319/100");
   assert(ParseString("-5.17e9") == "-5170000000");
   assert(ParseString("5.17e-9") == "517/100000000000");
   assert(ParseString(".7e2") == "70");
   assert(ParseString("-.7e-2") == "-7/1000");

   assert(ParseString("--3") == "NaN");
   assert(ParseString("--3.") == "NaN");
   assert(ParseString("--.3") == "NaN");
   assert(ParseString("--3.3") == "NaN");

   assert(ParseString("e") == "NaN");
   assert(ParseString("e3") == "NaN");
   assert(ParseString("e-") == "NaN");
   assert(ParseString("e-3") == "NaN");
   assert(ParseString("ee") == "NaN");
   assert(ParseString("-e") == "NaN");
   assert(ParseString("-e3") == "NaN");
   assert(ParseString("-e-") == "NaN");
   assert(ParseString("-e-3") == "NaN");
   assert(ParseString("-e-e") == "NaN");

   assert(ParseString("3e") == "NaN");
   assert(ParseString("3.e") == "NaN");
   assert(ParseString("3ee") == "NaN");
   assert(ParseString("3.ee") == "NaN");

   assert(ParseString("e.") == "NaN");
   assert(ParseString("e.3") == "NaN");
   assert(ParseString("-e.3") == "NaN");
   assert(ParseString("e-.3") == "NaN");
   assert(ParseString("e.-3") == "NaN");

   assert(ParseString("3.4.5") == "NaN");
   assert(ParseString("3.-4") == "NaN");

   assert(ParseString("3e1234567890") == "Infinity");
   assert(ParseString("3e12345678901234567890") == "Infinity");
   assert(ParseString("-3e1234567890") == "-Infinity");
   assert(ParseString("-3e12345678901234567890") == "-Infinity");
   const std::string lowest(std::to_string(std::numeric_limits<int>::lowest()));
   assert(ParseString(("3e" + lowest).c_str()) == "0");
   assert(ParseString(("-3e" + lowest).c_str()) == "0");
   assert(ParseString("3e-1234567890") == "0");
   assert(ParseString("-3e-1234567890") == "0");
   assert(ParseString("3e-12345678901234567890") == "0");
   assert(ParseString("-3e-12345678901234567890") == "0");
}

// Verify that ANSI color codes are ignored.
static void TestColor()
{
   assert(ParseString("\x1b[0m") == "NaN");
   assert(ParseString("\x1b[31m42\x1b[0m") == "42");
   assert(ParseString("\x1b[91mI\x1b[92mN\x1b[94mF\x1b[0m") == "Infinity");
}

// Check copy constructor.
static void TestCopy()
{
   std::unique_ptr<Number> a(new Number(""));
   std::unique_ptr<Number> b(new Number(*a));
   assert(b->type() == Number::Type::NotANumber);
   a.reset();
   assert(b->type() == Number::Type::NotANumber);

   a.reset(new Number("1"));
   b.reset(new Number(*a));
   assert(b->type() == Number::Type::Plain);
   assert(b->ToString() == "1");
   a.reset();
   assert(b->type() == Number::Type::Plain);
   assert(b->ToString() == "1");

   a.reset(new Number(" - 2 / 3 "));
   b.reset(new Number(*a));
   assert(b->type() == Number::Type::Plain);
   assert(b->ToString() == "-2/3");
   a.reset();
   assert(b->type() == Number::Type::Plain);
   assert(b->ToString() == "-2/3");

   a.reset(new Number("1/0"));
   b.reset(new Number(*a));
   assert(b->type() == Number::Type::PositiveInfinity);
   assert(b->ToString() == "Infinity");
   a.reset();
   assert(b->type() == Number::Type::PositiveInfinity);
   assert(b->ToString() == "Infinity");

   a.reset(new Number("-4/0"));
   b.reset(new Number(*a));
   assert(b->type() == Number::Type::NegativeInfinity);
   assert(b->ToString() == "-Infinity");
   a.reset();
   assert(b->type() == Number::Type::NegativeInfinity);
   assert(b->ToString() == "-Infinity");
}

// Check conversion to native integer.
static void TestToInt()
{
   assert(Number::kConversionError < 0);
   assert(Number("").ToInt() == Number::kConversionError);
   assert(Number("inf").ToInt() == Number::kConversionError);
   assert(Number("-inf").ToInt() == Number::kConversionError);
   assert(Number("nan").ToInt() == Number::kConversionError);

   assert(Number("0").ToInt() == 0);
   assert(Number("1").ToInt() == 1);
   assert(Number("-1").ToInt() == -1);
   assert(Number("  0x 7fff ffff").ToInt() == 2147483647);
   assert(Number("- 0x 7fff ffff").ToInt() == -2147483647);
   assert(Number("12345678901234567890").ToInt() == Number::kConversionError);
   assert(Number("-12345678901234567890").ToInt() == Number::kConversionError);

   assert(Number("1/2").ToInt() == 0);
   assert(Number("3/2").ToInt() == 1);
   assert(Number("111/11").ToInt() == 10);
   assert(Number("-1/2").ToInt() == 0);
   assert(Number("-3/2").ToInt() == -1);
   assert(Number("-111/11").ToInt() == -10);
   assert(Number("1234567890 1 234 567 890 / 10 000 000 000").ToInt() ==
          1234567890);
   assert(Number("-1234567890 1 234 567 890 / 10 000 000 000").ToInt() ==
          -1234567890);

   assert(Number(std::to_string(Number::kConversionError)).ToInt() ==
          Number::kConversionError);
   assert(Number(std::to_string(std::numeric_limits<int>::lowest())).ToInt() ==
          Number::kConversionError);
}

// Check zero test.
static void TestIsZero()
{
   assert(Number("0").IsZero());
   assert(Number(" 0 ").IsZero());
   assert(Number(" 0 / 42 ").IsZero());

   assert(!Number("1").IsZero());
   assert(!Number("").IsZero());
   assert(!Number("nan").IsZero());
   assert(!Number("inf").IsZero());
   assert(!Number("-inf").IsZero());

   assert(!Number("0").IsNonZero());
   assert(!Number(" 0 ").IsNonZero());
   assert(!Number(" 0 / 42 ").IsNonZero());

   assert(Number("1").IsNonZero());
   assert(Number("").IsNonZero());
   assert(Number("nan").IsNonZero());
   assert(Number("inf").IsNonZero());
   assert(Number("-inf").IsNonZero());
}

// Test comparison.
static void TestCompare()
{
   assert(Number("").Compare(0) == 0);
   assert(Number("NaN").Compare(0) == 0);
   assert(Number("inf").Compare(0) > 0);
   assert(Number("-inf").Compare(0) < 0);

   assert(Number("0").Compare(0) == 0);
   assert(Number("1").Compare(0) > 0);
   assert(Number("-1").Compare(0) < 0);
   assert(Number("0").Compare(1) < 0);
   assert(Number("1").Compare(1) == 0);
   assert(Number("-1").Compare(1) < 0);
   assert(Number("0").Compare(-1) > 0);
   assert(Number("1").Compare(-1) > 0);
   assert(Number("-1").Compare(-1) == 0);
   assert(Number("0x80000000").Compare(0x7fffffff) > 0);
   assert(Number("-0x80000000").Compare(-0x7fffffff) < 0);
   assert(Number("1e100").Compare(0x7fffffff) > 0);
   assert(Number("1e-100").Compare(0x7fffffff) < 0);
   assert(Number("-1e100").Compare(-0x7fffffff) < 0);
   assert(Number("-1e-100").Compare(-0x7fffffff) > 0);
}

// Check Zero() and One() functions
static void TestZeroOne()
{
   std::unique_ptr<Number> n(Number::Zero());
   assert(n->IsZero());
   assert(n->ToString() == "0");
   n.reset(Number::One());
   assert(!(n->IsZero()));
   assert(n->ToString() == "1");
}

// Truncate a number toward zero and return the resulting number.
static std::string Truncate(std::string_view input)
{
   std::unique_ptr<Number> n(Number::TruncateTowardZero(Number(input)));
   return n->ToString();
}

// Check conversion to integer.
static void TestTruncateTowardZero()
{
   assert(Truncate("") == "NaN");
   assert(Truncate("+inf") == "NaN");
   assert(Truncate("-inf") == "NaN");

   assert(Truncate("0") == "0");
   assert(Truncate("1") == "1");
   assert(Truncate("-1") == "-1");
   assert(Truncate("0x10") == "16");
   assert(Truncate("-0x10") == "-16");

   assert(Truncate("1/2") == "0");
   assert(Truncate("9/4") == "2");
   assert(Truncate("-1/2") == "0");
   assert(Truncate("-9/4") == "-2");
}

// Wrapper for testing arithmetic operations.  This is a function that
// allocates operands and results, and compares the result against
// some expected string.  We then wrap this inside a macro that hooks
// up with assert() to avoid some boilerplate.
//
// We could have implemented the entire function as a macro, but doing
// it this way reduces compile time.
static bool TestOp(Number* (*func)(const Number&, const Number&),
                   const char *a,
                   const char *b,
                   const char *expected)
{
   const Number operand1(a);
   const Number operand2(b);

   // Save string representations of the operands.  We will compare these
   // with the string representations afterwards.  This is to check that
   // "func" did not modify the operands.  This is worth checking since some
   // of the internal operations perform buffer swaps instead of copies, and
   // we want to make sure that all swaps were done against temporaries.
   const std::string original_operand1 = operand1.ToString();
   const std::string original_operand2 = operand2.ToString();

   std::unique_ptr<Number> result(func(operand1, operand2));
   return result->ToString() == expected &&
          operand1.ToString() == original_operand1 &&
          operand2.ToString() == original_operand2;
}
#define TEST_OP(func, a, b, expected) \
   assert(TestOp(Number::func, a, b, expected));

// Test arithmetic operations.

static void TestAdd()
{
   TEST_OP(Add, "1",    "1",    "2");
   TEST_OP(Add, "1/3",  "1/6",  "1/2");
   TEST_OP(Add, "1/6",  "1/6",  "1/3");
   TEST_OP(Add, "0.1",  "0.2",  "3/10");
   TEST_OP(Add, "0",    "inf",  "Infinity");
   TEST_OP(Add, "0",    "-inf", "-Infinity");
   TEST_OP(Add, "0",    "nan",  "NaN");

   TEST_OP(Add, "inf",  "0",    "Infinity");
   TEST_OP(Add, "inf",  "inf",  "Infinity");
   TEST_OP(Add, "inf",  "-inf", "NaN");
   TEST_OP(Add, "inf",  "nan",  "NaN");

   TEST_OP(Add, "-inf", "0",    "-Infinity");
   TEST_OP(Add, "-inf", "inf",  "NaN");
   TEST_OP(Add, "-inf", "-inf", "-Infinity");
   TEST_OP(Add, "-inf", "nan",  "NaN");

   TEST_OP(Add, "nan",  "0",    "NaN");
   TEST_OP(Add, "nan",  "inf",  "NaN");
   TEST_OP(Add, "nan",  "-inf", "NaN");
   TEST_OP(Add, "nan",  "nan",  "NaN");
}

static void TestSub()
{
   TEST_OP(Sub, "1",    "1",    "0");
   TEST_OP(Sub, "1/4",  "1/6",  "1/12");
   TEST_OP(Sub, "0",    "inf",  "-Infinity");
   TEST_OP(Sub, "0",    "-inf", "Infinity");
   TEST_OP(Sub, "0",    "nan",  "NaN");

   TEST_OP(Sub, "inf",  "0",    "Infinity");
   TEST_OP(Sub, "inf",  "inf",  "NaN");
   TEST_OP(Sub, "inf",  "-inf", "Infinity");
   TEST_OP(Sub, "inf",  "nan",  "NaN");

   TEST_OP(Sub, "-inf", "0",    "-Infinity");
   TEST_OP(Sub, "-inf", "inf",  "-Infinity");
   TEST_OP(Sub, "-inf", "-inf", "NaN");
   TEST_OP(Sub, "-inf", "nan",  "NaN");

   TEST_OP(Sub, "nan",  "0",    "NaN");
   TEST_OP(Sub, "nan",  "inf",  "NaN");
   TEST_OP(Sub, "nan",  "-inf", "NaN");
   TEST_OP(Sub, "nan",  "nan",  "NaN");
}

static void TestMul()
{
   TEST_OP(Mul, "2",    "3",    "6");
   TEST_OP(Mul, "2",    "0",    "0");
   TEST_OP(Mul, "2",    "-3",   "-6");
   TEST_OP(Mul, "2",    "inf",  "Infinity");
   TEST_OP(Mul, "2",    "-inf", "-Infinity");
   TEST_OP(Mul, "2",    "nan",  "NaN");

   TEST_OP(Mul, "-2",   "3",    "-6");
   TEST_OP(Mul, "-2",   "0",    "0");
   TEST_OP(Mul, "-2",   "-3",   "6");
   TEST_OP(Mul, "-2",   "inf",  "-Infinity");
   TEST_OP(Mul, "-2",   "-inf", "Infinity");
   TEST_OP(Mul, "-2",   "nan",  "NaN");

   TEST_OP(Mul, "0",    "3",    "0");
   TEST_OP(Mul, "0",    "0",    "0");
   TEST_OP(Mul, "0",    "-3",   "0");
   TEST_OP(Mul, "0",    "inf",  "NaN");
   TEST_OP(Mul, "0",    "-inf", "NaN");
   TEST_OP(Mul, "0",    "nan",  "NaN");

   TEST_OP(Mul, "2/3",  "3/4",  "1/2");
   TEST_OP(Mul, "2/5",  "-3/7", "-6/35");
   TEST_OP(Mul, "2/5",  "5",    "2");
   TEST_OP(Mul, "-8/3", "6",    "-16");

   TEST_OP(Mul, "inf",  "3",    "Infinity");
   TEST_OP(Mul, "inf",  "0",    "NaN");
   TEST_OP(Mul, "inf",  "-3",   "-Infinity");
   TEST_OP(Mul, "inf",  "inf",  "Infinity");
   TEST_OP(Mul, "inf",  "-inf", "-Infinity");
   TEST_OP(Mul, "inf",  "nan",  "NaN");

   TEST_OP(Mul, "-inf", "3",    "-Infinity");
   TEST_OP(Mul, "-inf", "0",    "NaN");
   TEST_OP(Mul, "-inf", "-3",   "Infinity");
   TEST_OP(Mul, "-inf", "inf",  "-Infinity");
   TEST_OP(Mul, "-inf", "-inf", "Infinity");
   TEST_OP(Mul, "-inf", "nan",  "NaN");

   TEST_OP(Mul, "nan",  "3",    "NaN");
   TEST_OP(Mul, "nan",  "0",    "NaN");
   TEST_OP(Mul, "nan",  "-3",   "NaN");
   TEST_OP(Mul, "nan",  "inf",  "NaN");
   TEST_OP(Mul, "nan",  "-inf", "NaN");
   TEST_OP(Mul, "nan",  "nan",  "NaN");
}

static void TestDiv()
{
   TEST_OP(Div, "2",    "3",    "2/3");
   TEST_OP(Div, "2",    "0",    "Infinity");
   TEST_OP(Div, "2",    "-3",   "-2/3");
   TEST_OP(Div, "2",    "inf",  "0");
   TEST_OP(Div, "2",    "-inf", "0");
   TEST_OP(Div, "2",    "nan",  "NaN");

   TEST_OP(Div, "-2",   "3",    "-2/3");
   TEST_OP(Div, "-2",   "0",    "-Infinity");
   TEST_OP(Div, "-2",   "-3",   "2/3");
   TEST_OP(Div, "-2",   "inf",  "0");
   TEST_OP(Div, "-2",   "-inf", "0");
   TEST_OP(Div, "-2",   "nan",  "NaN");

   TEST_OP(Div, "0",    "3",    "0");
   TEST_OP(Div, "0",    "0",    "NaN");
   TEST_OP(Div, "0",    "-3",   "0");
   TEST_OP(Div, "0",    "inf",  "0");
   TEST_OP(Div, "0",    "-inf", "0");
   TEST_OP(Div, "0",    "nan",  "NaN");

   TEST_OP(Div, "2",    "1/3",  "6");
   TEST_OP(Div, "2",    "4/5",  "5/2");
   TEST_OP(Div, "2/3",  "2",    "1/3");
   TEST_OP(Div, "2/3",  "4/5",  "5/6");
   TEST_OP(Div, "2/3",  "2/3",  "1");

   TEST_OP(Div, "2",    "-1/3", "-6");
   TEST_OP(Div, "2",    "-4/5", "-5/2");
   TEST_OP(Div, "2/3",  "-2",   "-1/3");
   TEST_OP(Div, "2/3",  "-4/5", "-5/6");
   TEST_OP(Div, "2/3",  "-2/3", "-1");

   TEST_OP(Div, "-2",   "1/3",  "-6");
   TEST_OP(Div, "-2",   "4/5",  "-5/2");
   TEST_OP(Div, "-2/3", "2",    "-1/3");
   TEST_OP(Div, "-2/3", "4/5",  "-5/6");
   TEST_OP(Div, "-2/3", "2/3",  "-1");

   TEST_OP(Div, "-2",   "-1/3", "6");
   TEST_OP(Div, "-2",   "-4/5", "5/2");
   TEST_OP(Div, "-2/3", "-2",   "1/3");
   TEST_OP(Div, "-2/3", "-4/5", "5/6");
   TEST_OP(Div, "-2/3", "-2/3", "1");

   TEST_OP(Div, "inf",  "3",    "Infinity");
   TEST_OP(Div, "inf",  "0",    "Infinity");
   TEST_OP(Div, "inf",  "-3",   "-Infinity");
   TEST_OP(Div, "inf",  "inf",  "NaN");
   TEST_OP(Div, "inf",  "-inf", "NaN");
   TEST_OP(Div, "inf",  "nan",  "NaN");

   TEST_OP(Div, "-inf", "3",    "-Infinity");
   TEST_OP(Div, "-inf", "0",    "-Infinity");
   TEST_OP(Div, "-inf", "-3",   "Infinity");
   TEST_OP(Div, "-inf", "inf",  "NaN");
   TEST_OP(Div, "-inf", "-inf", "NaN");
   TEST_OP(Div, "-inf", "nan",  "NaN");

   TEST_OP(Div, "nan",  "3",    "NaN");
   TEST_OP(Div, "nan",  "0",    "NaN");
   TEST_OP(Div, "nan",  "-3",   "NaN");
   TEST_OP(Div, "nan",  "inf",  "NaN");
   TEST_OP(Div, "nan",  "-inf", "NaN");
   TEST_OP(Div, "nan",  "nan",  "NaN");
}

static void TestIDiv()
{
   TEST_OP(IDiv, "6",    "3",    "2");
   TEST_OP(IDiv, "6",    "-3",   "-2");
   TEST_OP(IDiv, "6",    "5",    "1");
   TEST_OP(IDiv, "6",    "-5",   "-1");
   TEST_OP(IDiv, "6",    "7",    "0");
   TEST_OP(IDiv, "6",    "-7",   "0");
   TEST_OP(IDiv, "6",    "0",    "Infinity");
   TEST_OP(IDiv, "6",    "inf",  "0");
   TEST_OP(IDiv, "6",    "-inf", "0");
   TEST_OP(IDiv, "6",    "nan",  "NaN");

   TEST_OP(IDiv, "-6",   "3",    "-2");
   TEST_OP(IDiv, "-6",   "-3",   "2");
   TEST_OP(IDiv, "-6",   "5",    "-1");
   TEST_OP(IDiv, "-6",   "-5",   "1");
   TEST_OP(IDiv, "-6",   "7",    "0");
   TEST_OP(IDiv, "-6",   "-7",   "0");
   TEST_OP(IDiv, "-6",   "0",    "-Infinity");
   TEST_OP(IDiv, "-6",   "inf",  "0");
   TEST_OP(IDiv, "-6",   "-inf", "0");
   TEST_OP(IDiv, "-6",   "nan",  "NaN");

   TEST_OP(IDiv, "0",    "3",    "0");
   TEST_OP(IDiv, "0",    "-3",   "0");
   TEST_OP(IDiv, "0",    "0",    "NaN");
   TEST_OP(IDiv, "0",    "inf",  "0");
   TEST_OP(IDiv, "0",    "-inf", "0");
   TEST_OP(IDiv, "0",    "nan",  "NaN");

   TEST_OP(IDiv, "3",    "2/3",  "4");
   TEST_OP(IDiv, "4",    "2/3",  "6");
   TEST_OP(IDiv, "5",    "2/3",  "7");
   TEST_OP(IDiv, "6/4",  "3/4",  "2");
   TEST_OP(IDiv, "7/4",  "3/4",  "2");
   TEST_OP(IDiv, "5/4",  "3/4",  "1");

   TEST_OP(IDiv, "3",    "-2/3", "-4");
   TEST_OP(IDiv, "4",    "-2/3", "-6");
   TEST_OP(IDiv, "5",    "-2/3", "-7");
   TEST_OP(IDiv, "6/4",  "-3/4", "-2");
   TEST_OP(IDiv, "7/4",  "-3/4", "-2");
   TEST_OP(IDiv, "5/4",  "-3/4", "-1");

   TEST_OP(IDiv, "-3",   "2/3",  "-4");
   TEST_OP(IDiv, "-4",   "2/3",  "-6");
   TEST_OP(IDiv, "-5",   "2/3",  "-7");
   TEST_OP(IDiv, "-6/4", "3/4",  "-2");
   TEST_OP(IDiv, "-7/4", "3/4",  "-2");
   TEST_OP(IDiv, "-5/4", "3/4",  "-1");

   TEST_OP(IDiv, "-3",   "-2/3", "4");
   TEST_OP(IDiv, "-4",   "-2/3", "6");
   TEST_OP(IDiv, "-5",   "-2/3", "7");
   TEST_OP(IDiv, "-6/4", "-3/4", "2");
   TEST_OP(IDiv, "-7/4", "-3/4", "2");
   TEST_OP(IDiv, "-5/4", "-3/4", "1");

   TEST_OP(IDiv, "inf",  "3",    "Infinity");
   TEST_OP(IDiv, "inf",  "-3",   "-Infinity");
   TEST_OP(IDiv, "inf",  "0",    "Infinity");
   TEST_OP(IDiv, "inf",  "inf",  "NaN");
   TEST_OP(IDiv, "inf",  "-inf", "NaN");
   TEST_OP(IDiv, "inf",  "nan",  "NaN");

   TEST_OP(IDiv, "-inf", "3",    "-Infinity");
   TEST_OP(IDiv, "-inf", "-3",   "Infinity");
   TEST_OP(IDiv, "-inf", "0",    "-Infinity");
   TEST_OP(IDiv, "-inf", "inf",  "NaN");
   TEST_OP(IDiv, "-inf", "-inf", "NaN");
   TEST_OP(IDiv, "-inf", "nan",  "NaN");

   TEST_OP(IDiv, "nan",  "3",    "NaN");
   TEST_OP(IDiv, "nan",  "-3",   "NaN");
   TEST_OP(IDiv, "nan",  "0",    "NaN");
   TEST_OP(IDiv, "nan",  "inf",  "NaN");
   TEST_OP(IDiv, "nan",  "-inf", "NaN");
   TEST_OP(IDiv, "nan",  "nan",  "NaN");
}

static void TestMod()
{
   TEST_OP(Mod, "4",    "2",    "0");
   TEST_OP(Mod, "4",    "3",    "1");
   TEST_OP(Mod, "4",    "-2",   "0");
   TEST_OP(Mod, "4",    "-3",   "1");
   TEST_OP(Mod, "4",    "0",    "NaN");
   TEST_OP(Mod, "4",    "inf",  "4");
   TEST_OP(Mod, "4",    "-inf", "4");
   TEST_OP(Mod, "4",    "nan",  "NaN");

   TEST_OP(Mod, "-4",   "2",    "0");
   TEST_OP(Mod, "-4",   "3",    "-1");
   TEST_OP(Mod, "-4",   "-2",   "0");
   TEST_OP(Mod, "-4",   "-3",   "-1");
   TEST_OP(Mod, "-4",   "0",    "NaN");
   TEST_OP(Mod, "-4",   "inf",  "-4");
   TEST_OP(Mod, "-4",   "-inf", "-4");
   TEST_OP(Mod, "-4",   "nan",  "NaN");

   TEST_OP(Mod, "0",    "2",    "0");
   TEST_OP(Mod, "0",    "3",    "0");
   TEST_OP(Mod, "0",    "-2",   "0");
   TEST_OP(Mod, "0",    "-3",   "0");
   TEST_OP(Mod, "0",    "0",    "NaN");
   TEST_OP(Mod, "0",    "inf",  "0");
   TEST_OP(Mod, "0",    "-inf", "0");
   TEST_OP(Mod, "0",    "nan",  "NaN");

   TEST_OP(Mod, "8/3",  "2",    "2/3");
   TEST_OP(Mod, "8/3",  "3",    "8/3");
   TEST_OP(Mod, "8/3",  "1/2",  "1/6");
   TEST_OP(Mod, "8/3",  "2/3",  "0");
   TEST_OP(Mod, "8/3",  "9/3",  "8/3");
   TEST_OP(Mod, "2",    "2/3",  "0");
   TEST_OP(Mod, "2",    "3/4",  "1/2");
   TEST_OP(Mod, "2",    "7/3",  "2");

   TEST_OP(Mod, "-8/3", "2",    "-2/3");
   TEST_OP(Mod, "-8/3", "3",    "-8/3");
   TEST_OP(Mod, "-8/3", "1/2",  "-1/6");
   TEST_OP(Mod, "-8/3", "2/3",  "0");
   TEST_OP(Mod, "-8/3", "9/3",  "-8/3");
   TEST_OP(Mod, "-2",   "2/3",  "0");
   TEST_OP(Mod, "-2",   "3/4",  "-1/2");
   TEST_OP(Mod, "-2",   "7/3",  "-2");

   TEST_OP(Mod, "8/3",  "-2",   "2/3");
   TEST_OP(Mod, "8/3",  "-3",   "8/3");
   TEST_OP(Mod, "8/3",  "-1/2", "1/6");
   TEST_OP(Mod, "8/3",  "-2/3", "0");
   TEST_OP(Mod, "8/3",  "-9/3", "8/3");
   TEST_OP(Mod, "2",    "-2/3", "0");
   TEST_OP(Mod, "2",    "-3/4", "1/2");
   TEST_OP(Mod, "2",    "-7/3", "2");

   TEST_OP(Mod, "-8/3", "-2",   "-2/3");
   TEST_OP(Mod, "-8/3", "-3",   "-8/3");
   TEST_OP(Mod, "-8/3", "-1/2", "-1/6");
   TEST_OP(Mod, "-8/3", "-2/3", "0");
   TEST_OP(Mod, "-8/3", "-9/3", "-8/3");
   TEST_OP(Mod, "-2",   "-2/3", "0");
   TEST_OP(Mod, "-2",   "-3/4", "-1/2");
   TEST_OP(Mod, "-2",   "-7/3", "-2");

   TEST_OP(Mod, "5/4",  "inf",  "5/4");
   TEST_OP(Mod, "5/4",  "-inf", "5/4");
   TEST_OP(Mod, "5/4",  "nan",  "NaN");
   TEST_OP(Mod, "-5/4", "inf",  "-5/4");
   TEST_OP(Mod, "-5/4", "-inf", "-5/4");
   TEST_OP(Mod, "-5/4", "nan",  "NaN");

   TEST_OP(Mod, "inf",  "2",    "NaN");
   TEST_OP(Mod, "inf",  "inf",  "NaN");
   TEST_OP(Mod, "inf",  "-inf", "NaN");
   TEST_OP(Mod, "inf",  "nan",  "NaN");
   TEST_OP(Mod, "-inf", "2",    "NaN");
   TEST_OP(Mod, "-inf", "inf",  "NaN");
   TEST_OP(Mod, "-inf", "-inf", "NaN");
   TEST_OP(Mod, "-inf", "nan",  "NaN");
   TEST_OP(Mod, "nan",  "2",    "NaN");
   TEST_OP(Mod, "nan",  "inf",  "NaN");
   TEST_OP(Mod, "nan",  "-inf", "NaN");
   TEST_OP(Mod, "nan",  "nan",  "NaN");
}

static void TestBitwiseLeftShift()
{
   TEST_OP(BitwiseLeftShift, "8",     "2",    "32");
   TEST_OP(BitwiseLeftShift, "8",     "-2",   "2");
   TEST_OP(BitwiseLeftShift, "-8",    "2",    "-32");
   TEST_OP(BitwiseLeftShift, "-8",    "-2",   "-2");
   TEST_OP(BitwiseLeftShift, "41/5",  "9/4",  "32");
   TEST_OP(BitwiseLeftShift, "41/5",  "-9/4", "2");
   TEST_OP(BitwiseLeftShift, "-41/5", "9/4",  "-32");
   TEST_OP(BitwiseLeftShift, "-41/5", "-9/4", "-2");
   TEST_OP(BitwiseLeftShift, "5/4",   "0",    "1");
   TEST_OP(BitwiseLeftShift,  "-7/3", "0",    "-2");

   TEST_OP(BitwiseLeftShift, "8",  "1234567890123456",  "Infinity");
   TEST_OP(BitwiseLeftShift, "-8", "1234567890123456",  "-Infinity");
   TEST_OP(BitwiseLeftShift, "8",  "-1234567890123456", "0");
   TEST_OP(BitwiseLeftShift, "-8", "-1234567890123456", "0");

   TEST_OP(BitwiseLeftShift, "0", "1234567890123456",  "0");
   TEST_OP(BitwiseLeftShift, "0", "-1234567890123456", "0");
   TEST_OP(BitwiseLeftShift, "1234567890123456",  "0", "1234567890123456");
   TEST_OP(BitwiseLeftShift, "-1234567890123456", "0", "-1234567890123456");

   TEST_OP(BitwiseLeftShift, "1/2",  "1234567890123456",  "0");
   TEST_OP(BitwiseLeftShift, "1/2",  "-1234567890123456", "0");
   TEST_OP(BitwiseLeftShift, "-1/2", "1234567890123456",  "0");
   TEST_OP(BitwiseLeftShift, "-1/2", "-1234567890123456", "0");
   TEST_OP(BitwiseLeftShift, "1234567890123456",  "1/2",  "1234567890123456");
   TEST_OP(BitwiseLeftShift, "-1234567890123456", "1/2",  "-1234567890123456");
   TEST_OP(BitwiseLeftShift, "1234567890123456",  "-1/2", "1234567890123456");
   TEST_OP(BitwiseLeftShift, "-1234567890123456", "-1/2", "-1234567890123456");

   TEST_OP(BitwiseLeftShift, "1",    "inf",  "Infinity");
   TEST_OP(BitwiseLeftShift, "1",    "-inf", "0");
   TEST_OP(BitwiseLeftShift, "1",    "nan",  "NaN");
   TEST_OP(BitwiseLeftShift, "-1",   "inf",  "-Infinity");
   TEST_OP(BitwiseLeftShift, "-1",   "-inf", "0");
   TEST_OP(BitwiseLeftShift, "-1",   "nan",  "NaN");
   TEST_OP(BitwiseLeftShift, "inf",  "1",    "Infinity");
   TEST_OP(BitwiseLeftShift, "inf",  "inf",  "Infinity");
   TEST_OP(BitwiseLeftShift, "inf",  "-inf", "NaN");
   TEST_OP(BitwiseLeftShift, "inf",  "nan",  "NaN");
   TEST_OP(BitwiseLeftShift, "-inf", "1",    "-Infinity");
   TEST_OP(BitwiseLeftShift, "-inf", "inf",  "-Infinity");
   TEST_OP(BitwiseLeftShift, "-inf", "-inf", "NaN");
   TEST_OP(BitwiseLeftShift, "-inf", "nan",  "NaN");
   TEST_OP(BitwiseLeftShift, "nan",  "1",    "NaN");
   TEST_OP(BitwiseLeftShift, "nan",  "inf",  "NaN");
   TEST_OP(BitwiseLeftShift, "nan",  "-inf", "NaN");
   TEST_OP(BitwiseLeftShift, "nan",  "nan",  "NaN");
}

static void TestBitwiseRightShift()
{
   TEST_OP(BitwiseRightShift, "8",     "2",    "2");
   TEST_OP(BitwiseRightShift, "8",     "-2",   "32");
   TEST_OP(BitwiseRightShift, "-8",    "2",    "-2");
   TEST_OP(BitwiseRightShift, "-8",    "-2",   "-32");
   TEST_OP(BitwiseRightShift, "41/5",  "9/4",  "2");
   TEST_OP(BitwiseRightShift, "41/5",  "-9/4", "32");
   TEST_OP(BitwiseRightShift, "-41/5", "9/4",  "-2");
   TEST_OP(BitwiseRightShift, "-41/5", "-9/4", "-32");
   TEST_OP(BitwiseRightShift,  "5/4",  "0",    "1");
   TEST_OP(BitwiseRightShift,  "-7/3", "0",    "-2");

   TEST_OP(BitwiseRightShift, "8",  "1234567890123456",  "0");
   TEST_OP(BitwiseRightShift, "-8", "1234567890123456",  "0");
   TEST_OP(BitwiseRightShift, "8",  "-1234567890123456", "Infinity");
   TEST_OP(BitwiseRightShift, "-8", "-1234567890123456", "-Infinity");

   TEST_OP(BitwiseRightShift, "0", "1234567890123456",  "0");
   TEST_OP(BitwiseRightShift, "0", "-1234567890123456", "0");
   TEST_OP(BitwiseRightShift, "1234567890123456",  "0", "1234567890123456");
   TEST_OP(BitwiseRightShift, "-1234567890123456", "0", "-1234567890123456");

   TEST_OP(BitwiseRightShift, "1/2",  "1234567890123456",  "0");
   TEST_OP(BitwiseRightShift, "1/2",  "-1234567890123456", "0");
   TEST_OP(BitwiseRightShift, "-1/2", "1234567890123456",  "0");
   TEST_OP(BitwiseRightShift, "-1/2", "-1234567890123456", "0");
   TEST_OP(BitwiseRightShift, "1234567890123456",  "1/2",  "1234567890123456");
   TEST_OP(BitwiseRightShift, "-1234567890123456", "1/2",  "-1234567890123456");
   TEST_OP(BitwiseRightShift, "1234567890123456",  "-1/2", "1234567890123456");
   TEST_OP(BitwiseRightShift, "-1234567890123456", "-1/2", "-1234567890123456");

   TEST_OP(BitwiseRightShift, "1",    "inf",  "0");
   TEST_OP(BitwiseRightShift, "1",    "-inf", "Infinity");
   TEST_OP(BitwiseRightShift, "1",    "nan",  "NaN");
   TEST_OP(BitwiseRightShift, "-1",   "inf",  "0");
   TEST_OP(BitwiseRightShift, "-1",   "-inf", "-Infinity");
   TEST_OP(BitwiseRightShift, "-1",   "nan",  "NaN");
   TEST_OP(BitwiseRightShift, "inf",  "1",    "Infinity");
   TEST_OP(BitwiseRightShift, "inf",  "inf",  "NaN");
   TEST_OP(BitwiseRightShift, "inf",  "-inf", "Infinity");
   TEST_OP(BitwiseRightShift, "inf",  "nan",  "NaN");
   TEST_OP(BitwiseRightShift, "-inf", "1",    "-Infinity");
   TEST_OP(BitwiseRightShift, "-inf", "inf",  "NaN");
   TEST_OP(BitwiseRightShift, "-inf", "-inf", "-Infinity");
   TEST_OP(BitwiseRightShift, "-inf", "nan",  "NaN");
   TEST_OP(BitwiseRightShift, "nan",  "1",    "NaN");
   TEST_OP(BitwiseRightShift, "nan",  "inf",  "NaN");
   TEST_OP(BitwiseRightShift, "nan",  "-inf", "NaN");
   TEST_OP(BitwiseRightShift, "nan",  "nan",  "NaN");
}

static void TestBitwiseAnd()
{
   TEST_OP(BitwiseAnd, "0b101", "0b011", "1");
   TEST_OP(BitwiseAnd, "0b1010000", "0b0110000", "16");
   TEST_OP(BitwiseAnd, "1234", "-1", "1234");
   TEST_OP(BitwiseAnd, "43/6", "15", "7");
   TEST_OP(BitwiseAnd, "3/2", "5/2", "0");

   TEST_OP(BitwiseAnd, "1",    "inf",  "NaN");
   TEST_OP(BitwiseAnd, "1",    "-inf", "NaN");
   TEST_OP(BitwiseAnd, "1",    "nan",  "NaN");
   TEST_OP(BitwiseAnd, "inf",  "1",    "NaN");
   TEST_OP(BitwiseAnd, "inf",  "inf",  "NaN");
   TEST_OP(BitwiseAnd, "inf",  "-inf", "NaN");
   TEST_OP(BitwiseAnd, "inf",  "nan",  "NaN");
   TEST_OP(BitwiseAnd, "-inf", "1",    "NaN");
   TEST_OP(BitwiseAnd, "-inf", "inf",  "NaN");
   TEST_OP(BitwiseAnd, "-inf", "-inf", "NaN");
   TEST_OP(BitwiseAnd, "-inf", "nan",  "NaN");
   TEST_OP(BitwiseAnd, "nan",  "1",    "NaN");
   TEST_OP(BitwiseAnd, "nan",  "inf",  "NaN");
   TEST_OP(BitwiseAnd, "nan",  "-inf", "NaN");
   TEST_OP(BitwiseAnd, "nan",  "nan",  "NaN");
}

static void TestBitwiseOr()
{
   TEST_OP(BitwiseOr, "0b101", "0b011", "7");
   TEST_OP(BitwiseOr, "0b1010000", "0b0110000", "112");
   TEST_OP(BitwiseOr, "1234", "-1", "-1");
   TEST_OP(BitwiseOr, "43/6", "15", "15");
   TEST_OP(BitwiseOr, "3/2", "5/2", "3");

   TEST_OP(BitwiseOr, "1",    "inf",  "NaN");
   TEST_OP(BitwiseOr, "1",    "-inf", "NaN");
   TEST_OP(BitwiseOr, "1",    "nan",  "NaN");
   TEST_OP(BitwiseOr, "inf",  "1",    "NaN");
   TEST_OP(BitwiseOr, "inf",  "inf",  "NaN");
   TEST_OP(BitwiseOr, "inf",  "-inf", "NaN");
   TEST_OP(BitwiseOr, "inf",  "nan",  "NaN");
   TEST_OP(BitwiseOr, "-inf", "1",    "NaN");
   TEST_OP(BitwiseOr, "-inf", "inf",  "NaN");
   TEST_OP(BitwiseOr, "-inf", "-inf", "NaN");
   TEST_OP(BitwiseOr, "-inf", "nan",  "NaN");
   TEST_OP(BitwiseOr, "nan",  "1",    "NaN");
   TEST_OP(BitwiseOr, "nan",  "inf",  "NaN");
   TEST_OP(BitwiseOr, "nan",  "-inf", "NaN");
   TEST_OP(BitwiseOr, "nan",  "nan",  "NaN");
}

static void TestBitwiseXor()
{
   TEST_OP(BitwiseXor, "0b101", "0b011", "6");
   TEST_OP(BitwiseXor, "0b1010000", "0b0110000", "96");
   TEST_OP(BitwiseXor, "1234", "-1", "-1235");
   TEST_OP(BitwiseXor, "43/6", "15", "8");
   TEST_OP(BitwiseXor, "3/2", "5/2", "3");

   TEST_OP(BitwiseXor, "1",    "inf",  "NaN");
   TEST_OP(BitwiseXor, "1",    "-inf", "NaN");
   TEST_OP(BitwiseXor, "1",    "nan",  "NaN");
   TEST_OP(BitwiseXor, "inf",  "1",    "NaN");
   TEST_OP(BitwiseXor, "inf",  "inf",  "NaN");
   TEST_OP(BitwiseXor, "inf",  "-inf", "NaN");
   TEST_OP(BitwiseXor, "inf",  "nan",  "NaN");
   TEST_OP(BitwiseXor, "-inf", "1",    "NaN");
   TEST_OP(BitwiseXor, "-inf", "inf",  "NaN");
   TEST_OP(BitwiseXor, "-inf", "-inf", "NaN");
   TEST_OP(BitwiseXor, "-inf", "nan",  "NaN");
   TEST_OP(BitwiseXor, "nan",  "1",    "NaN");
   TEST_OP(BitwiseXor, "nan",  "inf",  "NaN");
   TEST_OP(BitwiseXor, "nan",  "-inf", "NaN");
   TEST_OP(BitwiseXor, "nan",  "nan",  "NaN");
}

static void TestLessThan()
{
   TEST_OP(LessThan, "3",    "4",    "1");
   TEST_OP(LessThan, "3",    "2",    "0");
   TEST_OP(LessThan, "3",    "3",    "0");
   TEST_OP(LessThan, "-3",   "4",    "1");
   TEST_OP(LessThan, "-3",   "2",    "1");
   TEST_OP(LessThan, "-3",   "3",    "1");
   TEST_OP(LessThan, "3",    "-4",   "0");
   TEST_OP(LessThan, "3",    "-2",   "0");
   TEST_OP(LessThan, "3",    "-3",   "0");
   TEST_OP(LessThan, "2/3",  "5/6",  "1");
   TEST_OP(LessThan, "4/3",  "5/6",  "0");
   TEST_OP(LessThan, "5/6",  "5/6",  "0");

   TEST_OP(LessThan, "3",    "inf",  "1");
   TEST_OP(LessThan, "3",    "-inf", "0");
   TEST_OP(LessThan, "3",    "nan",  "0");
   TEST_OP(LessThan, "inf",  "inf",  "0");
   TEST_OP(LessThan, "inf",  "-inf", "0");
   TEST_OP(LessThan, "inf",  "nan",  "0");
   TEST_OP(LessThan, "-inf", "inf",  "1");
   TEST_OP(LessThan, "-inf", "-inf", "0");
   TEST_OP(LessThan, "-inf", "nan",  "0");
   TEST_OP(LessThan, "nan",  "inf",  "0");
   TEST_OP(LessThan, "nan",  "-inf", "0");
   TEST_OP(LessThan, "nan",  "nan",  "0");
}

static void TestLessThanOrEqualTo()
{
   TEST_OP(LessThanOrEqualTo, "3",    "4",    "1");
   TEST_OP(LessThanOrEqualTo, "3",    "2",    "0");
   TEST_OP(LessThanOrEqualTo, "3",    "3",    "1");
   TEST_OP(LessThanOrEqualTo, "-3",   "4",    "1");
   TEST_OP(LessThanOrEqualTo, "-3",   "2",    "1");
   TEST_OP(LessThanOrEqualTo, "-3",   "3",    "1");
   TEST_OP(LessThanOrEqualTo, "3",    "-4",   "0");
   TEST_OP(LessThanOrEqualTo, "3",    "-2",   "0");
   TEST_OP(LessThanOrEqualTo, "3",    "-3",   "0");
   TEST_OP(LessThanOrEqualTo, "2/3",  "5/6",  "1");
   TEST_OP(LessThanOrEqualTo, "4/3",  "5/6",  "0");
   TEST_OP(LessThanOrEqualTo, "5/6",  "5/6",  "1");

   TEST_OP(LessThanOrEqualTo, "3",    "inf",  "1");
   TEST_OP(LessThanOrEqualTo, "3",    "-inf", "0");
   TEST_OP(LessThanOrEqualTo, "3",    "nan",  "0");
   TEST_OP(LessThanOrEqualTo, "inf",  "inf",  "1");
   TEST_OP(LessThanOrEqualTo, "inf",  "-inf", "0");
   TEST_OP(LessThanOrEqualTo, "inf",  "nan",  "0");
   TEST_OP(LessThanOrEqualTo, "-inf", "inf",  "1");
   TEST_OP(LessThanOrEqualTo, "-inf", "-inf", "1");
   TEST_OP(LessThanOrEqualTo, "-inf", "nan",  "0");
   TEST_OP(LessThanOrEqualTo, "nan",  "inf",  "0");
   TEST_OP(LessThanOrEqualTo, "nan",  "-inf", "0");
   TEST_OP(LessThanOrEqualTo, "nan",  "nan",  "0");
}

static void TestGreaterThan()
{
   TEST_OP(GreaterThan, "3",    "4",    "0");
   TEST_OP(GreaterThan, "3",    "2",    "1");
   TEST_OP(GreaterThan, "3",    "3",    "0");
   TEST_OP(GreaterThan, "-3",   "4",    "0");
   TEST_OP(GreaterThan, "-3",   "2",    "0");
   TEST_OP(GreaterThan, "-3",   "3",    "0");
   TEST_OP(GreaterThan, "3",    "-4",   "1");
   TEST_OP(GreaterThan, "3",    "-2",   "1");
   TEST_OP(GreaterThan, "3",    "-3",   "1");
   TEST_OP(GreaterThan, "2/3",  "5/6",  "0");
   TEST_OP(GreaterThan, "4/3",  "5/6",  "1");
   TEST_OP(GreaterThan, "5/6",  "5/6",  "0");

   TEST_OP(GreaterThan, "3",    "inf",  "0");
   TEST_OP(GreaterThan, "3",    "-inf", "1");
   TEST_OP(GreaterThan, "3",    "nan",  "0");
   TEST_OP(GreaterThan, "inf",  "inf",  "0");
   TEST_OP(GreaterThan, "inf",  "-inf", "1");
   TEST_OP(GreaterThan, "inf",  "nan",  "0");
   TEST_OP(GreaterThan, "-inf", "inf",  "0");
   TEST_OP(GreaterThan, "-inf", "-inf", "0");
   TEST_OP(GreaterThan, "-inf", "nan",  "0");
   TEST_OP(GreaterThan, "nan",  "inf",  "0");
   TEST_OP(GreaterThan, "nan",  "-inf", "0");
   TEST_OP(GreaterThan, "nan",  "nan",  "0");
}

static void TestGreaterThanOrEqualTo()
{
   TEST_OP(GreaterThanOrEqualTo, "3",    "4",    "0");
   TEST_OP(GreaterThanOrEqualTo, "3",    "2",    "1");
   TEST_OP(GreaterThanOrEqualTo, "3",    "3",    "1");
   TEST_OP(GreaterThanOrEqualTo, "-3",   "4",    "0");
   TEST_OP(GreaterThanOrEqualTo, "-3",   "2",    "0");
   TEST_OP(GreaterThanOrEqualTo, "-3",   "3",    "0");
   TEST_OP(GreaterThanOrEqualTo, "3",    "-4",   "1");
   TEST_OP(GreaterThanOrEqualTo, "3",    "-2",   "1");
   TEST_OP(GreaterThanOrEqualTo, "3",    "-3",   "1");
   TEST_OP(GreaterThanOrEqualTo, "2/3",  "5/6",  "0");
   TEST_OP(GreaterThanOrEqualTo, "4/3",  "5/6",  "1");
   TEST_OP(GreaterThanOrEqualTo, "5/6",  "5/6",  "1");

   TEST_OP(GreaterThanOrEqualTo, "3",    "inf",  "0");
   TEST_OP(GreaterThanOrEqualTo, "3",    "-inf", "1");
   TEST_OP(GreaterThanOrEqualTo, "3",    "nan",  "0");
   TEST_OP(GreaterThanOrEqualTo, "inf",  "inf",  "1");
   TEST_OP(GreaterThanOrEqualTo, "inf",  "-inf", "1");
   TEST_OP(GreaterThanOrEqualTo, "inf",  "nan",  "0");
   TEST_OP(GreaterThanOrEqualTo, "-inf", "inf",  "0");
   TEST_OP(GreaterThanOrEqualTo, "-inf", "-inf", "1");
   TEST_OP(GreaterThanOrEqualTo, "-inf", "nan",  "0");
   TEST_OP(GreaterThanOrEqualTo, "nan",  "inf",  "0");
   TEST_OP(GreaterThanOrEqualTo, "nan",  "-inf", "0");
   TEST_OP(GreaterThanOrEqualTo, "nan",  "nan",  "0");
}

static void TestEqualTo()
{
   TEST_OP(EqualTo, "3",    "4",    "0");
   TEST_OP(EqualTo, "3",    "2",    "0");
   TEST_OP(EqualTo, "3",    "3",    "1");
   TEST_OP(EqualTo, "-3",   "4",    "0");
   TEST_OP(EqualTo, "-3",   "2",    "0");
   TEST_OP(EqualTo, "-3",   "3",    "0");
   TEST_OP(EqualTo, "3",    "-4",   "0");
   TEST_OP(EqualTo, "3",    "-2",   "0");
   TEST_OP(EqualTo, "3",    "-3",   "0");
   TEST_OP(EqualTo, "2/3",  "5/6",  "0");
   TEST_OP(EqualTo, "4/3",  "5/6",  "0");
   TEST_OP(EqualTo, "5/6",  "5/6",  "1");

   TEST_OP(EqualTo, "3",    "inf",  "0");
   TEST_OP(EqualTo, "3",    "-inf", "0");
   TEST_OP(EqualTo, "3",    "nan",  "0");
   TEST_OP(EqualTo, "inf",  "inf",  "1");
   TEST_OP(EqualTo, "inf",  "-inf", "0");
   TEST_OP(EqualTo, "inf",  "nan",  "0");
   TEST_OP(EqualTo, "-inf", "inf",  "0");
   TEST_OP(EqualTo, "-inf", "-inf", "1");
   TEST_OP(EqualTo, "-inf", "nan",  "0");
   TEST_OP(EqualTo, "nan",  "inf",  "0");
   TEST_OP(EqualTo, "nan",  "-inf", "0");
   TEST_OP(EqualTo, "nan",  "nan",  "0");
}

static void TestNotEqualTo()
{
   TEST_OP(NotEqualTo, "3",    "4",    "1");
   TEST_OP(NotEqualTo, "3",    "2",    "1");
   TEST_OP(NotEqualTo, "3",    "3",    "0");
   TEST_OP(NotEqualTo, "-3",   "4",    "1");
   TEST_OP(NotEqualTo, "-3",   "2",    "1");
   TEST_OP(NotEqualTo, "-3",   "3",    "1");
   TEST_OP(NotEqualTo, "3",    "-4",   "1");
   TEST_OP(NotEqualTo, "3",    "-2",   "1");
   TEST_OP(NotEqualTo, "3",    "-3",   "1");
   TEST_OP(NotEqualTo, "2/3",  "5/6",  "1");
   TEST_OP(NotEqualTo, "4/3",  "5/6",  "1");
   TEST_OP(NotEqualTo, "5/6",  "5/6",  "0");

   TEST_OP(NotEqualTo, "3",    "inf",  "1");
   TEST_OP(NotEqualTo, "3",    "-inf", "1");
   TEST_OP(NotEqualTo, "3",    "nan",  "1");
   TEST_OP(NotEqualTo, "inf",  "inf",  "0");
   TEST_OP(NotEqualTo, "inf",  "-inf", "1");
   TEST_OP(NotEqualTo, "inf",  "nan",  "1");
   TEST_OP(NotEqualTo, "-inf", "inf",  "1");
   TEST_OP(NotEqualTo, "-inf", "-inf", "0");
   TEST_OP(NotEqualTo, "-inf", "nan",  "1");
   TEST_OP(NotEqualTo, "nan",  "inf",  "1");
   TEST_OP(NotEqualTo, "nan",  "-inf", "1");
   TEST_OP(NotEqualTo, "nan",  "nan",  "1");
}

#undef TEST_OP

// Test conversion functions.

static void ToBigEndianBytes()
{
   assert(Number::ToBigEndianBytes(Number("0x1")) == "\x01");
   assert(Number::ToBigEndianBytes(Number("0x12")) == "\x12");
   assert(Number::ToBigEndianBytes(Number("0x123")) == "\x1\x23");
   assert(Number::ToBigEndianBytes(Number("0x1234")) == "\x12\x34");
   assert(Number::ToBigEndianBytes(Number("0x12345")) == "\x1\x23\x45");
   assert(Number::ToBigEndianBytes(Number("0x1234567890abcde")) ==
          "\x1\x23\x45\x67\x89\x0a\xbc\xde");
   assert(Number::ToBigEndianBytes(Number("0x1234567890abcdef")) ==
          "\x12\x34\x56\x78\x90\xab\xcd\xef");

   assert(Number::ToBigEndianBytes(Number("16/4")) == "\4");
   assert(Number::ToBigEndianBytes(Number("-20/4")) == "\5");
   assert(Number::ToBigEndianBytes(Number("1/2")) == std::string(1, 0));
   assert(Number::ToBigEndianBytes(Number("0")) == std::string(1, 0));
   static constexpr uint8_t kBinaryData[6] = {1, 0, 2, 0, 0xff, 0};
   assert(Number::ToBigEndianBytes(Number("0x01000200ff00")) ==
          std::string(reinterpret_cast<const char*>(kBinaryData), 6));

   assert(Number::ToBigEndianBytes(Number("inf")) == "");
   assert(Number::ToBigEndianBytes(Number("-inf")) == "");
   assert(Number::ToBigEndianBytes(Number("nan")) == "");
}

static void ToLittleEndianBytes()
{
   assert(Number::ToLittleEndianBytes(Number("0x1")) == "\x01");
   assert(Number::ToLittleEndianBytes(Number("0x12")) == "\x12");
   assert(Number::ToLittleEndianBytes(Number("0x123")) == "\x23\x1");
   assert(Number::ToLittleEndianBytes(Number("0x1234")) == "\x34\x12");
   assert(Number::ToLittleEndianBytes(Number("0x12345")) == "\x45\x23\x1");
   assert(Number::ToLittleEndianBytes(Number("0x1234567890abcde")) ==
          "\xde\xbc\x0a\x89\x67\x45\x23\x1");
   assert(Number::ToLittleEndianBytes(Number("0x1234567890abcdef")) ==
          "\xef\xcd\xab\x90\x78\x56\x34\x12");

   assert(Number::ToLittleEndianBytes(Number("16/4")) == "\4");
   assert(Number::ToLittleEndianBytes(Number("-20/4")) == "\5");
   assert(Number::ToLittleEndianBytes(Number("1/2")) == std::string(1, 0));
   assert(Number::ToLittleEndianBytes(Number("0")) == std::string(1, 0));
   static constexpr uint8_t kBinaryData[6] = {0, 0xff, 0, 2, 0, 1};
   assert(Number::ToLittleEndianBytes(Number("0x01000200ff00")) ==
          std::string(reinterpret_cast<const char*>(kBinaryData), 6));

   assert(Number::ToLittleEndianBytes(Number("inf")) == "");
   assert(Number::ToLittleEndianBytes(Number("-inf")) == "");
   assert(Number::ToLittleEndianBytes(Number("nan")) == "");
   assert(Number::ToLittleEndianBytes(Number("/")) == "");
}

static bool TestConversion(Number* (*func)(const std::string&),
                           const char *input,
                           const char *expected)
{
   std::unique_ptr<Number> converted_number(func(input));
   std::unique_ptr<Number> expected_number(new Number(expected));
   return converted_number->ToString() == expected_number->ToString();
}

static void FromBigEndianBytes()
{
   TestConversion(Number::FromBigEndianBytes, "\x1", "0x1");
   TestConversion(Number::FromBigEndianBytes, "\x12", "0x12");
   TestConversion(Number::FromBigEndianBytes, "\x1\x23", "0x123");
   TestConversion(Number::FromBigEndianBytes, "\x12\x34", "0x1234");
   TestConversion(Number::FromBigEndianBytes, "\x1\x23\x45", "0x12345");
   TestConversion(Number::FromBigEndianBytes,
                  "\x1\x23\x45\x67\x89\x0a\xbc\xde", "0x1234567890abcde");
   TestConversion(Number::FromBigEndianBytes,
                  "\x12\x34\x56\x78\x90\xab\xcd\xef", "0x1234567890abcdef");

   TestConversion(Number::FromBigEndianBytes, "", "nan");
}

static void FromLittleEndianBytes()
{
   TestConversion(Number::FromLittleEndianBytes, "\x1", "0x1");
   TestConversion(Number::FromLittleEndianBytes, "\x12", "0x12");
   TestConversion(Number::FromLittleEndianBytes, "\x1\x23", "0x2301");
   TestConversion(Number::FromLittleEndianBytes, "\x12\x34", "0x3412");
   TestConversion(Number::FromLittleEndianBytes, "\x1\x23\x45", "0x452301");
   TestConversion(Number::FromLittleEndianBytes,
                  "\x1\x23\x45\x67\x89\x0a\xbc\xde", "0xdebc0a8967452301");
   TestConversion(Number::FromLittleEndianBytes,
                  "\x12\x34\x56\x78\x90\xab\xcd\xef", "0xefcdab9078563412");

   TestConversion(Number::FromLittleEndianBytes, "", "nan");
}

static void TestFitsGeneric()
{
   assert(Number::FitsGeneric(Number("0"), 1));
   assert(!Number::FitsGeneric(Number("0"), 0));
   assert(Number::FitsGeneric(Number("inf"), 1));
   assert(Number::FitsGeneric(Number("-inf"), 1));
   assert(Number::FitsGeneric(Number("nan"), 1));

   assert(Number::FitsGeneric(Number("2/3"), 2));
   assert(!Number::FitsGeneric(Number("3/4"), 2));
   assert(!Number::FitsGeneric(Number("4/3"), 2));
   assert(Number::FitsGeneric(Number("-2/3"), 2));
   assert(!Number::FitsGeneric(Number("-3/4"), 2));
   assert(!Number::FitsGeneric(Number("-4/3"), 2));

   assert(Number::FitsGeneric(Number("3/4"), 3));
   assert(Number::FitsGeneric(Number("4/3"), 3));
   assert(Number::FitsGeneric(Number("-3/4"), 3));
   assert(Number::FitsGeneric(Number("-4/3"), 3));
}

static void TestFitsDouble()
{
   assert(Number::FitsDouble(Number("0")));
   assert(Number::FitsDouble(Number("nan")));
   assert(Number::FitsDouble(Number("inf")));
   assert(Number::FitsDouble(Number("-inf")));

   assert(!Number::FitsDouble(Number(std::string(9999, '9'))));
}

static void TestReducePrecision()
{
   assert(ToString(Number::ReducePrecision(Number("1"), 2)) == "1");
   assert(ToString(Number::ReducePrecision(Number("-1"), 2)) == "-1");
   assert(ToString(Number::ReducePrecision(Number("inf"), 2)) == "Infinity");
   assert(ToString(Number::ReducePrecision(Number("-inf"), 2)) == "-Infinity");
   assert(ToString(Number::ReducePrecision(Number("nan"), 2)) == "NaN");

   assert(ToString(Number::ReducePrecision(Number("311/503"), 4)) == "8/13");
   assert(ToString(Number::ReducePrecision(Number("-311/503"), 4)) == "-8/13");
   assert(ToString(Number::ReducePrecision(Number("761/503"), 4)) == "3/2");
   assert(ToString(Number::ReducePrecision(Number("-761/503"), 4)) == "-3/2");
   assert(ToString(Number::ReducePrecision(Number("997/503"), 4)) == "2");
   assert(ToString(Number::ReducePrecision(Number("-997/503"), 4)) == "-2");
}

static void TestFastReducePrecision()
{
   assert(ToString(Number::FastReducePrecision(Number("1"))) == "1");
   assert(ToString(Number::FastReducePrecision(Number("-1"))) == "-1");
   assert(ToString(Number::FastReducePrecision(Number("inf"))) == "Infinity");
   assert(ToString(Number::FastReducePrecision(Number("-inf"))) == "-Infinity");
   assert(ToString(Number::FastReducePrecision(Number("nan"))) == "NaN");

   assert(ToString(Number::FastReducePrecision(Number("1/2"))) == "1/2");
   assert(ToString(Number::FastReducePrecision(Number("-1/4"))) == "-1/4");

   assert(ToString(Number::FastReducePrecision(
                      Number("1000000000000000000000000000001/"
                             "2000000000000000000000000000000"))) == "1/2");
   assert(ToString(Number::FastReducePrecision(
                      Number("-1000000000000000000000000000001/"
                             "4000000000000000000000000000000"))) == "-1/4");
   assert(ToString(Number::FastReducePrecision(
                      Number(std::string(9999, '9')))) == "Infinity");
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestError();
   stutter::TestExceptions();
   stutter::TestInteger();
   stutter::TestRational();
   stutter::TestFloat();
   stutter::TestColor();
   stutter::TestCopy();
   stutter::TestToInt();
   stutter::TestIsZero();
   stutter::TestCompare();
   stutter::TestZeroOne();
   stutter::TestTruncateTowardZero();
   stutter::TestAdd();
   stutter::TestSub();
   stutter::TestMul();
   stutter::TestDiv();
   stutter::TestIDiv();
   stutter::TestMod();
   stutter::TestBitwiseLeftShift();
   stutter::TestBitwiseRightShift();
   stutter::TestBitwiseAnd();
   stutter::TestBitwiseOr();
   stutter::TestBitwiseXor();
   stutter::TestLessThan();
   stutter::TestLessThanOrEqualTo();
   stutter::TestGreaterThan();
   stutter::TestGreaterThanOrEqualTo();
   stutter::TestEqualTo();
   stutter::TestNotEqualTo();
   stutter::ToBigEndianBytes();
   stutter::ToLittleEndianBytes();
   stutter::FromBigEndianBytes();
   stutter::FromLittleEndianBytes();
   stutter::TestFitsGeneric();
   stutter::TestFitsDouble();
   stutter::TestReducePrecision();
   stutter::TestFastReducePrecision();
   return 0;
}

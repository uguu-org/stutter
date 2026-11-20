// Identifiers for builtin functions for internal use.
//
// This library maintains the mapping from string to identifiers, plus
// various debugging information and general documentation regarding
// those builtin functions.
//
// The implementations live in eval.cc.

#ifndef BUILTINS_H_
#define BUILTINS_H_

#include<string_view>
#include<unordered_map>
#include<unordered_set>

namespace stutter {

// General convention regarding function arguments:
//
// - Look for a fixed number of arguments above a marker.  If enough
//   arguments are available, they will be removed from input stack, and a
//   single result value will be pushed onto the stack.
//
//   Note that removal bit!  In general, if you plan to use the same value
//   twice (e.g. get list length and then fetch list element), you will
//   need to duplicate the value first.
//
// - If not enough arguments are available, or if the operation can't
//   work with the value types, the stack contents are left untouched,
//   and the builtin fails silently without doing anything.  It's done
//   this way so that we don't have to decide which error value to use,
//   and input that is more random text than actual program are less
//   likely to pollute the stack.
//
// - For functions that expects a scalar (e.g. Output, DictionaryGet),
//   list arguments will be converted to scalar by concatenating all
//   elements together as strings without any separators between them.
//   If any of elements are lists, the scalar conversion will apply
//   recursively.
enum class Builtin
{
   // Do nothing: () -> ().
   NoOp,

   // Apply top of stack: {any} -> ()
   // - Does nothing if there is no value above marker.
   Apply,

   // Read from input and push result onto stack: () -> {scalar}
   // - InputByte pushes numeric byte value.
   // - InputLine pushes string value (excluding terminating newline).
   // - On end-of-file or other error, marker is pushed to stack.
   InputByte,
   InputLine,

   // Write scalar to output: {scalar/list} -> ()
   // - Does nothing if there is no value above marker.
   Output,

   // Select one of two expressions: {scalar} {any1} {any0} -> {any?}
   // - Does nothing if total stack size is less than 3.
   // - If {scalar} is zero, top of stack is left with {any0}, otherwise
   //   {any1} is left on the stack.
   IfElse,

   // Apply one of two expressions: {scalar} {any1} {any0} -> ()
   // - Does nothing if total stack size is less than 3.
   // - If {scalar} is zero, {any0} is applied, otherwise {any1} is applied.
   //
   // This function is essentially same as IfElse followed by Apply, but
   // since IfElse inside a list is often already followed by Apply, we
   // would end up with IfElse-Apply-Apply, and the double Apply is
   // inconvenient for the parser.  Using IfElseApply, user would be able
   // to replace expressions like "??!!;!!" with "?!?!!!".
   IfElseApply,

   // Check value type: {any} -> {scalar}
   // - Pushes 1 or 0 depending on whether top of stack matches expected type.
   // - "Scalar" type also matches Value::Type::Empty.
   // - Empty stack is interpreted as having a marker at the bottom.
   TypeCheckScalar,
   TypeCheckList,
   TypeCheckMarker,

   // Query the source location a value: {any} -> {line} {column}
   // - If top of stack did not originate from the source (e.g. it's a
   //   computed result), two zeroes will be pushed to the stack.
   DebugSourceLocation,

   // Query step counter: () -> {count}
   // - There isn't a corresponding function to write to the step counter.
   //   This is to avoid programs bypassing the max steps limit.
   DebugStepCounter,

   // Push marker onto stack: () -> {marker}
   Marker,

   // Create list from stack: {marker} {...} -> {list}
   // - Marker will be removed.
   // - Empty stack is interpreted as having a marker at the bottom,
   //   so creating a list from an empty stack results in empty list.
   ListPack,

   // Expand list to stack: {list} -> {...}
   // - Does nothing if top of stack isn't a list.
   // - Lists are pushed onto the stack in the same order as ListPack,
   //   so last value will be placed at the top.
   // - Marker will not be pushed to the stack since it's not part of the list.
   ListUnpack,

   // Dictionary operations.
   // - Does nothing if there aren't enough arguments above marker.
   // - Set does nothing if top of stack isn't scalar.
   // - All types of values are accepted, including marker.
   // - Keys are converted to scalar before being added to the dictionary.
   //   For example, inserting a list key with elements {1,2} would be
   //   interpreted as inserting a scalar key of "12".  In other words,
   //   the dictionary can not hold keys of arbitrary types.
   DictionaryGet,    // Lookup dictionary entry: {scalar/list} -> {scalar}
   DictionarySet,    // Set dictionary entry: {any} {scalar/list} -> ()

   // Slice a list or string: {list/string} {count} -> {list/string}
   // - Does nothing if there aren't enough arguments above marker.
   // - Count is clamped to be less than or equal to input size.
   // - Negative count is interpreted as zero.
   // - Non-numeric count is interpreted as zero.
   SeqHead,          // Get prefix of up to "count" elements.
   SeqTail,          // Get suffix of up to "count" elements.
   SeqSub,           // Drop "count" elements from prefix.
   SeqChop,          // Drop "count" elements from suffix.

   // Reverse a list or string: {list/string} -> {list/string}
   // - Does nothing if top of stack is a marker.
   SeqReverse,

   // Append to a list or string: {list/string} {list/string} -> {list/string}
   // - Does nothing if there aren't enough arguments above marker.
   //
   // - If first operand is a scalar, both operands will be interpreted as
   //   strings, and the result is a single scalar string:
   //
   //   "a" "b" -> "ab"
   //
   // - If first operand is a list and second operand is scalar, the scalar
   //   element is appended to the list
   //
   //   {a,b} c -> {a,b,c}
   //
   // - If first operand is a list and second operand is a list, the second
   //   operand is unpacked once and the resulting elements are appended to
   //   first operand, i.e. the two lists are joined.  So if you want to
   //   append an element that is a list to another list, the second operand
   //   needs to be a nested list.
   //
   //   {a,b} {c,d} -> {a,b,c,d}
   //   {a,b} {{c,d}} -> {a,b,{c,d}}
   //
   // - If SeqAppend would produce a string or list longer than ((1<<30)-1),
   //   the behavior is undefined.
   SeqAppend,

   // Fetch a list element or string byte: {list/string} {index} -> {value}
   // - Does nothing if there aren't enough arguments above marker.
   // - Negative indices count from back of list/string.
   // - Reading a string element results in a 1-character scalar if index is
   //   within bounds (that's a string of length 1, not a numeric byte code).
   //   Out of bounds read results in empty string.
   // - Reading a list element results in a value if index is within bounds.
   //   Out of bounds read results in a marker.  It's done because it's not
   //   possible to store markers inside lists: Since all functions use
   //   markers to delimit arguments, so attempting to store markers inside
   //   lists will result in the function failing silently due to
   //   insufficient argument).
   // - If index does not convert to a finite integer (e.g. NaN), it's
   //   considered an out-of-bounds read.
   SeqElement,

   // Get list or string size: {list/string} -> {scalar}
   // - Does nothing if top of stack is not a scalar or list.
   SeqSize,

   // Stack operations.
   // - Swap does nothing if stack size is less than 2.
   // - Copy/Drop does nothing if top of stack is not a scalar.
   // - If count is zero or negative for Copy/Drop, the count will be removed
   //   from the stack, and nothing will be copied/dropped.
   // - Copying more than size of stack will result in the operation failing
   //   silently.  It's done this way (as opposed to duplicating markers on
   //   on the stack) on the principle that failing operations should make
   //   minimal modifications to the stack.
   // - Dropping more than size of stack is fine, so you can always specify
   //   infinity to clear the stack.
   StackDup,         // Duplicate top of stack: {any} -> {any} {any}
   StackPop,         // Drop top of stack: {any} -> ()
   StackCopy,        // Copy multiple stack values: {count} -> {...}
   StackDrop,        // Drop multiple stack values: {count} -> ()
   StackSwap,        // Swap top two values: {any1} {any2} -> {any2} {any1}

   // Operations useful for implementing local variables.
   // - Does nothing if top of stack is a marker.
   // - For Peek/Poke, values above the marker get negative indices, while
   //   values below the marker get positive indices.  It's done this way
   //   so that the direction of the indices are consistent with Get/Set.
   // - Get/Set indices are relative to top of stack with the verb and
   //   arguments removed, so "0, get" retrieves what was at stack[2], and
   //   "any, 0, set" modifies what was at stack[3].
   // - Peek/Poke with zero offset will reference the marker itself.
   // - Get/Peek returns marker when trying to read out of bounds.
   // - Set/Poke does nothing when writing out of bounds, except popping
   //   the arguments off the stack.
   StackGet,         // Copy value relative to [top-1]: {index} -> {any}
   StackSet,         // Replace value relative to [top-2]: {any} {index} -> ()
   StackPeek,        // Copy value relative to marker: {offset} -> {any}
   StackPoke,        // Replace value relative to marker: {any} {offset} -> ()

   // Query stack size.
   // - Existing stack contents are left untouched.
   StackSize,        // Count values up to marker: {...} -> {...} {scalar}
   StackFullSize,    // Get current stack size: {...} -> {...} {scalar}

   // Rotate values in top of stack: {...} {count} {offset} -> {...}
   // - Does nothing if there aren't enough values above marker.
   // - If count is greater than size of stack, the whole stack is rotated.
   // - If count is less than or equal to zero, the rotation does not happen
   //   but arguments are still popped off the stack.
   // - If absolute value of offset is greater than size of stack, or if
   //   offset can't be interpreted as integer (e.g. NaN), or if offset is
   //   zero, the rotation does not happen, but arguments are still popped
   //   off the stack.
   // - Positive offset rotates stack elements toward the top.
   //   a b c 3 +1 -> c a b
   //   a b c 3 -1 -> b c a
   //   a b c 3  0 -> a b c
   StackRoll,

   // String comparisons: {scalar/list} {scalar/list} -> {scalar}
   // - Does nothing if there aren't enough values above marker.
   // - Push 1 if comparison result is true, or 0 otherwise.
   // - Forces string interpretation on arguments.
   // - Lists are converted to strings by concatenation without separators,
   //   applied recursively to contained lists.  This function does not do
   //   element-wise comparison of lists.
   StringLessThan,
   StringLessThanOrEqualTo,
   StringGreaterThan,
   StringGreaterThanOrEqualTo,
   StringEqualTo,
   StringNotEqualTo,

   // Numeric operations with two arguments: {scalar} {scalar} -> {scalar}
   // - Does nothing if there aren't enough arguments above marker.
   // - Forces numeric interpretation on arguments.
   // - Arguments that don't convert to numbers are interpreted as NaN.
   NumberAdd,
   NumberSub,
   NumberMul,
   NumberDiv,
   NumberIDiv,
   NumberMod,
   NumberBitwiseLeftShift,
   NumberBitwiseRightShift,
   NumberBitwiseAnd,
   NumberBitwiseOr,
   NumberBitwiseXor,
   NumberLessThan,
   NumberLessThanOrEqualTo,
   NumberGreaterThan,
   NumberGreaterThanOrEqualTo,
   NumberEqualTo,
   NumberNotEqualTo,

   // Numeric conversions with single arguments: {scalar} -> {scalar}
   // - Does nothing if there is no value above marker.
   // - Infinity, -infinity, and NaN all convert to empty string.
   NumberToBigEndianBytes,
   NumberToLittleEndianBytes,
   NumberFromBigEndianBytes,
   NumberFromLittleEndianBytes,

   // Limit rational precision through double conversion: {number} -> {number}
   // - Does nothing if top of stack is a marker.
   // - Does nothing if both numerator and denominator are less than number
   //   of mantissa bits in doubles.
   NumberFastLimitPrecision,

   // Limit rational precision: {number} {bits} -> {number}
   // - Does nothing if there aren't enough arguments above marker.
   // - Does nothing if both numerator and denominator are within
   //   the specified number of bits.
   NumberLimitPrecision,

   // Last enumerator to count the number of builtins.
   BuiltinCount
};

// Translation map from builtin name to enumerator value.
//
// There is an optimization opportunity here in that all builtin operator
// names are known ahead of time, so we should be able to save some cycles
// by constructing a perfect hash.  There are a few libraries for doing this
// at compile time, but I didn't include those to avoid extra dependencies.
//
// Without using perfect hash, an easier optimization would be to replace
// the default std::hash<std::string_view> with a trivial hash that just
// returns the first two bytes.  This works because most of the builtin
// names are one or two bytes.  The end result is a speed up of almost 1%
// when running the Mandelbrot set example.  Or to put it another way,
// it's a change of not even 1%, so we dropped that change.
//
// By the way, replacing "unordered_map" here with "map", leads to a
// slowdown of ~34%.
using BuiltinMap = std::unordered_map<std::string_view, Builtin>;

// Initialize table of token strings to builtin mappings.
void InitBuiltins(BuiltinMap *builtins);

// Initialize set of builtin token strings.
//
// This is used by the syntax highlighter, which only needs to know
// which strings are special and not what values they map to.
void InitBuiltinSet(std::unordered_set<std::string_view> *builtins);

// Lookup user visible function name corresponding to a particular builtin.
//
// This is used by the printer to rewrite certain expressions (e.g. split
// verbs into noun-apply pairs).
std::string_view LookupBuiltinName(Builtin builtin);

// Lookup description string corresponding to a particular builtin.
std::string_view LookupBuiltinDescription(Builtin builtin);

// Lookup number of input arguments associated with a builtin.
//
// This number is not always accurate since some functions take variable
// number of arguments (e.g. StackCopy).  It's only used as a hint for
// the trace function determine how many stack elements to print.
int LookupBuiltinArity(Builtin builtin);

// Lookup number of output values associated with a builtin.
//
// Similar to LookupBuiltinArity, this is not always accurate since
// some functions produce variable number of outputs (e.g. ListUnpack).
// It's only used as a hint for the trace function to determine how
// many stack elements to print.
int LookupBuiltinOutputCount(Builtin builtin);

}  // namespace stutter

#endif  // BUILTINS_H_

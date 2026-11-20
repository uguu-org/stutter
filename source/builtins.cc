#include"builtins.h"

#include<assert.h>

namespace stutter {
namespace {

// Mapping from user visible names to internal builtin identifier,
// plus some debugging information.
//
// To avoid parser ambiguities, we follow a few guidelines:
//
// - No two-character functions that are double characters, such as
//   "==".  These can't be written as verbs since "======" will be
//   tokenized as a noun of "===" and not a verb of "==".
//
// - Avoid single-character functions that are the prefix of some
//   other function.  For example, if we have both "%" and "%=", we
//   would end up with some undesirable parses:
//
//     %%%=%=  ->  "%" verb followed by "=%=" comment, as opposed to
//                 "%" noun followed by "%=" noun.
//     %%%%=%=  ->  "%%" noun followed by "=%=" comment, as opposed to
//                  "%" verb followed by "%=" noun.
//
//   There are some functions where this guideline is not followed,
//   because we expect the function combination to be rare.
//
// It's easy for users to resolve parser ambiguities by inserting
// newlines between tokens, but these functions are designed to
// minimize the need for those, since one of the goals of the Stutter
// language is to have a language that can separate tokens without
// needing extra characters.
//
// The cost optimizing for the parser is that some of the functions
// are different from operators found in mainstream languages, but
// that is a price we are willing to pay.
struct BuiltinInfo
{
   // Token used by parser to name the builtin, e.g. ";".
   const std::string_view name;

   // Minimum number of input arguments for this builtin.
   int arity;

   // Minimum number of output values for this builtin.
   int output_count;

   // Builtin enumerator as a string, e.g. "NoOp".
   const std::string_view description;

   // Builtin enumerator, e.g. "Builtin::NoOp".
   Builtin builtin;
};
static constexpr BuiltinInfo kBuiltinInfoList[] =
{
   #define ID(id)  #id, Builtin::id
   {";",   0, 0, ID(NoOp)},

   {"!",   1, 0, ID(Apply)},
   {"~#",  0, 1, ID(InputByte)},
   {"~$",  0, 1, ID(InputLine)},
   {"$~",  1, 0, ID(Output)},

   {"?",   3, 1, ID(IfElse)},
   {"?!",  3, 0, ID(IfElseApply)},
   {"?\"", 1, 1, ID(TypeCheckScalar)},
   {"?'",  1, 1, ID(TypeCheckList)},
   {"?`",  1, 1, ID(TypeCheckMarker)},
   {"?.",  1, 2, ID(DebugSourceLocation)},
   {"?#",  0, 1, ID(DebugStepCounter)},

   {"`",   0, 1, ID(Marker)},
   {"{",   0, 1, ID(Marker)},
   {"}",   0, 1, ID(ListPack)},
   {"^",   1, 0, ID(ListUnpack)},

   {"(",   1, 1, ID(DictionaryGet)},
   {")",   2, 0, ID(DictionarySet)},

   {"'(",  2, 1, ID(SeqHead)},
   {"')",  2, 1, ID(SeqTail)},
   {"'[",  2, 1, ID(SeqSub)},
   {"']",  2, 1, ID(SeqChop)},
   {"'^",  1, 1, ID(SeqReverse)},
   {"':",  2, 1, ID(SeqElement)},
   {"'#",  1, 1, ID(SeqSize)},
   {"'+",  2, 1, ID(SeqAppend)},

   {"@(",  1, 1, ID(StackDup)},
   {"@)",  1, 0, ID(StackPop)},
   {"@<",  1, 0, ID(StackCopy)},
   {"@>",  1, 0, ID(StackDrop)},
   {"@^",  2, 2, ID(StackSwap)},
   {",",   1, 1, ID(StackGet)},
   {".",   2, 0, ID(StackSet)},
   {"[",   1, 1, ID(StackPeek)},
   {"]",   2, 0, ID(StackPoke)},
   {"@#",  0, 1, ID(StackSize)},
   {"@##", 0, 1, ID(StackFullSize)},
   {"@&",  2, 0, ID(StackRoll)},

   {"$<",  2, 1, ID(StringLessThan)},
   {"$<=", 2, 1, ID(StringLessThanOrEqualTo)},
   {"$>",  2, 1, ID(StringGreaterThan)},
   {"$>=", 2, 1, ID(StringGreaterThanOrEqualTo)},
   {"$=",  2, 1, ID(StringEqualTo)},
   {"$!=", 2, 1, ID(StringNotEqualTo)},

   {"+",   2, 1, ID(NumberAdd)},
   {"-",   2, 1, ID(NumberSub)},
   {"*",   2, 1, ID(NumberMul)},
   {"/",   2, 1, ID(NumberDiv)},
   {":/",  2, 1, ID(NumberIDiv)},
   {"%",   2, 1, ID(NumberMod)},

   {":<",  2, 1, ID(NumberBitwiseLeftShift)},
   {":>",  2, 1, ID(NumberBitwiseRightShift)},
   {":&",  2, 1, ID(NumberBitwiseAnd)},
   {":|",  2, 1, ID(NumberBitwiseOr)},
   {":^",  2, 1, ID(NumberBitwiseXor)},

   {"<",   2, 1, ID(NumberLessThan)},
   {"<=",  2, 1, ID(NumberLessThanOrEqualTo)},
   {">",   2, 1, ID(NumberGreaterThan)},
   {">=",  2, 1, ID(NumberGreaterThanOrEqualTo)},
   {"=",   2, 1, ID(NumberEqualTo)},
   {"!=",  2, 1, ID(NumberNotEqualTo)},

   {"\"",  1, 1, ID(NumberToBigEndianBytes)},
   {"\";", 1, 1, ID(NumberToLittleEndianBytes)},
   {"#",   1, 1, ID(NumberFromBigEndianBytes)},
   {"#;",  1, 1, ID(NumberFromLittleEndianBytes)},
   {"/~",  1, 1, ID(NumberFastLimitPrecision)},
   {"/~~", 2, 1, ID(NumberLimitPrecision)},
   #undef ID
};

// Lookup builtin information given a builtin ID.
static const BuiltinInfo &GetBuiltinInfo(Builtin builtin)
{
   static const BuiltinInfo kInvalidRecord =
   {
      "",
      0,
      0,
      "(error)",
      Builtin::BuiltinCount
   };

   static const std::unordered_map<Builtin, const BuiltinInfo*> info_map =
   []()
   {
      std::unordered_map<Builtin, const BuiltinInfo*> m;
      for(size_t i = 0; i < sizeof(kBuiltinInfoList) / sizeof(BuiltinInfo); i++)
         m[kBuiltinInfoList[i].builtin] = &kBuiltinInfoList[i];
      m[Builtin::BuiltinCount] = &kInvalidRecord;
      return m;
   }();

   return *(info_map.find(builtin)->second);
}

}  // namespace

// Initialize table of token strings to builtin mappings.
void InitBuiltins(BuiltinMap *builtins)
{
   for(size_t i = 0; i < sizeof(kBuiltinInfoList) / sizeof(BuiltinInfo); i++)
   {
      // Names must be unique.  This is checked by the assert below.
      //
      // Values do not need to be unique, but they do need to cover
      // every available function.  This is checked by builtins_test.cc.
      assert(builtins->find(kBuiltinInfoList[i].name) == builtins->end());
      builtins->insert(std::make_pair(kBuiltinInfoList[i].name,
                                      kBuiltinInfoList[i].builtin));
   }
}

// Initialize set of builtin token strings.
void InitBuiltinSet(std::unordered_set<std::string_view> *builtins)
{
   for(size_t i = 0; i < sizeof(kBuiltinInfoList) / sizeof(BuiltinInfo); i++)
      builtins->insert(kBuiltinInfoList[i].name);
}

// Lookup user visible function name corresponding to a particular builtin.
std::string_view LookupBuiltinName(Builtin builtin)
{
   return GetBuiltinInfo(builtin).name;
}

// Lookup description string corresponding to a particular builtin.
std::string_view LookupBuiltinDescription(Builtin builtin)
{
   return GetBuiltinInfo(builtin).description;
}

// Lookup number of input arguments associated with a builtin.
int LookupBuiltinArity(Builtin builtin)
{
   return GetBuiltinInfo(builtin).arity;
}

// Lookup number of output values associated with a builtin.
int LookupBuiltinOutputCount(Builtin builtin)
{
   return GetBuiltinInfo(builtin).output_count;
}

}  // namespace stutter

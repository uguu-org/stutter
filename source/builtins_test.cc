#include"builtins.h"

#include<assert.h>
#include<stdio.h>
#include<unordered_set>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

static void TestInitBuiltins()
{
   BuiltinMap builtins;
   InitBuiltins(&builtins);

   // Verify that we have defined at least one name for every builtin.
   std::unordered_set<int> coverage;
   for(const auto &p : builtins)
      coverage.insert(static_cast<int>(p.second));
   int missing = 0;
   for(int i = 0; i < static_cast<int>(Builtin::BuiltinCount); i++)
   {
      if( coverage.find(i) == coverage.end() )
      {
         missing++;
         printf("Missing name for builtin %d\n", i);
      }
   }
   assert(missing == 0);
}

static void TestInitBuiltinSet()
{
   std::unordered_set<std::string_view> s;
   InitBuiltinSet(&s);
   assert(s.find("!") != s.end());
   assert(s.find("no_such_builtin") == s.end());
}

static void TestLookupBuiltinName()
{
   assert(LookupBuiltinName(Builtin::Apply) == "!");
   assert(LookupBuiltinName(Builtin::BuiltinCount) == "");
}

static void TestLookupBuiltinDescription()
{
   assert(LookupBuiltinDescription(Builtin::NoOp) == "NoOp");
   assert(LookupBuiltinDescription(Builtin::Apply) == "Apply");
}

static void TestLookupBuiltinArity()
{
   assert(LookupBuiltinArity(Builtin::NoOp) == 0);
   assert(LookupBuiltinArity(Builtin::Apply) == 1);
   assert(LookupBuiltinArity(Builtin::StackSwap) == 2);
}

static void TestLookupBuiltinOutputCount()
{
   assert(LookupBuiltinOutputCount(Builtin::NoOp) == 0);
   assert(LookupBuiltinOutputCount(Builtin::SeqElement) == 1);
   assert(LookupBuiltinOutputCount(Builtin::StackSwap) == 2);
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestInitBuiltins();
   stutter::TestInitBuiltinSet();
   stutter::TestLookupBuiltinName();
   stutter::TestLookupBuiltinDescription();
   stutter::TestLookupBuiltinArity();
   stutter::TestLookupBuiltinOutputCount();
   return 0;
}

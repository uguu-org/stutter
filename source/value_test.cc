#include"value.h"

#include<assert.h>
#include<string_view>

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

static void TestTypes()
{
   assert(Value::NewEmpty()->type() == Value::Type::Empty);
   assert(Value::NewScalar("")->type() == Value::Type::Empty);
   assert(Value::NewScalar("nonempty")->type() == Value::Type::Scalar);
   assert(Value::NewScalar(new Number("0"))->type() == Value::Type::Scalar);
   assert(Value::NewList()->type() == Value::Type::List);
   assert(Value::NewMarker()->type() == Value::Type::Marker);
}

static void TestConversion()
{
   RefValue empty1(Value::NewScalar(""));
   RefValue empty2(Value::NewEmpty());
   RefValue nonempty1(Value::NewScalar("0777"));
   RefValue nonempty2(Value::NewScalar("0777"));
   RefValue number1(Value::NewScalar(new Number("0x42")));
   RefValue number2(Value::NewScalar(new Number("0x42")));
   RefValue not_a_number1(Value::NewScalar("not a number"));
   RefValue not_a_number2(Value::NewScalar("not a number"));
   RefValue list1(Value::NewList());
   RefValue list2(Value::NewList());
   RefValue marker1(Value::NewMarker());
   RefValue marker2(Value::NewMarker());

   list1->mutable_list()->push_back(Value::NewScalar("0b10000"));
   list1->mutable_list()->push_back(Value::NewScalar(new Number("0b100")));
   list2->mutable_list()->push_back(Value::NewScalar("-0b10000"));
   list2->mutable_list()->push_back(Value::NewScalar(new Number("-0b100")));

   for(int i = 0; i < 2; i++)
   {
      // Try reading string value before numeric value.
      assert(empty1->AsString() == "");
      assert(empty1->AsNumber().type() == Number::Type::NotANumber);
      assert(nonempty1->AsString() == "0777");
      assert(nonempty1->AsNumber().ToInt() == 511);
      assert(number1->AsString() == "66");
      assert(number1->AsNumber().ToInt() == 66);
      assert(not_a_number1->AsString() == "not a number");
      assert(not_a_number1->AsNumber().type() == Number::Type::NotANumber);
      assert(list1->AsString() == "0b100004");
      assert(list1->AsNumber().type() == Number::Type::NotANumber);
      assert(marker1->AsString() == "");
      assert(marker1->AsNumber().type() == Number::Type::NotANumber);

      // Try reading numeric value before string value.
      assert(empty2->AsNumber().type() == Number::Type::NotANumber);
      assert(empty2->AsString() == "");
      assert(nonempty2->AsNumber().ToInt() == 511);
      assert(nonempty2->AsString() == "0777");
      assert(number2->AsNumber().ToInt() == 66);
      assert(number2->AsString() == "66");
      assert(not_a_number2->AsNumber().type() == Number::Type::NotANumber);
      assert(not_a_number2->AsString() == "not a number");
      assert(list2->AsNumber().type() == Number::Type::NotANumber);
      assert(list2->AsString() == "-0b10000-4");
      assert(marker2->AsString() == "");
      assert(marker2->AsNumber().type() == Number::Type::NotANumber);
   }
}

static void TestReferenceCount()
{
   RefValue a(Value::NewScalar("1"));
   assert(a.use_count() == 1);
   RefValue b = a;
   assert(a.use_count() == 2);
   assert(reinterpret_cast<uintptr_t>(a.get()) ==
          reinterpret_cast<uintptr_t>(b.get()));

   RefValue c(Value::NewList());
   c->mutable_list()->push_back(a);
   c->mutable_list()->push_back(b);
   assert(a.use_count() == 4);
   assert(reinterpret_cast<uintptr_t>(c->mutable_list()->front().get()) ==
          reinterpret_cast<uintptr_t>(a.get()));
   assert(reinterpret_cast<uintptr_t>(c->mutable_list()->back().get()) ==
          reinterpret_cast<uintptr_t>(a.get()));
   assert(c->AsString() == "11");

   a = Value::NewScalar("a");
   b = a;
   c = Value::NewScalar("c");
   assert(a->AsString() == "a");
   assert(b->AsString() == "a");
   assert(c->AsString() == "c");
   assert(a.use_count() == 2);
   assert(b.use_count() == 2);
   assert(c.use_count() == 1);

   a.swap(b);
   assert(a->AsString() == "a");
   assert(b->AsString() == "a");
   assert(c->AsString() == "c");
   assert(a.use_count() == 2);
   assert(b.use_count() == 2);
   assert(c.use_count() == 1);

   a.swap(c);
   assert(a->AsString() == "c");
   assert(b->AsString() == "a");
   assert(c->AsString() == "a");
   assert(a.use_count() == 1);
   assert(b.use_count() == 2);
   assert(c.use_count() == 2);
}

static void TestGetLiveValueCount()
{
   const int init_count = Value::GetLiveValueCount();

   {
      RefValue s1 = Value::NewScalar("a");
      assert(Value::GetLiveValueCount() == init_count + 1);
      RefValue s2 = s1;
      assert(Value::GetLiveValueCount() == init_count + 1);

      RefValue l = Value::NewList();
      assert(Value::GetLiveValueCount() == init_count + 2);
      l->mutable_list()->push_back(Value::NewScalar(Number::Zero()));
      assert(Value::GetLiveValueCount() == init_count + 3);
   }
   assert(Value::GetLiveValueCount() == init_count);

   RefValue marker = Value::NewMarker();
   assert(Value::GetLiveValueCount() == init_count);

   RefValue empty = Value::NewEmpty();
   assert(Value::GetLiveValueCount() == init_count);

   {
      ValueStack stack;
      stack.Push(Value::NewScalar("a"));
      assert(Value::GetLiveValueCount() == init_count + 1);
      stack.Pop();
      assert(Value::GetLiveValueCount() == init_count);

      stack.Push(Value::NewList());
      assert(Value::GetLiveValueCount() == init_count + 1);
      stack.Get(0)->mutable_list()->push_back(Value::NewScalar("b"));
      assert(Value::GetLiveValueCount() == init_count + 2);
   }
   assert(Value::GetLiveValueCount() == init_count);

   {
      ValueDictionary dictionary;
      dictionary.Add("k1", Value::NewScalar("v1"));
      assert(Value::GetLiveValueCount() == init_count + 1);
      dictionary.Lookup("k1");
      assert(Value::GetLiveValueCount() == init_count + 1);
      dictionary.Lookup("k2");
      assert(Value::GetLiveValueCount() == init_count + 1);
      dictionary.Add("k1", Value::NewScalar("k1"));
      assert(Value::GetLiveValueCount() == init_count);

      dictionary.Add("k3", Value::NewScalar("v3"));
      dictionary.Add("k4", Value::NewScalar("v4"));
      assert(Value::GetLiveValueCount() == init_count + 2);
   }
   assert(Value::GetLiveValueCount() == init_count);
}

static void TestValueStack()
{
   ValueStack s;
   assert(s.Empty());
   assert(s.Get(0)->type() == Value::Type::Marker);
   assert(s.Get(1)->type() == Value::Type::Marker);
   assert(s.Get(-1)->type() == Value::Type::Marker);
   assert(s.Type(0) == Value::Type::Marker);
   assert(s.Type(1) == Value::Type::Marker);
   assert(s.Type(-1) == Value::Type::Marker);

   s.Push(Value::NewScalar("1"));
   assert(s.Get(0)->AsString() == "1");
   assert(s.Size() == 1);
   s.Push(Value::NewScalar("2"));
   assert(s.Get(0)->AsString() == "2");
   assert(s.Get(1)->AsString() == "1");
   assert(s.Size() == 2);
   s.Push(Value::NewScalar("3"));
   assert(s.Get(0)->AsString() == "3");
   assert(s.Get(1)->AsString() == "2");
   assert(s.Get(2)->AsString() == "1");
   assert(s.Size() == 3);

   RefValue r = s.Pop();
   assert(s.Get(0)->AsString() == "2");
   assert(s.Get(1)->AsString() == "1");
   assert(s.Size() == 2);
   assert(r->AsString() == "3");
   assert(r.use_count() == 1);

   r = s.Pop();
   assert(s.Get(0)->AsString() == "1");
   assert(r->AsString() == "2");
   assert(s.Size() == 1);
   s.Pop();
   assert(s.Empty());

   s.Push(Value::NewScalar("1"));
   assert(s.Type(-1) == Value::Type::Marker);
   assert(s.Type(0) == Value::Type::Scalar);
   assert(s.Type(1) == Value::Type::Marker);
   s.Push(Value::NewEmpty());
   assert(s.Type(-1) == Value::Type::Marker);
   assert(s.Type(0) == Value::Type::Empty);
   assert(s.Type(1) == Value::Type::Scalar);
   assert(s.Type(2) == Value::Type::Marker);
   assert(s.Type(-1) == Value::Type::Marker);
   s.Push(Value::NewMarker());
   assert(s.Type(0) == Value::Type::Marker);
   assert(s.Type(1) == Value::Type::Empty);
   assert(s.Type(2) == Value::Type::Scalar);
   assert(s.Type(3) == Value::Type::Marker);
   s.Push(Value::NewList());
   assert(s.Type(-1) == Value::Type::Marker);
   assert(s.Type(0) == Value::Type::List);
   assert(s.Type(1) == Value::Type::Marker);
   assert(s.Type(2) == Value::Type::Empty);
   assert(s.Type(3) == Value::Type::Scalar);
   assert(s.Type(4) == Value::Type::Marker);
}

static void TestValueDictionary()
{
   ValueDictionary d;
   assert(d.Lookup("")->AsString() == "");
   assert(d.dictionary().empty());
   assert(d.Lookup("nonexistent key")->AsString() == "nonexistent key");
   assert(d.dictionary().empty());

   RefValue a = Value::NewScalar("a");
   assert(a.use_count() == 1);
   for(int i = 0; i < 2; i++)
   {
      d.Add("key1", a);
      assert(d.dictionary().size() == 1);
      assert(a.use_count() == 2);
      assert(d.Lookup("key1")->AsString() == "a");
   }
   d.Add("key1", Value::NewScalar("key1"));
   assert(d.dictionary().size() == 0);
   assert(d.Lookup("key1")->AsString() == "key1");
   assert(a.use_count() == 1);

   d.Add("key1", a);
   a.reset();
   assert(d.Lookup("key1")->AsString() == "a");

   for(int i = 0; i < 2; i++)
   {
      d.Add("key2", Value::NewScalar("b"));
      assert(d.dictionary().size() == 2);
      assert(d.Lookup("key1")->AsString() == "a");
      assert(d.Lookup("key2")->AsString() == "b");
   }

   for(int i = 0; i < 2; i++)
   {
      d.Add("", Value::NewMarker());
      assert(d.dictionary().size() == 3);
      assert(d.Lookup("")->type() == Value::Type::Marker);
   }
   d.Add("", Value::NewEmpty());
   assert(d.dictionary().size() == 2);
   assert(d.Lookup("")->type() == Value::Type::Empty);

   a = Value::NewList();
   a->mutable_list()->push_back(Value::NewScalar("p"));
   a->mutable_list()->push_back(Value::NewScalar("q"));
   d.Add("key3", a);
   d.Add("key4", a);
   assert(d.dictionary().size() == 4);
   assert(a.use_count() == 3);
   assert(d.Lookup("key3")->type() == Value::Type::List);
   assert(d.Lookup("key3")->mutable_list()->size() == 2);
   assert(d.Lookup("key4")->mutable_list()->size() == 2);
   d.Lookup("key3")->mutable_list()->push_back(Value::NewMarker());
   assert(d.Lookup("key3")->mutable_list()->size() == 3);
   assert(d.Lookup("key4")->mutable_list()->size() == 3);

   d.Add("key1", Value::NewScalar("key1"));
   assert(d.dictionary().size() == 3);
   d.Add("key2", Value::NewScalar("key2"));
   assert(d.dictionary().size() == 2);
   d.Add("key3", Value::NewScalar("key3"));
   assert(d.dictionary().size() == 1);
   d.Add("key4", Value::NewScalar("key4"));
   assert(d.dictionary().size() == 0);

   d.Add("key5", Value::NewScalar("value5"));
   assert(d.Lookup("key5")->AsString() == "value5");
   assert(d.dictionary().size() == 1);
   d.Add("key5", Value::NewEmpty());
   assert(d.Lookup("key5")->AsString() == "");
   assert(d.dictionary().size() == 1);
   d.Add("key5", Value::NewScalar("key5"));
   assert(d.dictionary().size() == 0);
}

static bool HasExpectedType(ValueDictionary::ValueOrLoop x,
                            Value::Type expected)
{
   return std::holds_alternative<RefValue>(x) &&
          std::get<RefValue>(x)->type() == expected;
}
static bool HasExpectedValue(ValueDictionary::ValueOrLoop x,
                             std::string_view expected)
{
   return std::holds_alternative<RefValue>(x) &&
          std::get<RefValue>(x)->AsString() == expected;
}
static bool IsInfiniteLoop(ValueDictionary::ValueOrLoop x)
{
   return std::holds_alternative<ValueDictionary::LookupLoop>(x);
}

static void TestRecursiveLookup()
{
   ValueDictionary d;

   d.Add("1", Value::NewScalar("2"));
   d.Add("2", Value::NewMarker());
   assert(HasExpectedType(d.RecursiveLookup("1"), Value::Type::Marker));
   assert(HasExpectedType(d.RecursiveLookup("2"), Value::Type::Marker));
   d.Add("1", Value::NewScalar("1"));
   d.Add("2", Value::NewScalar("2"));
   assert(d.dictionary().size() == 0);

   assert(HasExpectedValue(d.RecursiveLookup("a"), "a"));
   d.Add("a", Value::NewScalar("b"));
   assert(d.dictionary().size() == 1);
   assert(HasExpectedValue(d.RecursiveLookup("a"), "b"));
   assert(HasExpectedValue(d.RecursiveLookup("b"), "b"));
   d.Add("b", Value::NewScalar("c"));
   assert(d.dictionary().size() == 2);
   assert(HasExpectedValue(d.RecursiveLookup("a"), "c"));
   assert(HasExpectedValue(d.RecursiveLookup("b"), "c"));
   assert(HasExpectedValue(d.RecursiveLookup("c"), "c"));
   d.Add("c", Value::NewScalar("d"));
   assert(d.dictionary().size() == 3);
   assert(HasExpectedValue(d.RecursiveLookup("a"), "d"));
   assert(HasExpectedValue(d.RecursiveLookup("b"), "d"));
   assert(HasExpectedValue(d.RecursiveLookup("c"), "d"));
   assert(HasExpectedValue(d.RecursiveLookup("d"), "d"));
   d.Add("b", Value::NewScalar("b"));
   assert(d.dictionary().size() == 2);
   assert(HasExpectedValue(d.RecursiveLookup("a"), "b"));
   assert(HasExpectedValue(d.RecursiveLookup("b"), "b"));
   assert(HasExpectedValue(d.RecursiveLookup("c"), "d"));
   assert(HasExpectedValue(d.RecursiveLookup("d"), "d"));
   d.Add("c", Value::NewScalar("c"));
   assert(d.dictionary().size() == 1);
   assert(HasExpectedValue(d.RecursiveLookup("a"), "b"));
   assert(HasExpectedValue(d.RecursiveLookup("b"), "b"));
   assert(HasExpectedValue(d.RecursiveLookup("c"), "c"));
   assert(HasExpectedValue(d.RecursiveLookup("d"), "d"));
   d.Add("a", Value::NewScalar("a"));
   assert(d.dictionary().size() == 0);
   assert(HasExpectedValue(d.RecursiveLookup("a"), "a"));
   assert(HasExpectedValue(d.RecursiveLookup("b"), "b"));
   assert(HasExpectedValue(d.RecursiveLookup("c"), "c"));
   assert(HasExpectedValue(d.RecursiveLookup("d"), "d"));

   d.Add("loop1", Value::NewScalar("loop2"));
   d.Add("loop2", Value::NewScalar("loop1"));
   d.Add("no_loop", Value::NewScalar("no_loop"));
   assert(d.dictionary().size() == 2);
   assert(d.Lookup("loop1")->AsString() == "loop2");
   assert(d.Lookup("loop2")->AsString() == "loop1");
   assert(d.Lookup("no_loop")->AsString() == "no_loop");
   assert(IsInfiniteLoop(d.RecursiveLookup("loop1")));
   assert(IsInfiniteLoop(d.RecursiveLookup("loop2")));
   assert(!IsInfiniteLoop(d.RecursiveLookup("no_loop")));

   d.Add("indirect_loop", Value::NewScalar("loop1"));
   assert(d.dictionary().size() == 3);
   assert(d.Lookup("indirect_loop")->AsString() == "loop1");
   assert(IsInfiniteLoop(d.RecursiveLookup("indirect_loop")));

   RefValue list1 = Value::NewList();
   list1->mutable_list()->push_back(Value::NewScalar("not_loop1"));
   RefValue list2 = Value::NewList();
   list2->mutable_list()->push_back(Value::NewScalar("not_"));
   list2->mutable_list()->push_back(Value::NewScalar("loop2"));
   d.Add("not_loop1", list1);
   d.Add("not_loop2", list2);
   assert(!IsInfiniteLoop(d.RecursiveLookup("not_loop1")));
   assert(!IsInfiniteLoop(d.RecursiveLookup("not_loop2")));
   assert(HasExpectedType(d.RecursiveLookup("not_loop1"), Value::Type::List));
   assert(HasExpectedType(d.RecursiveLookup("not_loop2"), Value::Type::List));
   assert(HasExpectedValue(d.RecursiveLookup("not_loop1"), "not_loop1"));
   assert(HasExpectedValue(d.RecursiveLookup("not_loop2"), "not_loop2"));
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestTypes();
   stutter::TestConversion();
   stutter::TestReferenceCount();
   stutter::TestGetLiveValueCount();
   stutter::TestValueStack();
   stutter::TestValueDictionary();
   stutter::TestRecursiveLookup();
   return 0;
}

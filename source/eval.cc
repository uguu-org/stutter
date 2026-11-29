#include"eval.h"

#include<assert.h>
#include<algorithm>

#include"common.h"

namespace stutter {
namespace {

// Apply top of stack.
//
// Having a dedicated "apply" function enables the language to have
// user-defined functions.  Recall that tokens come in two types:
//
// - Nouns: values that are pushed onto the stack without evaluation.
//
// - Verbs: functions that are evaluated immediately.
//
// To support user-defined functions, we need tokens that behave like
// nouns during function definition, but work like verbs when the
// function is invoked.  This language solved this by defining
// functions as a list of nouns, then transform all "apply" nouns to
// verbs when the list is applied as a function.
static void Apply(Env *env)
{
   switch( env->stack.Type(0) )
   {
      case Value::Type::Empty:
      case Value::Type::Scalar:
         env->instructions.push_back(Instruction::Verb(env->stack.Pop()));
         return;

      case Value::Type::List:
         if( RefValue operand = env->stack.Pop(); !(operand->list().empty()) )
            env->instructions.push_back(Instruction::Verb(operand));
         return;

      case Value::Type::Marker:
         return;
   }
   UNREACHABLE();
}

// Apply verb from instruction queue.
static void ApplyStep(Env *env, RefValue operand)
{
   switch( operand->type() )
   {
      case Value::Type::Empty:
      case Value::Type::Scalar:
         {
            // Recursively resolve the value to something executable.
            ValueDictionary::ValueOrLoop x =
               env->dictionary.RecursiveLookup(operand->AsString());
            if( std::holds_alternative<ValueDictionary::LookupLoop>(x) )
            {
               // Values that resolve to infinite loops are pushed to
               // the stack without execution.
               env->stack.Push(operand);
               return;
            }

            RefValue value = std::get<RefValue>(x);
            switch( value->type() )
            {
               case Value::Type::Empty:
               case Value::Type::Scalar:
                  // Value has been resolved, so it's guaranteed to
                  // not be in the dictionary.  We still need to do
                  // another lookup to see if it's a builtin.
                  if( const Builtin func =
                         env->LookupBuiltin(value->AsString());
                      func != Builtin::BuiltinCount )
                  {
                     // Builtin function.
                     RunBuiltin(env, func);
                  }
                  else
                  {
                     // Not a builtin, add value to stack as is.
                     env->stack.Push(value);
                  }
                  return;

               case Value::Type::List:
                  if( !(value->list().empty()) )
                     env->instructions.push_back(Instruction::Verb(value));
                  return;
               case Value::Type::Marker:
                  env->stack.Push(value);
                  return;
            }
            UNREACHABLE();
         }
         UNREACHABLE();

      case Value::Type::List:
         UNREACHABLE();

      case Value::Type::Marker:
         env->stack.Push(Value::NewMarker());
         return;
   }
   UNREACHABLE();
}

// Read one byte of input.
static void InputByte(Env *env)
{
   char c;
   if( !(env->input->get(c)) )
      env->stack.Push(Value::NewMarker());
   else
      env->stack.Push(Value::NewScalar(Number::FromInt(c & 0xff)));
}

// Read one line of input.
static void InputLine(Env *env)
{
   std::string line;
   if( !(std::getline(*(env->input), line)) )
      env->stack.Push(Value::NewMarker());
   else
      env->stack.Push(Value::NewScalar(line));
}

// Output scalar.
static void Output(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   *(env->output) << env->stack.Pop()->AsString();
}

// Conditional expression.
//
// The operands follow the order "{condition} {true} {false}".  This is the
// same order as the "ifelse" operator in PostScript, which coincidentally
// matches the shape of conditional expressions in most languages.
//
// If I were picking a different order, the best alternative would be
// "{true} {false} {condition}".  This is actually the order I started with,
// but I find myself doing StackRoll all the time to move the condition
// below the true and false branches.  This has to do with language
// conventions:
//
// - Arguments to functions are passed on the stack.
//
// - Thus, a conditional expression that depends on function arguments will
//   need to get at the function arguments, and inserting true and false
//   branches below the function arguments is is inconvenient.
//
// - Meanwhile, due to how the language encourages moving basic blocks to
//   separate lists, lists are often inside dictionaries and can be placed
//   anywhere on the stack more easily.
//
// So "{condition} {true} {false}" order is generally more convenient.
//
// We can still consider other orders:
//
// - {condition} {false} {true} = probably trolling.
//
// - {false} {condition} {true} = what kind of psychopath design conditional
//   expressions like this?
//
// These other orders are worth considering for an esoteric language, but
// Stutter is generally designed with practicality in mind, and the most
// practical order is "{condition} {true} {false}".
static void IfElseSelect(Env *env)
{
   RefValueList *s = env->stack.mutable_stack();
   const int condition = env->stack.Size() - 3;
   const int branch =
      condition + ((*s)[condition]->AsNumber().IsZero() ? 2 : 1);
   (*s)[condition].swap((*s)[branch]);
   env->stack.Pop();
   env->stack.Pop();
}

static void IfElse(Env *env)
{
   if( env->stack.Size() < 3 )
      return;
   IfElseSelect(env);
}

// Same as IfElse, but make the result applicable immediately.
static void IfElseApply(Env *env)
{
   if( env->stack.Size() < 3 )
      return;
   IfElseSelect(env);

   // Move selected value from value stack to instruction stack so
   // that it's applied in the next step.  We don't want to call
   // ApplyStep to apply the value right away because we want the
   // selected value to be visible in trace mode.
   if( RefValue value = env->stack.Pop();
       value->type() != Value::Type::List || !(value->list().empty()) )
   {
      env->instructions.push_back(Instruction::Verb(value));
   }
}

// Check for scalar type at top of stack.
static void TypeCheckScalar(Env *env)
{
   RefValue operand = env->stack.Pop();
   env->stack.Push(Value::NewScalar(Number::FromInt(
      operand->type() == Value::Type::Scalar ||
      operand->type() == Value::Type::Empty ? 1 : 0)));
}

// Check for list or marker type at top of stack.
static void TypeCheck(Env *env, Value::Type expected_type)
{
   env->stack.Push(Value::NewScalar(Number::FromInt(
      env->stack.Pop()->type() == expected_type ? 1 : 0)));
}

// Get a value's original source location.
static void DebugSourceLocation(Env *env)
{
   RefValue value = env->stack.Pop();
   env->stack.Push(Value::NewScalar(Number::FromInt(value->line())));
   env->stack.Push(Value::NewScalar(Number::FromInt(value->column())));
}

// Query current step counter.
static void DebugStepCounter(Env *env)
{
   env->stack.Push(Value::NewScalar(Number::FromInt(env->steps)));
}

// Create list from stack.
static void ListPack(Env *env)
{
   RefValue value = Value::NewList();
   while( env->stack.Type(0) != Value::Type::Marker )
      value->mutable_list()->push_back(env->stack.Pop());

   // Remove marker.
   env->stack.Pop();

   std::reverse(value->mutable_list()->begin(), value->mutable_list()->end());
   env->stack.Push(value);
}

// Expand list to stack.
static void ListUnpack(Env *env)
{
   if( env->stack.Type(0) != Value::Type::List )
      return;
   RefValue operand = env->stack.Pop();
   env->stack.mutable_stack()->insert(env->stack.mutable_stack()->end(),
                                      operand->list().begin(),
                                      operand->list().end());
}

// Lookup dictionary entry.
static void DictionaryGet(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   RefValue key = env->stack.Pop();
   env->stack.Push(env->dictionary.Lookup(key->AsString()));
}

// Write dictionary entry.
static void DictionarySet(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   RefValue key = env->stack.Pop();
   env->dictionary.Add(key->AsString(), env->stack.Pop());
}

// Append a scalar or list to another list.
static void ListAppendInPlace(RefValueList *output, RefValue tail)
{
   switch( tail->type() )
   {
      case Value::Type::Empty:
      case Value::Type::Scalar:
         output->push_back(tail);
         return;
      case Value::Type::List:
         for(const RefValue &e : tail->list())
            output->push_back(e);
         return;
      case Value::Type::Marker:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Append some element to a list.
static void ListAppend(Env *env)
{
   RefValue b = env->stack.Pop();

   // If list on the stack is unique, we will modify it in-place.
   // This avoids the cost of having to copy all list elements.
   //
   // We don't do the same optimization for strings because it's a
   // mess to deal with the automatic conversion to and from numbers.
   if( RefValue &value = env->stack.mutable_stack()->back();
       value.use_count() == 1 )
   {
      value->ClearText();
      ListAppendInPlace(value->mutable_list(), b);
      return;
   }

   // List on the stack has multiple references.  We will create a copy
   // with the new element appended.
   RefValue a = env->stack.Pop();
   RefValue r = Value::NewList();
   for(const RefValue &e : a->list())
      r->mutable_list()->push_back(e);
   ListAppendInPlace(r->mutable_list(), b);
   env->stack.Push(r);
}

// Functors for SeqKeep and SeqDrop.
struct SeqTypeString
{
   static int Size(RefValue &value)
   {
      return static_cast<int>(value->AsString().size());
   }
   static RefValue MakeEmpty()
   {
      return Value::NewEmpty();
   }
   static RefValue Head(RefValue &value, int size)
   {
      return Value::NewScalar(value->AsString().substr(0, size));
   }
   static RefValue Tail(RefValue &value, int size)
   {
      const std::string &s = value->AsString();
      return Value::NewScalar(s.substr(s.size() - size));
   }
};

struct SeqTypeList
{
   static int Size(RefValue &value)
   {
      return static_cast<int>(value->list().size());
   }
   static RefValue MakeEmpty()
   {
      return Value::NewList();
   }
   static RefValue Head(RefValue &value, int size);
   static RefValue Tail(RefValue &value, int size);
};

RefValue SeqTypeList::Head(RefValue &value, int size)
{
   // Modify list in-place if value is unique.
   if( value.use_count() == 1 )
   {
      value->ClearText();
      value->mutable_list()->resize(size);
      return value;
   }

   RefValue r = Value::NewList();
   r->mutable_list()->reserve(size);
   for(int i = 0; i < size; i++)
      r->mutable_list()->push_back(value->list()[i]);
   return r;
}

RefValue SeqTypeList::Tail(RefValue &value, int size)
{
   // Modify list in-place if value is unique.
   if( value.use_count() == 1 )
   {
      value->ClearText();
      RefValueList *l = value->mutable_list();
      l->erase(l->begin(), l->begin() + (l->size() - size));
      return value;
   }

   RefValue r = Value::NewList();
   r->mutable_list()->reserve(size);
   const int offset = static_cast<int>(value->list().size()) - size;
   for(int i = 0; i < size; i++)
      r->mutable_list()->push_back(value->list()[offset + i]);
   return r;
}

template<typename SeqType>
struct SeqOpHead
{
   static RefValue Keep(RefValue &value, int size)
   {
      return SeqType::Head(value, size);
   }
   static RefValue Drop(RefValue &value, int size)
   {
      return SeqType::Tail(value, SeqType::Size(value) - size);
   }
};

template<typename SeqType>
struct SeqOpTail
{
   static RefValue Keep(RefValue &value, int size)
   {
      return SeqType::Tail(value, size);
   }
   static RefValue Drop(RefValue &value, int size)
   {
      return SeqType::Head(value, SeqType::Size(value) - size);
   }
};

// Common kernel for SeqHead and SeqTail.
template<typename SeqType, typename SeqOp>
static void SeqKeep(Env *env, RefValue &seq, RefValue &count)
{
   const int cmp = count->AsNumber().Compare(SeqType::Size(seq));
   if( cmp > 0 )
   {
      // Count is larger than sequence size, so we will return the
      // original sequence as is.
      env->stack.Push(seq);
      return;
   }
   if( cmp == 0 )
   {
      if( count->AsNumber().type() == Number::Type::NotANumber )
      {
         // Count is NaN, which we interpret as zero, so we will return
         // an empty sequence.
         env->stack.Push(SeqType::MakeEmpty());
         return;
      }

      // Count is equal to sequence size, so we will return the original
      // sequence as is.
      env->stack.Push(seq);
      return;
   }
   if( count->AsNumber().Compare(0) < 0 )
   {
      // Count is less than zero, which we will interpret as zero, so
      // we will return an empty sequence.
      env->stack.Push(SeqType::MakeEmpty());
      return;
   }

   // Count is some positive number that is less than sequence size.
   env->stack.Push(SeqOp::Keep(seq, count->AsNumber().ToInt()));
}

// Common kernel for SeqSub and SeqChop.
template<typename SeqType, typename SeqOp>
static void SeqDrop(Env *env, RefValue &seq, RefValue &count)
{
   const int cmp = count->AsNumber().Compare(SeqType::Size(seq));
   if( cmp > 0 )
   {
      // Count is larger than sequence size, so we will return an
      // empty sequence.
      env->stack.Push(SeqType::MakeEmpty());
      return;
   }
   if( cmp == 0 )
   {
      if( count->AsNumber().type() == Number::Type::NotANumber )
      {
         // Count is NaN, which we interpret as zero, so we will return
         // the original sequence as is.
         env->stack.Push(seq);
         return;
      }

      // Count is equal to sequence size, so we will return an empty sequence.
      env->stack.Push(SeqType::MakeEmpty());
      return;
   }
   if( count->AsNumber().Compare(0) < 0 )
   {
      // Count is less than zero, which we will interpret as zero, so
      // we will return the original sequence as is.
      env->stack.Push(seq);
      return;
   }

   // Count is some positive number that is less than sequence size.
   env->stack.Push(SeqOp::Drop(seq, count->AsNumber().ToInt()));
}

// Get sequence prefix.
static void SeqHead(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }
   RefValue count = env->stack.Pop();
   RefValue seq = env->stack.Pop();

   switch( seq->type() )
   {
      case Value::Type::Empty:
         env->stack.Push(seq);
         return;
      case Value::Type::Scalar:
         SeqKeep<SeqTypeString, SeqOpHead<SeqTypeString>>(env, seq, count);
         return;
      case Value::Type::List:
         SeqKeep<SeqTypeList, SeqOpHead<SeqTypeList>>(env, seq, count);
         return;
      case Value::Type::Marker:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Get sequence suffix.
static void SeqTail(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }
   RefValue count = env->stack.Pop();
   RefValue seq = env->stack.Pop();

   switch( seq->type() )
   {
      case Value::Type::Empty:
         env->stack.Push(seq);
         return;
      case Value::Type::Scalar:
         SeqKeep<SeqTypeString, SeqOpTail<SeqTypeString>>(env, seq, count);
         return;
      case Value::Type::List:
         SeqKeep<SeqTypeList, SeqOpTail<SeqTypeList>>(env, seq, count);
         return;
      case Value::Type::Marker:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Drop sequence prefix.
static void SeqSub(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }
   RefValue count = env->stack.Pop();
   RefValue seq = env->stack.Pop();

   switch( seq->type() )
   {
      case Value::Type::Empty:
         env->stack.Push(seq);
         return;
      case Value::Type::Scalar:
         SeqDrop<SeqTypeString, SeqOpHead<SeqTypeString>>(env, seq, count);
         return;
      case Value::Type::List:
         SeqDrop<SeqTypeList, SeqOpHead<SeqTypeList>>(env, seq, count);
         return;
      case Value::Type::Marker:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Drop sequence suffix.
static void SeqChop(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }
   RefValue count = env->stack.Pop();
   RefValue seq = env->stack.Pop();

   switch( seq->type() )
   {
      case Value::Type::Empty:
         env->stack.Push(seq);
         return;
      case Value::Type::Scalar:
         SeqDrop<SeqTypeString, SeqOpTail<SeqTypeString>>(env, seq, count);
         return;
      case Value::Type::List:
         SeqDrop<SeqTypeList, SeqOpTail<SeqTypeList>>(env, seq, count);
         return;
      case Value::Type::Marker:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Reverse a list.
static void ListReverse(Env *env)
{
   RefValue &value = env->stack.mutable_stack()->back();
   if( value->list().size() < 2 )
      return;

   // Modify list in-place if value is unique.
   if( value.use_count() == 1 )
   {
      value->ClearText();
      RefValueList *l = value->mutable_list();
      std::reverse(l->begin(), l->end());
      return;
   }

   // Create a new value.
   RefValue r = Value::NewList();
   r->mutable_list()->reserve(value->list().size());
   r->mutable_list()->insert(r->mutable_list()->end(),
                             value->mutable_list()->rbegin(),
                             value->mutable_list()->rend());
   env->stack.mutable_stack()->back().swap(r);
}

// Reverse a sequence.
static void SeqReverse(Env *env)
{
   switch( env->stack.Type(0) )
   {
      case Value::Type::Scalar:
         if( env->stack.mutable_stack()->back()->AsString().size() >= 2 )
         {
            std::string s = env->stack.Pop()->AsString();
            std::reverse(s.begin(), s.end());
            env->stack.Push(Value::NewScalar(s));
         }
         return;
      case Value::Type::List:
         ListReverse(env);
         return;
      case Value::Type::Empty:
      case Value::Type::Marker:
         return;
   }
   UNREACHABLE();
}

// Append two sequences.
static void SeqAppend(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;

   switch( env->stack.Type(1) )
   {
      case Value::Type::Empty:
         {
            RefValue b = env->stack.Pop();
            switch( b->type() )
            {
               case Value::Type::Empty:
               case Value::Type::Scalar:
                  // Replace empty with empty or scalar.
                  env->stack.mutable_stack()->back().swap(b);
                  return;
               case Value::Type::List:
                  // Replace empty with list serialized as string.
                  env->stack.Pop();
                  env->stack.Push(Value::NewScalar(b->AsString()));
                  return;
               case Value::Type::Marker:
                  UNREACHABLE();
            }
            UNREACHABLE();
         }
         UNREACHABLE();

      case Value::Type::Scalar:
         // Append scalar to scalar.
         //
         // If the resulting string would be longer than 1<<30 bytes,
         // the append may succeed here but other operations may fail
         // later, since we generally assume size fits in "int".  We
         // could add a check here to make the behavior well-defined,
         // but testing it is a chore, so we don't bother.
         {
            RefValue b = env->stack.Pop();
            RefValue a = env->stack.Pop();
            env->stack.Push(Value::NewScalar(a->AsString() + b->AsString()));
         }
         return;

      case Value::Type::List:
         // Append list or scalar to list.
         //
         // Similar to strings, lists longer than 1<<30 elements may
         // cause trouble later, but we don't check.
         ListAppend(env);
         return;

      case Value::Type::Marker:
         return;
   }
   UNREACHABLE();
}

// Get string element.
static void SeqElementString(Env *env)
{
   RefValue index = env->stack.Pop();
   RefValue text_value = env->stack.Pop();
   assert(index->type() == Value::Type::Scalar);
   assert(text_value->type() == Value::Type::Scalar);

   // Return empty string if index is out of bounds.
   //
   // Note that "i_index < -text_size" will also take care of NaN,
   // since Number::kConversionError is the lowest negative value.
   int i_index = index->AsNumber().ToInt();
   const int text_size = static_cast<int>(text_value->AsString().size());
   if( i_index >= text_size || i_index < -text_size )
   {
      env->stack.Push(Value::NewEmpty());
      return;
   }

   // Return character.
   if( i_index < 0 )
      i_index += text_size;
   env->stack.Push(Value::NewScalar(
      std::string(1, text_value->AsString()[i_index])));
}

// Get list element.
static void SeqElementList(Env *env)
{
   RefValue index = env->stack.Pop();
   RefValue list_value = env->stack.Pop();
   assert(index->type() == Value::Type::Scalar);
   assert(list_value->type() == Value::Type::List);

   // Return marker if index is out of bounds.
   //
   // Note that "i_index < -list_size" will also take care of NaN,
   // since Number::kConversionError is the lowest negative value.
   int i_index = index->AsNumber().ToInt();
   const int list_size = static_cast<int>(list_value->list().size());
   if( i_index >= list_size || i_index < -list_size )
   {
      env->stack.Push(Value::NewMarker());
      return;
   }

   // Return element.
   if( i_index < 0 )
      i_index += list_size;
   env->stack.Push(list_value->list()[i_index]);
}

// Get sequence element.
static void SeqElement(Env *env)
{
   switch( env->stack.Type(0) )
   {
      case Value::Type::Empty:
      case Value::Type::List:
         // Index is either an empty string or list, and neither of those
         // converts to integer, so all reads are out-of-bounds.
         switch( env->stack.Type(1) )
         {
            case Value::Type::Empty:
            case Value::Type::Scalar:
               // Out-of-bounds read on scalar.
               env->stack.Pop();
               env->stack.Pop();
               env->stack.Push(Value::NewEmpty());
               return;
            case Value::Type::List:
               // Out-of-bounds read on list.
               env->stack.Pop();
               env->stack.Pop();
               env->stack.Push(Value::NewMarker());
               return;
            case Value::Type::Marker:
               // No-op due to insufficient arguments.
               return;
         }
         UNREACHABLE();

      case Value::Type::Scalar:
         switch( env->stack.Type(1) )
         {
            case Value::Type::Empty:
               // Reading an empty scalar always results in out-of-bounds.
               env->stack.Pop();
               env->stack.Pop();
               env->stack.Push(Value::NewEmpty());
               return;
            case Value::Type::Scalar:
               SeqElementString(env);
               return;
            case Value::Type::List:
               SeqElementList(env);
               return;
            case Value::Type::Marker:
               // No-op due to insufficient arguments.
               return;
         }
         UNREACHABLE();

      case Value::Type::Marker:
         // No-op due to insufficient arguments.
         return;
   }
   UNREACHABLE();
}

// Get size of sequence.
static void SeqSize(Env *env)
{
   switch( env->stack.Type(0) )
   {
      case Value::Type::Empty:
         env->stack.Pop();
         env->stack.Push(Value::NewScalar(Number::Zero()));
         return;
      case Value::Type::Scalar:
         env->stack.Push(Value::NewScalar(Number::FromInt(
            static_cast<int>(env->stack.Pop()->AsString().size()))));
         return;
      case Value::Type::List:
         env->stack.Push(Value::NewScalar(Number::FromInt(
            static_cast<int>(env->stack.Pop()->list().size()))));
         return;
      case Value::Type::Marker:
         return;
   }
   UNREACHABLE();
}

// Duplicate top of stack.
static void StackDup(Env *env)
{
   env->stack.Push(env->stack.Get(0));
}

// Drop top of stack.
static void StackPop(Env *env)
{
   env->stack.Pop();
}

// Copy multiple elements from top of stack.
static void StackCopy(Env *env)
{
   if( env->stack.Type(0) != Value::Type::Scalar )
      return;
   RefValue count = env->stack.Pop();

   // Do nothing if count is not greater than zero.
   //
   // The "<= 0" bit also takes care of the case where count is NaN, since
   // NaN compared with anything returns zero.
   if( count->AsNumber().Compare(0) <= 0 )
      return;

   // Duplicate entries from bottom to top.
   const int copy_size = count->AsNumber().Compare(env->stack.Size()) >= 0
      ? env->stack.Size()
      : count->AsNumber().ToInt();
   int fetch_offset = env->stack.Size() - copy_size;
   assert(fetch_offset >= 0);
   for(int i = 0; i < copy_size; i++, fetch_offset++)
      env->stack.Push((*(env->stack.mutable_stack()))[fetch_offset]);
}

// Drop multiple elements from top of stack.
static void StackDrop(Env *env)
{
   if( env->stack.Type(0) != Value::Type::Scalar )
      return;
   RefValue count = env->stack.Pop();

   // Do nothing if count is not greater than zero.
   //
   // The "<= 0" bit also takes care of the case where count is NaN, since
   // NaN compared with anything returns zero.
   if( count->AsNumber().Compare(0) <= 0 )
      return;

   // Drop the whole stack if count is larger than stack size.
   if( count->AsNumber().Compare(env->stack.Size()) >= 0 )
   {
      env->stack.mutable_stack()->clear();
      return;
   }

   // Resize to drop.
   const int drop_size = count->AsNumber().ToInt();
   env->stack.mutable_stack()->resize(env->stack.Size() - drop_size);
}

// Swap the top two values.
//
// By the way, PostScript has an "exch" operator that does the exact
// same thing, but I didn't want this function to be called "StackExch".
static void StackSwap(Env *env)
{
   if( env->stack.Size() < 2 )
      return;
   env->stack.mutable_stack()->back().swap(
      (*(env->stack.mutable_stack()))[env->stack.Size() - 2]);
}

// Copy value relative to top of stack minus one.
static void StackGet(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   const int index = env->stack.Pop()->AsNumber().ToInt();
   env->stack.Push(env->stack.Get(index));
}

// Replace value relative to top of stack minus two.
static void StackSet(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   const int index = env->stack.Pop()->AsNumber().ToInt();
   RefValue value = env->stack.Pop();

   if( index < 0 || index >= env->stack.Size() )
      return;
   (*(env->stack.mutable_stack()))[env->stack.Size() - index - 1].swap(value);
}

// Copy value relative to marker.
static void StackPeek(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   const int offset = env->stack.Pop()->AsNumber().ToInt();

   int marker_index = 0;
   while( env->stack.Type(marker_index) != Value::Type::Marker )
      marker_index++;
   env->stack.Push(env->stack.Get(marker_index + offset));
}

// Replace value relative to marker.
static void StackPoke(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   const int offset = env->stack.Pop()->AsNumber().ToInt();
   RefValue value = env->stack.Pop();

   int marker_index = 0;
   while( env->stack.Type(marker_index) != Value::Type::Marker )
      marker_index++;

   const int index = marker_index + offset;
   if( index < 0 || index >= env->stack.Size() )
      return;
   (*(env->stack.mutable_stack()))[env->stack.Size() - index - 1].swap(value);
}

// Get size of stack up to marker.
static void StackSize(Env *env)
{
   int size = 0;

   while( env->stack.Type(size) != Value::Type::Marker )
      size++;
   env->stack.Push(Value::NewScalar(Number::FromInt(size)));
}

// Get full stack size.
static void StackFullSize(Env *env)
{
   env->stack.Push(Value::NewScalar(Number::FromInt(env->stack.Size())));
}

// Rotate the stack.
static void StackRoll(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }

   RefValue offset = env->stack.Pop();
   RefValue count = env->stack.Pop();

   // Do nothing if offset is zero, NaN, or greater than stack size.
   //
   // Because NaN and infinities will convert to Number::kConversionError,
   // and that is the lowest negative number, we will catch those with
   // the "<= -size" comparison below.
   const int i_offset = offset->AsNumber().ToInt();
   if( i_offset == 0 ||
       i_offset >= env->stack.Size() ||
       i_offset <= -(env->stack.Size()) )
   {
      return;
   }

   // Do nothing if count is zero, negative, or NaN.
   int i_count = count->AsNumber().ToInt();

   // Clamp count to size of stack.
   if( i_count > env->stack.Size() ||
       count->AsNumber().type() == Number::Type::PositiveInfinity )
   {
      i_count = env->stack.Size();
   }

   // Do nothing if count is zero, negative, or NaN.
   if( i_count <= 0 )
      return;

   RefValueList::iterator start =
      env->stack.mutable_stack()->begin() + (env->stack.Size() - i_count);
   RefValueList::iterator end = env->stack.mutable_stack()->end();
   RefValueList::iterator middle = i_offset > 0 ? start + (i_count - i_offset)
                                                : start - i_offset;
   assert(middle != end);
   std::rotate(start, middle, end);
}

// Apply string comparison function.
struct StrLessThan
{
   static bool Cmp(const std::string &a, const std::string &b)
   {
      return a < b;
   }
};
struct StrLessThanOrEqualTo
{
   static bool Cmp(const std::string &a, const std::string &b)
   {
      return a <= b;
   }
};
struct StrGreaterThan
{
   static bool Cmp(const std::string &a, const std::string &b)
   {
      return a > b;
   }
};
struct StrGreaterThanOrEqualTo
{
   static bool Cmp(const std::string &a, const std::string &b)
   {
      return a >= b;
   }
};
struct StrEqualTo
{
   static bool Cmp(const std::string &a, const std::string &b)
   {
      return a == b;
   }
};
struct StrNotEqualTo
{
   static bool Cmp(const std::string &a, const std::string &b)
   {
      return a != b;
   }
};

template<class Op>
static void StringCompare(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }
   RefValue b = env->stack.Pop();
   RefValue a = env->stack.Pop();
   env->stack.Push(Value::NewScalar(
      Op::Cmp(a->AsString(), b->AsString()) ? Number::One()
                                            : Number::Zero()));
}

// Apply binary numeric function.
static void NumericOperator(Env *env,
                            Number* (*func)(const Number&, const Number&))
{
   // Check that there are enough operands above the marker.
   // If not, leave the stack untouched.
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }

   // Having confirmed that we got enough operands, we will pop both
   // operands off the stack and naively apply the function.
   //
   // If the operands were not scalar types, the function will fail and push
   // NaN on the stack.  We can do more clever things based on type, but
   // this greatly complicates the language.
   //
   // - It costs a lot more code to handle the different type combinations.
   //   This isn't actually the worst part, I already implemented it all,
   //   but rolled it back because I didn't like the next two points.
   //
   // - It makes the language documentation more baroque because we
   //   have to explain how each function interacts with multiple type
   //   combinations, especially considering how lists can nest.
   //
   // - It's not obvious that there is a "best" operation that works for
   //   some particular type combination.  A fold operation might make more
   //   sense for applying addition to a list, a pairwise comparison might
   //   make more sense for applying comparison functions, etc.  We would
   //   end up implementing something that's useless half of the time, and
   //   we would be better off creating new functions for each of the list
   //   processing functions.
   RefValue b = env->stack.Pop();
   RefValue a = env->stack.Pop();
   env->stack.Push(Value::NewScalar(func(a->AsNumber(), b->AsNumber())));
}

// Apply unary function.
static void NumberToString(Env *env, std::string (*func)(const Number&))
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   env->stack.Push(Value::NewScalar(func(env->stack.Pop()->AsNumber())));
}
static void StringToNumber(Env *env, Number* (*func)(const std::string&))
{
   if( env->stack.Type(0) == Value::Type::Marker )
      return;
   env->stack.Push(Value::NewScalar(func(env->stack.Pop()->AsString())));
}

// Reduce precision, prioritizing speed.
static void NumberFastLimitPrecision(Env *env)
{
   switch( env->stack.Type(0) )
   {
      case Value::Type::Scalar:
         if( Number::FitsDouble(env->stack.Get(0)->AsNumber()) )
            return;
         env->stack.Push(Value::NewScalar(
            Number::FastReducePrecision(env->stack.Pop()->AsNumber())));
         return;

      case Value::Type::Empty:
      case Value::Type::Marker:
      case Value::Type::List:
         return;
   }
   UNREACHABLE();
}

// Reduce precision, prioritizing accuracy.
static void NumberLimitPrecision(Env *env)
{
   if( env->stack.Type(0) == Value::Type::Marker ||
       env->stack.Type(1) == Value::Type::Marker )
   {
      return;
   }
   RefValue b = env->stack.Pop();
   if( b->type() != Value::Type::Scalar )
      return;
   const int bits = b->AsNumber().ToInt();
   if( bits <= 1 )
      return;

   switch( env->stack.Type(0) )
   {
      case Value::Type::Scalar:
         if( Number::FitsGeneric(env->stack.Get(0)->AsNumber(), bits) )
            return;
         env->stack.Push(Value::NewScalar(
            Number::ReducePrecision(env->stack.Pop()->AsNumber(), bits)));
         return;

      case Value::Type::Empty:
      case Value::Type::Marker:
      case Value::Type::List:
         return;
   }
   UNREACHABLE();
}

}  // namespace


// Check if a scalar name recursively translates to the apply function.
bool Env::IsApply(const std::string &name)
{
   ValueDictionary::ValueOrLoop v = dictionary.RecursiveLookup(name);
   if( std::holds_alternative<ValueDictionary::LookupLoop>(v) )
      return false;
   RefValue a = std::get<RefValue>(v);
   return a->type() == Value::Type::Scalar &&
          LookupBuiltin(a->AsString()) == Builtin::Apply;
}

// Run a builtin function.
void RunBuiltin(Env *env, const Builtin func)
{
   switch( func )
   {
      case Builtin::NoOp:
         return;
      case Builtin::Apply:
         Apply(env);
         return;
      case Builtin::InputByte:
         InputByte(env);
         return;
      case Builtin::InputLine:
         InputLine(env);
         return;
      case Builtin::Output:
         Output(env);
         return;
      case Builtin::IfElse:
         IfElse(env);
         return;
      case Builtin::IfElseApply:
         IfElseApply(env);
         return;
      case Builtin::TypeCheckScalar:
         TypeCheckScalar(env);
         return;
      case Builtin::TypeCheckList:
         TypeCheck(env, Value::Type::List);
         return;
      case Builtin::TypeCheckMarker:
         TypeCheck(env, Value::Type::Marker);
         return;
      case Builtin::DebugSourceLocation:
         DebugSourceLocation(env);
         return;
      case Builtin::DebugStepCounter:
         DebugStepCounter(env);
         return;
      case Builtin::Marker:
         env->stack.Push(Value::NewMarker());
         return;
      case Builtin::ListPack:
         ListPack(env);
         return;
      case Builtin::ListUnpack:
         ListUnpack(env);
         return;
      case Builtin::DictionaryGet:
         DictionaryGet(env);
         return;
      case Builtin::DictionarySet:
         DictionarySet(env);
         return;
      case Builtin::SeqHead:
         SeqHead(env);
         return;
      case Builtin::SeqTail:
         SeqTail(env);
         return;
      case Builtin::SeqSub:
         SeqSub(env);
         return;
      case Builtin::SeqChop:
         SeqChop(env);
         return;
      case Builtin::SeqReverse:
         SeqReverse(env);
         return;
      case Builtin::SeqAppend:
         SeqAppend(env);
         return;
      case Builtin::SeqElement:
         SeqElement(env);
         return;
      case Builtin::SeqSize:
         SeqSize(env);
         return;
      case Builtin::StackDup:
         StackDup(env);
         return;
      case Builtin::StackPop:
         StackPop(env);
         return;
      case Builtin::StackCopy:
         StackCopy(env);
         return;
      case Builtin::StackDrop:
         StackDrop(env);
         return;
      case Builtin::StackSwap:
         StackSwap(env);
         return;
      case Builtin::StackGet:
         StackGet(env);
         return;
      case Builtin::StackSet:
         StackSet(env);
         return;
      case Builtin::StackPeek:
         StackPeek(env);
         return;
      case Builtin::StackPoke:
         StackPoke(env);
         return;
      case Builtin::StackSize:
         StackSize(env);
         return;
      case Builtin::StackFullSize:
         StackFullSize(env);
         return;
      case Builtin::StackRoll:
         StackRoll(env);
         return;
      case Builtin::StringLessThan:
         StringCompare<StrLessThan>(env);
         return;
      case Builtin::StringLessThanOrEqualTo:
         StringCompare<StrLessThanOrEqualTo>(env);
         return;
      case Builtin::StringGreaterThan:
         StringCompare<StrGreaterThan>(env);
         return;
      case Builtin::StringGreaterThanOrEqualTo:
         StringCompare<StrGreaterThanOrEqualTo>(env);
         return;
      case Builtin::StringEqualTo:
         StringCompare<StrEqualTo>(env);
         return;
      case Builtin::StringNotEqualTo:
         StringCompare<StrNotEqualTo>(env);
         return;
      case Builtin::NumberAdd:
         NumericOperator(env, Number::Add);
         return;
      case Builtin::NumberSub:
         NumericOperator(env, Number::Sub);
         return;
      case Builtin::NumberMul:
         NumericOperator(env, Number::Mul);
         return;
      case Builtin::NumberDiv:
         NumericOperator(env, Number::Div);
         return;
      case Builtin::NumberIDiv:
         NumericOperator(env, Number::IDiv);
         return;
      case Builtin::NumberMod:
         NumericOperator(env, Number::Mod);
         return;
      case Builtin::NumberBitwiseLeftShift:
         NumericOperator(env, Number::BitwiseLeftShift);
         return;
      case Builtin::NumberBitwiseRightShift:
         NumericOperator(env, Number::BitwiseRightShift);
         return;
      case Builtin::NumberBitwiseAnd:
         NumericOperator(env, Number::BitwiseAnd);
         return;
      case Builtin::NumberBitwiseOr:
         NumericOperator(env, Number::BitwiseOr);
         return;
      case Builtin::NumberBitwiseXor:
         NumericOperator(env, Number::BitwiseXor);
         return;
      case Builtin::NumberLessThan:
         NumericOperator(env, Number::LessThan);
         return;
      case Builtin::NumberLessThanOrEqualTo:
         NumericOperator(env, Number::LessThanOrEqualTo);
         return;
      case Builtin::NumberGreaterThan:
         NumericOperator(env, Number::GreaterThan);
         return;
      case Builtin::NumberGreaterThanOrEqualTo:
         NumericOperator(env, Number::GreaterThanOrEqualTo);
         return;
      case Builtin::NumberEqualTo:
         NumericOperator(env, Number::EqualTo);
         return;
      case Builtin::NumberNotEqualTo:
         NumericOperator(env, Number::NotEqualTo);
         return;
      case Builtin::NumberToBigEndianBytes:
         NumberToString(env, Number::ToBigEndianBytes);
         return;
      case Builtin::NumberToLittleEndianBytes:
         NumberToString(env, Number::ToLittleEndianBytes);
         return;
      case Builtin::NumberFromBigEndianBytes:
         StringToNumber(env, Number::FromBigEndianBytes);
         return;
      case Builtin::NumberFromLittleEndianBytes:
         StringToNumber(env, Number::FromLittleEndianBytes);
         return;
      case Builtin::NumberFastLimitPrecision:
         NumberFastLimitPrecision(env);
         return;
      case Builtin::NumberLimitPrecision:
         NumberLimitPrecision(env);
         return;

      case Builtin::BuiltinCount:
         UNREACHABLE();
   }
   UNREACHABLE();
}

// Run a single step.
void Step(Env *env)
{
   assert(!env->instructions.empty());

   // Increment step counter.  This might overflow, but chances are the user
   // will run out of patience long before then and kill the running program.
   env->steps++;

   Instruction &i = env->instructions.back();

   // Nouns are moved to stack without further processing.
   if( i.IsNoun() )
   {
      env->stack.Push(i.value);
      env->instructions.pop_back();
      return;
   }

   // Verbs that are not lists are executed directly.
   if( i.value->type() != Value::Type::List )
   {
      RefValue value = i.value;
      env->instructions.pop_back();
      ApplyStep(env, value);
      return;
   }

   // Verbs that are lists requires unpacking.
   //
   // List that has been added to the instruction stack is always nonempty,
   // hence the assert below.  This is true because we always check for list
   // being nonempty before adding them to the instruction stack, search for
   // calls to Instruction::Verb following a test for "list().empty()" to
   // see where this is done.
   //
   // Alternatively, we can remove those empty checks in the few places
   // above and only do the check here, but testing shows that we get
   // slightly better performance by doing the check earlier.  Honestly, the
   // "slightly" better performance might just as well be due to noise
   // considering that adding empty lists is not common.
   assert(!(i.value->list().empty()));
   RefValue value = (*(i.value->mutable_list()))[i.index++];
   if( i.index >= static_cast<int>(i.value->list().size()) )
      env->instructions.pop_back();

   // After unpacking, non-scalar values are pushed to the stack.
   if( value->type() != Value::Type::Scalar )
   {
      env->stack.Push(value);
      return;
   }

   // Scalar values that recursively resolves to apply function are
   // changed into verbs.
   if( env->IsApply(value->AsString()) )
   {
      RunBuiltin(env, Builtin::Apply);
      return;
   }

   // Values that resolve to infinite loops and values that don't resolve
   // to apply function are pushed to the stack.
   env->stack.Push(value);
}

// Show function arguments or results.
static void DebugStackValues(Env *env, int count)
{
   for(int i = 0; i < count; i++)
   {
      if( i > 0 )
         *(env->output) << ", ";
      *(env->output) << "stack[" << env->stack.Size() - count + i << "]=[";
      RefValue a = env->stack.Get(count - i - 1);
      DebugValue(*(env->output), a);
      *(env->output) << ']';
   }
}

// Show value that would be pushed to the stack.
static void PreviewNoun(Env *env, RefValue &noun)
{
   *(env->output) << env->steps << "  "
                  << noun->line() << ':' << noun->column() << ":[";
   DebugValue(*(env->output), noun);
   *(env->output) << "]\n";
}

// Show instruction that would be executed.
static void PreviewVerb(Env *env, RefValue &verb)
{
   *(env->output) << env->steps << "* "
                  << verb->line() << ':' << verb->column() << ":[";
   DebugValue(*(env->output), verb);
   *(env->output) << ']';

   int output_count = 0;
   switch( verb->type() )
   {
      case Value::Type::Empty:
      case Value::Type::Scalar:
         {
            // Recursively resolve the instruction to something executable.
            ValueDictionary::ValueOrLoop x =
               env->dictionary.RecursiveLookup(verb->AsString());
            if( std::holds_alternative<ValueDictionary::LookupLoop>(x) )
               break;

            RefValue value = std::get<RefValue>(x);
            switch( value->type() )
            {
               case Value::Type::Empty:
               case Value::Type::Scalar:
                  if( const Builtin func =
                         env->LookupBuiltin(value->AsString());
                      func != Builtin::BuiltinCount )
                  {
                     // Instruction resolves to a builtin.
                     *(env->output) << "->" << LookupBuiltinDescription(func);
                     if( const int arity = LookupBuiltinArity(func); arity > 0 )
                     {
                        *(env->output) << ", ";
                        DebugStackValues(env, arity);
                     }

                     output_count = LookupBuiltinOutputCount(func);
                     env->last_function = func;
                  }
                  else
                  {
                     // Instruction resolves to something that's not a
                     // builtin.  If the resolved value looks different from
                     // the original key, we will output what it resolved to.
                     if( verb->AsString() != value->AsString() )
                     {
                        *(env->output) << "->[";
                        DebugValue(*(env->output), value);
                        *(env->output) << ']';
                     }
                  }
                  break;

               case Value::Type::List:
               case Value::Type::Marker:
                  // Instruction was a scalar, and resolves something that's
                  // not a scalar.  We will output the resolution.
                  *(env->output) << "->[";
                  DebugValue(*(env->output), value);
                  *(env->output) << ']';
                  break;
            }
         }
         break;

      case Value::Type::List:
      case Value::Type::Marker:
         break;
   }

   // Append newline if no output is expected.
   //
   // If output is expected, we will skip the newline here such that output
   // from ReviewStep will be placed on the same line.
   if( output_count == 0 )
      *(env->output) << '\n';
}

// Output information about the next step that is about to be executed.
void PreviewStep(Env *env)
{
   assert(!env->instructions.empty());
   env->last_function = Builtin::NoOp;
   Instruction &i = env->instructions.back();
   if( i.IsNoun() )
   {
      PreviewNoun(env, i.value);
   }
   else
   {
      if( i.value->type() != Value::Type::List )
      {
         PreviewVerb(env, i.value);
      }
      else
      {
         assert(!(i.value->list().empty()));
         assert(i.index < static_cast<int>(i.value->list().size()));
         RefValue value = (*(i.value->mutable_list()))[i.index];
         if( value->type() == Value::Type::Scalar &&
             env->IsApply(value->AsString()) )
         {
            PreviewVerb(env, value);
         }
         else
         {
            PreviewNoun(env, value);
         }
      }
   }
}

// Show value that was placed on the stack.
void ReviewStep(Env *env)
{
   const int output_count = LookupBuiltinOutputCount(env->last_function);
   if( output_count == 0 )
      return;

   *(env->output) << " -> ";
   DebugStackValues(env, output_count);
   *(env->output) << '\n';
}

// Output a single value.
void DebugValue(std::ostream &output, RefValue &value)
{
   switch( value->type() )
   {
      case Value::Type::Empty:
         return;

      case Value::Type::Scalar:
         for(char c : value->AsString())
         {
            // Convert newlines to "\n".  We do this for newlines to
            // make the trace output easier to parse.  Since none of
            // the other characters break the line-based nature of
            // trace output, we don't escape any other character.
            if( c == '\n' )
               output << "\\n";
            else
               output << c;
         }
         return;

      case Value::Type::List:
         output << '{';
         {
            bool first = true;
            for(RefValue &element : *(value->mutable_list()))
            {
               if( first )
                  first = false;
               else
                  output << ',';
               DebugValue(output, element);
            }
         }
         output << '}';
         return;

      case Value::Type::Marker:
         output << "(marker)";
         return;
   }
   UNREACHABLE();
}

}  // namespace stutter

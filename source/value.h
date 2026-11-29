// Containers for maintaining values.
//
// Implicit assumptions that we never bothered to check:
// - Length of strings will fit within a number representable as an "int".
// - Number of list elements will fit within a number representable as an "int".
//
// Places where these assumptions are exercised can be found by searching
// for "static_cast<int>", since it's usually a cast from size_t to int.

#ifndef VALUE_H_
#define VALUE_H_

#include<assert.h>
#include<memory>
#include<string>
#include<unordered_map>
#include<variant>
#include<vector>

#include"number.h"

namespace stutter {

// Reference counted value.
class Value;
using RefValue = std::shared_ptr<Value>;

// List of reference counted values.
using RefValueList = std::vector<RefValue>;

class Value
{
public:
   // Type of data stored within this value.  Type conversion happens
   // automatically based on context, see comments near text_.
   enum class Type
   {
      Empty,   // An empty string.
      Scalar,  // A nonempty string or number.
      List,    // An ordered list of values.
      Marker,  // A special sentinel value.
   };

   // Create new reference counted value.
   static RefValue NewScalar(const std::string &v)
   {
      return v.empty() ? NewEmpty() : std::shared_ptr<Value>(new Value(v));
   }
   static RefValue NewScalar(Number *n)  // Takes ownership of "n".
   {
      return std::shared_ptr<Value>(new Value(n));
   }
   static RefValue NewList()
   {
      return std::shared_ptr<Value>(new Value(Type::List));
   }
   static RefValue NewMarker();
   static RefValue NewEmpty();

   // Update global count.
   ~Value()
   {
      live_value_count_--;
   }

   // Get string representation.
   // - Scalar types are converted to string first.
   // - String representation of lists is the concatenation of all
   //   contained values' string representations.
   // - Marker is serialized as empty string.
   const std::string &AsString();

   // Convert value for use in numeric context.
   // - Number is initialized from string first.
   // - List and Marker types are converted to NaN.
   const Number &AsNumber();

   // Update source position information.
   //
   // This is only called inside runner.cc, where we populate the value
   // location using location from the parser.  We are intentionally not
   // setting source location for computed values, as promised in builtins.h.
   //
   // In theory, we could propagate the source location of some operands to
   // the computed results, which is slightly useful in knowing where some
   // values came from.  But this comes with extra runtime cost of reading
   // and modifying source location fields on every operation, plus the
   // maintenance cost of adding and testing code to propagate source
   // location through every path.  The maintenance cost argument was
   // sufficient to discourage me from implementing this propagation
   // feature, especially considering how origin of each value is usually
   // obvious from recent instructions.
   void SetSourceLocation(int line, int column)
   {
      line_number_ = line;
      column_number_ = column;
   }

   // Get number of live values.
   static int GetLiveValueCount() { return live_value_count_; }

   // Reset string representation.
   //
   // This is used to reset the text representation of a list when it's
   // modified-in-place.  Note that this function is not recursive, so
   // string representations of the contained elements are not reset.
   // This is fine because the only in-place modifications allowed are
   // appending or truncating a list, and string representations of
   // contained elements would remain valid.
   void ClearText() { text_.clear(); }

   // Accessors.
   inline Type type() const { return type_; }
   inline const RefValueList &list() const { return list_; }
   inline RefValueList *mutable_list() { return &list_; }
   inline int line() const { return line_number_; }
   inline int column() const { return column_number_; }

private:
   // Constructors.
   explicit Value(const std::string &v) : type_(Type::Scalar), text_(v)
   {
      assert(!v.empty());
      live_value_count_++;
   }
   explicit Value(Number *n) : type_(Type::Scalar), number_(n)
   {
      live_value_count_++;
   }
   explicit Value(Type type) : type_(type)
   {
      live_value_count_++;
   }

   // Disallow copies.
   Value(const Value&) = delete;
   Value& operator=(const Value&) = delete;

   // Value type.
   const Type type_;

   // Text and numerical values, used when type_ is Scalar.
   //
   // Type conversion happens automatically based on context.  To avoid
   // repeated type conversions, we use empty text_ or NULL number_ to
   // indicate that the particular field is stale.  The stale fields are
   // populated on first use and left unchanged after that.  We would still
   // get repeated conversions when trying to use an empty list in a string
   // context, but that conversion is relatively cheap.
   //
   // Note that just the text_ and number_ fields would not be sufficient to
   // encode empty strings, since the first use in numeric context would
   // populate number_, and next use in string context would cause text_ to
   // be set to "NaN".  This is why we have a separate Empty type to
   // represent strings that are intentionally empty.
   //
   // Empty type is considered an internal implementation detail, and is
   // not visible to user code.  Empty is given the same treatment as
   // Scalar in most places.
   std::string text_;
   std::unique_ptr<Number> number_;

   // List of values, used when type_ is List.
   RefValueList list_;

   // Source position.
   int line_number_ = 0;
   int column_number_ = 0;

   // Global value instantiation count.
   //
   // This is used by the runner to protect against excessive memory use,
   // see comments in runner.h near max_values.
   static int live_value_count_;
};

class ValueStack
{
public:
   ValueStack() = default;

   // Get stack size.
   int Size() const { return static_cast<int>(stack_.size()); }

   // Check if stack is empty.
   bool Empty() const { return stack_.empty(); }

   // Access stack element, indexed from end of stack.
   RefValue Get(int index)
   {
      return index < 0 || index >= static_cast<int>(stack_.size())
         ? Value::NewMarker()
         : stack_[stack_.size() - index - 1];
   }

   // Get type of element, indexed from end of stack.
   Value::Type Type(int index) const
   {
      return index < 0 || index >= static_cast<int>(stack_.size())
         ? Value::Type::Marker
         : stack_[stack_.size() - index - 1]->type();
   }

   // Append value to stack.
   void Push(RefValue value) { stack_.push_back(value); }

   // Pop value from stack.
   RefValue Pop()
   {
      if( stack_.empty() )
         return Value::NewMarker();
      RefValue r = stack_.back();
      stack_.pop_back();
      return r;
   }

   // Mutator.
   RefValueList *mutable_stack() { return &stack_; }

private:
   // Disallow copies.
   ValueStack(const ValueStack&) = delete;
   ValueStack& operator=(const ValueStack&) = delete;

   RefValueList stack_;
};

class ValueDictionary
{
public:
   using Map = std::unordered_map<std::string, RefValue>;

   struct LookupLoop {};
   using ValueOrLoop = std::variant<RefValue, LookupLoop>;

   ValueDictionary() = default;

   // Add (key, value) pair to dictionary, or overwrite existing
   // definition with new value.
   //
   // Key can be any arbitrary sequence of bytes, including empty string.
   //
   // Since the default behavior for Lookup with undefined keys is to
   // return the key itself, attempting to add (key,key) to the
   // dictionary will cause the key to be removed instead.
   void Add(const std::string &key, RefValue value);

   // Lookup a value in the dictionary.
   RefValue Lookup(const std::string &key)
   {
      Map::iterator f = dictionary_.find(key);
      return f != dictionary_.end() ? f->second : Value::NewScalar(key);
   }

   // Recursively resolve a key to a value.
   // - If no value exists for the query key, the key is returned
   //   (same behavior as Lookup).
   // - If there exists a non-scalar value in the dictionary for the
   //   lookup key, that value is returned.
   // - If there exists a scalar value, that value becomes the new key,
   //   and lookup process repeats.
   // - If a loop is detected in the lookup process, LookupLoop is returned.
   ValueOrLoop RecursiveLookup(const std::string &key);

   // Accessors.
   inline const Map &dictionary() const { return dictionary_; }

private:
   // Disallow copies.
   ValueDictionary(const ValueDictionary&) = delete;
   ValueDictionary& operator=(const ValueDictionary&) = delete;

   Map dictionary_;
};

}  // namespace stutter

#endif

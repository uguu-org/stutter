#include"value.h"

#include<assert.h>
#include<string_view>
#include<unordered_set>

#include"common.h"

namespace stutter {

// Global value instantiation count.
int Value::live_value_count_ = 0;

// All markers are identical, so instead of creating new markers every
// time, we will just increment the reference count on a singleton.
// This saves us 56 bytes of memory per marker, and a few cycles in
// avoiding extra memory allocation.
RefValue Value::NewMarker()
{
   static RefValue marker_singleton(new Value(Value::Type::Marker));
   return marker_singleton;
}

// All empty strings are also identical, just like markers.
RefValue Value::NewEmpty()
{
   static RefValue empty_singleton(new Value(Value::Type::Empty));
   return empty_singleton;
}

// Convert value to string.
const std::string &Value::AsString()
{
   switch( type_ )
   {
      case Type::Scalar:
         if( text_.empty() && number_ != nullptr )
            text_ = number_->ToString();
         return text_;

      case Type::List:
         if( text_.empty() )
         {
            for(const auto &v : list_)
               text_.append(v->AsString());
         }
         return text_;

      case Type::Empty:
      case Type::Marker:
         assert(text_.empty());
         return text_;
   }
   UNREACHABLE();
}

// Convert value to number.
const Number &Value::AsNumber()
{
   switch( type_ )
   {
      case Type::Scalar:
         if( number_ == nullptr )
            number_.reset(new Number(text_));
         return *number_;

      case Type::Empty:
      case Type::List:
      case Type::Marker:
         if( number_ == nullptr )
            number_.reset(new Number(Number::Type::NotANumber));
         return *number_;
   }
   UNREACHABLE();
}

// Add (key, value) pair to dictionary.
void ValueDictionary::Add(const std::string &key, RefValue value)
{
   switch( value->type() )
   {
      case Value::Type::Empty:
         if( key.empty() )
            dictionary_.erase(key);
         else
            dictionary_[key] = value;
         return;

      case Value::Type::Scalar:
         if( key == value->AsString() )
            dictionary_.erase(key);
         else
            dictionary_[key] = value;
         return;

      case Value::Type::List:
      case Value::Type::Marker:
         dictionary_[key] = value;
         return;
   }
   UNREACHABLE();
}

// Recursively resolve a key to a value.
ValueDictionary::ValueOrLoop ValueDictionary::RecursiveLookup(
   const std::string &key)
{
   std::unordered_set<std::string_view> unique_keys;

   const std::string *cursor = &key;
   while( unique_keys.insert(*cursor).second )
   {
      Map::iterator f = dictionary_.find(*cursor);
      if( f == dictionary_.end() )
         return Value::NewScalar(*cursor);
      if( f->second->type() != Value::Type::Scalar )
         return f->second;
      cursor = &(f->second->AsString());
   }

   // Detected loop.
   return LookupLoop();
}

}  // namespace stutter

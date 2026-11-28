#ifndef EVAL_H_
#define EVAL_H_

#include<iostream>
#include<sstream>
#include<utility>
#include<vector>

#include"builtins.h"
#include"value.h"

namespace stutter {

// A single item on the instruction stack.
struct Instruction
{
   // Create instructions.
   static Instruction Noun(RefValue v) { return Instruction{v, -1}; }
   static Instruction Verb(RefValue v) { return Instruction{v, 0}; }

   // Syntactic sugar.
   inline bool IsNoun() const { return index < 0; }

   // Instruction token.
   RefValue value;

   // If negative, the instruction is a noun.
   //
   // If zero or positive, the instruction is a verb.  Furthermore, if
   // "value" is a list type, this is index into that list.
   //
   // When a nonempty list is applied, the list value is pushed onto the
   // instruction stack, and this index is set to zero.  Subsequent steps
   // causes this index to be incremented until all list elements have been
   // processed, and the list value is popped off of the instruction stack.
   //
   // What we used to do before is to expand all the list elements and push
   // them one by one on to the instruction stack and then remove the
   // elements one by one.  Current scheme with the index does roughly the
   // same thing, but without the extra cost of expanding list elements.
   // This leads to a speedup of about 5% on Mandelbrot set.
   //
   // There is one observable difference in that the old behavior translates
   // all verbs ahead of time, while the new behavior translates verbs just
   // in time.  A function can detect if the translation is eager or lazy by
   // redefining the apply function inside the list.
   int index;
};

// Evaluation environment.
struct Env
{
   // Initialize environment from two opened streams (usually cin and cout).
   Env(std::istream *i, std::ostream *o) : input(i), output(o) {}
   Env() = delete;
   Env(const Env&) = delete;
   Env& operator=(const Env&) = delete;

   // Instruction stack, executed from back to front.
   //
   // Stored procedures are expanded to instruction stack before they
   // are executed.  If instruction stack is empty, it's filled with
   // entries from input source.  A different way to think about
   // instruction stack is that we are always executing from a queue
   // of tokens that is parsed from the source code, and procedure
   // expansion works by pushing to the front of that queue.
   //
   // Note that storage of instructions awaiting execution is separate
   // from general data storage, since the alternative of having both
   // instructions and data share the same stack would be vastly
   // inconvenient.  This is true in most programming languages, but
   // it's worth mentioning here since most other programming
   // languages do not model instructions as a writable stream.
   std::vector<Instruction> instructions;

   // Value states.
   ValueStack stack;
   ValueDictionary dictionary;

   // Mapping from token to builtin function.
   //
   // Internal evaluation is done with the builtin enumerator names,
   // and this map is used to translate token strings into those
   // enumerators.  It's done this way so that we have some
   // flexibility in the user-facing function names.  See builtins.cc.
   BuiltinMap builtins;

   // Input and output streams.
   std::istream *input;
   std::ostream *output;

   // Step counter, used for detecting runaway programs.
   int steps = 0;

   // Last completed builtin.  This is populated by PreviewStep when tracing
   // is enabled.
   Builtin last_function = Builtin::NoOp;

   // Check if a scalar name recursively translates to the apply function.
   bool IsApply(const std::string &name);

   // Syntactic sugar.
   Builtin LookupBuiltin(std::string_view key) const
   {
      const BuiltinMap::const_iterator f = builtins.find(key);
      return f != builtins.end() ? f->second : Builtin::BuiltinCount;
   }
};

// Run a builtin function.
void RunBuiltin(Env *env, const Builtin func);

// Run a single step.
void Step(Env *env);

// Output information about the next step that is about to be executed.
void PreviewStep(Env *env);

// Output information about the last step that was executed.
void ReviewStep(Env *env);

// Output a single value.  This differs from outputting value->AsString()
// in that list elements will be comma separated, and markers will be
// printed with nonempty string.
void DebugValue(std::ostream &output, RefValue &value);

}  // namespace stutter

#endif  // EVAL_H_

#include"eval.h"

#include<assert.h>
#include<stdio.h>
#include<algorithm>
#include<functional>
#include<string>
#include<string_view>
#include<vector>

#include"common.h"

#ifdef NDEBUG
#error Test must be compiled with assertions enabled.
#endif

namespace stutter {
namespace {

// String used to identify markers in test data.
static constexpr std::string_view kMarker = "marker";

// Optional steps to run before and after TestBuiltin.
struct TestOptions
{
   TestOptions &pre_test(std::function<void(Env*)> f)
   {
      pre_test_action = f;
      return *this;
   }
   TestOptions &post_test(std::function<void(Env*)> f)
   {
      post_test_action = f;
      return *this;
   }

   std::function<void(Env*)> pre_test_action = [](Env*) {};
   std::function<void(Env*)> post_test_action = [](Env*) {};
};

// Initialize a list of values from string.
// marker -> marker
// {..., ...} -> list
// other -> scalar
static void PopulateListFromString(std::string_view input, RefValueList *output)
{
   std::vector<RefValueList*> update_stack(1, output);
   for(size_t i = 0; i < input.size(); i++)
   {
      assert(!update_stack.empty());
      RefValueList *current_list = update_stack.back();
      switch( input[i] )
      {
         case '{':
            current_list->push_back(Value::NewList());
            update_stack.push_back(current_list->back()->mutable_list());
            break;

         case '}':
            update_stack.pop_back();
            if( i < input.size() && input[i + 1] == ',' )
               i++;
            break;

         case ',':
            current_list->push_back(Value::NewEmpty());
            break;

         case 'm':
            if( input.size() - i >= kMarker.size() &&
                input.substr(i, kMarker.size()) == kMarker )
            {
               current_list->push_back(Value::NewMarker());
               i += kMarker.size();
               break;
            }
            FALLTHROUGH();

         default:
            {
               size_t j = i + 1;
               while( j < input.size() && input[j] != ',' && input[j] != '}' )
                  j++;
               current_list->push_back(
                  Value::NewScalar(std::string(input.substr(i, j - i))));
               i = (j < input.size() && input[j] == ',' ? j : j - 1);
            }
            break;
      }
   }
   assert(update_stack.size() == 1);

   // Trailing comma means there is an empty string at the end.
   if( !input.empty() && input.back() == ',' )
      output->push_back(Value::NewEmpty());
}

// Populate value stack from a string.
static void PopulateStackFromString(std::string_view input, ValueStack *output)
{
   PopulateListFromString(input, output->mutable_stack());
}

// Convert a list of values to string.
static void PopulateStringFromList(RefValueList *input, std::string *output)
{
   bool first_element = true;
   for(RefValue v : *input)
   {
      if( first_element )
      {
         first_element = false;
      }
      else
      {
         output->push_back(',');
      }
      switch( v->type() )
      {
         case Value::Type::Empty:
            break;
         case Value::Type::Scalar:
            output->append(v->AsString());
            break;
         case Value::Type::List:
            output->push_back('{');
            PopulateStringFromList(v->mutable_list(), output);
            output->push_back('}');
            break;
         case Value::Type::Marker:
            output->append(kMarker);
            break;
      }
   }
}

// Convert a value stack to string.
static void PopulateStringFromStack(ValueStack *input, std::string *output)
{
   PopulateStringFromList(input->mutable_stack(), output);
}

// Convenience wrapper.
static std::string CreateStringFromStack(ValueStack *input)
{
   std::string output;
   PopulateStringFromStack(input, &output);
   return output;
}

// Check that stack contains expected content.
static bool CheckStack(Env *env,
                       std::string_view input,
                       std::string_view output)
{
   const std::string result = CreateStringFromStack(&(env->stack));
   if( result == output )
      return true;
   printf("input    = %s\n"
          "expected = %s\n"
          "actual   = %s\n",
          std::string(input).c_str(),
          std::string(output).c_str(),
          result.c_str());
   return false;
}

// Check if a value recursively translates to an apply function.
static bool IsApplyFunction(Env *env, RefValue value)
{
   return value->type() == Value::Type::Scalar &&
          env->IsApply(value->AsString());
}

// Append a single instruction step.
static std::string InstructionStepToString(RefValue value, bool verb)
{
   std::string r;

   switch( value->type() )
   {
      case Value::Type::Empty:
         break;
      case Value::Type::Scalar:
         r = value->AsString();
         break;
      case Value::Type::List:
         r.push_back('{');
         PopulateStringFromList(value->mutable_list(), &r);
         r.push_back('}');
         break;
      case Value::Type::Marker:
         r = kMarker;
         break;
   }
   if( verb )
      r.push_back('!');
   return r;
}

// Get string representation for list of instructions.
static std::string InstructionListToString(Env *env)
{
   bool first_element = true;
   std::string s;

   auto append_instruction = [&s, &first_element](std::string_view text)
   {
      if( first_element )
      {
         first_element = false;
      }
      else
      {
         s.push_back(',');
      }
      s.append(text);
   };

   for(std::vector<Instruction>::const_reverse_iterator i =
          env->instructions.rbegin();
       i != env->instructions.rend(); ++i)
   {
      if( i->IsNoun() || i->value->type() != Value::Type::List )
      {
         // For nouns and non-list types, there is no special cursor magic,
         // and each instruction corresponds to exactly one step.
         append_instruction(InstructionStepToString(i->value, !(i->IsNoun())));
      }
      else
      {
         // For list verbs, we need a secondary cursor to unpack
         // the inner elements.
         assert(!(i->value->list().empty()));
         for(int j = i->index; j < static_cast<int>(i->value->list().size());
             j++)
         {
            RefValue &value = (*(i->value->mutable_list()))[j];
            append_instruction(
               InstructionStepToString(value, IsApplyFunction(env, value)));
         }
      }
   }
   return s;
}

// Check that list of instructions matches expected string.
static bool CheckInstructions(Env *env, std::string_view expected)
{
   const std::string instructions = InstructionListToString(env);
   if( instructions == expected )
      return true;

   // If suffix of expected instructions ends in ",...",
   // try matching just the prefix.
   if( expected.size() >= 4 &&
       expected.substr(expected.size() - 4) == ",..." &&
       instructions.size() >= expected.size() - 4 )
   {
      const std::string_view instructions_prefix(
         instructions.c_str(), expected.size() - 4);
      if( instructions_prefix == expected.substr(0, expected.size() - 4) )
         return true;
   }

   printf("Expected instructions = %s\n"
          "Actual instructions   = %s\n",
          std::string(expected).c_str(),
          instructions.c_str());
   return false;
}

// Verify that test infrastructure is sane.
static void TestTest()
{
   ValueStack s;
   PopulateStackFromString("", &s);
   assert(s.Empty());
   assert(CreateStringFromStack(&s) == "");

   PopulateStackFromString("1", &s);
   assert(s.Size() == 1);
   assert(s.Type(0) == Value::Type::Scalar);
   assert(s.Get(0)->AsString() == "1");
   assert(CreateStringFromStack(&s) == "1");

   s.mutable_stack()->clear();
   PopulateStackFromString(",", &s);
   assert(s.Size() == 2);
   assert(s.Type(0) == Value::Type::Empty);
   assert(s.Type(1) == Value::Type::Empty);
   assert(s.Get(0)->AsString() == "");
   assert(s.Get(1)->AsString() == "");
   assert(CreateStringFromStack(&s) == ",");

   s.mutable_stack()->clear();
   PopulateStackFromString("1,", &s);
   assert(s.Size() == 2);
   assert(s.Type(0) == Value::Type::Empty);
   assert(s.Type(1) == Value::Type::Scalar);
   assert(s.Get(0)->AsString() == "");
   assert(s.Get(1)->AsString() == "1");
   assert(CreateStringFromStack(&s) == "1,");

   s.mutable_stack()->clear();
   PopulateStackFromString("1,2", &s);
   assert(s.Size() == 2);
   assert(s.Type(0) == Value::Type::Scalar);
   assert(s.Type(1) == Value::Type::Scalar);
   assert(s.Get(0)->AsString() == "2");
   assert(s.Get(1)->AsString() == "1");
   assert(CreateStringFromStack(&s) == "1,2");

   s.mutable_stack()->clear();
   static const char kMixedStack[] = ",22,,444,marker,6";
   PopulateStackFromString(kMixedStack, &s);
   assert(s.Size() == 6);
   assert(s.Type(0) == Value::Type::Scalar);
   assert(s.Type(1) == Value::Type::Marker);
   assert(s.Type(2) == Value::Type::Scalar);
   assert(s.Type(3) == Value::Type::Empty);
   assert(s.Type(4) == Value::Type::Scalar);
   assert(s.Type(5) == Value::Type::Empty);
   assert(s.Get(0)->AsString() == "6");
   assert(s.Get(1)->AsString() == "");
   assert(s.Get(2)->AsString() == "444");
   assert(s.Get(3)->AsString() == "");
   assert(s.Get(4)->AsString() == "22");
   assert(s.Get(5)->AsString() == "");
   assert(CreateStringFromStack(&s) == kMixedStack);

   s.mutable_stack()->clear();
   static const char kLists[] = "{1,2,,3},{4,{5,{6}}},{{{7},8},9},{},{{{10}}}";
   PopulateStackFromString(kLists, &s);
   assert(s.Size() == 5);
   assert(s.Type(0) == Value::Type::List);
   assert(s.Type(1) == Value::Type::List);
   assert(s.Type(2) == Value::Type::List);
   assert(s.Type(3) == Value::Type::List);
   assert(s.Type(4) == Value::Type::List);

   RefValueList *a, *b, *c;
   a = s.Get(0)->mutable_list();
   assert(a->size() == 1);
   assert(a->front()->type() == Value::Type::List);
   b = a->front()->mutable_list();
   assert(b->size() == 1);
   assert(b->front()->type() == Value::Type::List);
   c = b->front()->mutable_list();
   assert(c->size() == 1);
   assert(c->front()->type() == Value::Type::Scalar);
   assert(c->front()->AsString() == "10");

   a = s.Get(1)->mutable_list();
   assert(a->size() == 0);

   a = s.Get(2)->mutable_list();
   assert(a->size() == 2);
   assert(a->front()->type() == Value::Type::List);
   assert(a->back()->type() == Value::Type::Scalar);
   assert(a->back()->AsString() == "9");
   b = a->front()->mutable_list();
   assert(b->size() == 2);
   assert(b->front()->type() == Value::Type::List);
   assert(b->back()->type() == Value::Type::Scalar);
   assert(b->back()->AsString() == "8");
   c = b->front()->mutable_list();
   assert(c->size() == 1);
   assert(c->front()->type() == Value::Type::Scalar);
   assert(c->front()->AsString() == "7");

   a = s.Get(3)->mutable_list();
   assert(a->size() == 2);
   assert(a->front()->type() == Value::Type::Scalar);
   assert(a->front()->AsString() == "4");
   assert(a->back()->type() == Value::Type::List);
   b = a->back()->mutable_list();
   assert(b->size() == 2);
   assert(b->front()->type() == Value::Type::Scalar);
   assert(b->front()->AsString() == "5");
   assert(b->back()->type() == Value::Type::List);
   c = b->back()->mutable_list();
   assert(c->size() == 1);
   assert(c->front()->type() == Value::Type::Scalar);
   assert(c->front()->AsString() == "6");

   a = s.Get(4)->mutable_list();
   assert(a->size() == 4);
   assert((*a)[0]->type() == Value::Type::Scalar);
   assert((*a)[1]->type() == Value::Type::Scalar);
   assert((*a)[2]->type() == Value::Type::Empty);
   assert((*a)[3]->type() == Value::Type::Scalar);
   assert((*a)[0]->AsString() == "1");
   assert((*a)[1]->AsString() == "2");
   assert((*a)[2]->AsString() == "");
   assert((*a)[3]->AsString() == "3");

   assert(CreateStringFromStack(&s) == kLists);
}

// Create value stack from "input", run builtin "func", then compare value
// stack against "output".
static bool TestBuiltin(Builtin func,
                        std::string_view input,
                        std::string_view output,
                        TestOptions options = TestOptions())
{
   // Initialize environment with input and output redirected to strings.
   std::istringstream input_stream("");
   std::ostringstream output_stream;
   Env env(&input_stream, &output_stream);

   // Populate initial stack and run.
   PopulateStackFromString(input, &env.stack);
   options.pre_test_action(&env);
   RunBuiltin(&env, func);
   options.post_test_action(&env);

   return CheckStack(&env, input, output);
}

// Syntactic sugar.
#define TEST_OP(op, ...)   assert(TestBuiltin(Builtin::op, __VA_ARGS__))

static void TestNoOp()
{
   TEST_OP(NoOp, "", "");
   TEST_OP(NoOp, "marker", "marker");

   // Extra test to verify that NoOp isn't used internally to represent
   // verbs that don't translate to builtins.
   std::istringstream input_stream("");
   std::ostringstream output_stream;
   Env env(&input_stream, &output_stream);
   env.builtins =
   {
      {"no-op", Builtin::NoOp}
   };
   env.instructions =
   {
      /* 1 */ Instruction::Verb(Value::NewScalar("no-op")),
      /* 2 */ Instruction::Verb(Value::NewScalar("unknown instruction")),
   };
   std::reverse(env.instructions.begin(), env.instructions.end());

   Step(&env);
   assert(env.stack.Size() == 0);
   Step(&env);
   assert(env.stack.Size() == 1);
   assert(env.stack.Get(0)->AsString() == "unknown instruction");
}

static void TestApply()
{
   TEST_OP(Apply, "", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, ""));
              })
           );
   TEST_OP(Apply, "marker", "marker",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, ""));
              })
           );
   TEST_OP(Apply, "func", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "func!"));
              })
           );
   TEST_OP(Apply, "{}", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, ""));
              })
           );
   TEST_OP(Apply, "{a}", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "a"));
              })
           );
   TEST_OP(Apply, "{a,b}", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "a,b"));
              })
           );
   TEST_OP(Apply, "{a,b,{c,d},e}", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "a,b,{c,d},e"));
              })
           );

   auto initialize_definitions = [](Env *env)
   {
      env->builtins.insert(std::make_pair("apply", Builtin::Apply));
      env->dictionary.Add("indirect_apply", Value::NewScalar("apply"));
      env->dictionary.Add("loop1", Value::NewScalar("loop2"));
      env->dictionary.Add("loop2", Value::NewScalar("loop1"));

      RefValue list_apply = Value::NewList();
      list_apply->mutable_list()->push_back(Value::NewScalar("apply"));
      env->dictionary.Add("list_apply", list_apply);
   };

   TEST_OP(Apply, "{apply}", "",
           TestOptions()
              .pre_test(initialize_definitions)
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "apply!"));
              })
           );
   TEST_OP(Apply, "{a,indirect_apply,b}", "",
           TestOptions()
              .pre_test(initialize_definitions)
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "a,indirect_apply!,b"));
              })
           );
   TEST_OP(Apply, "{a,list_apply,b}", "",
           TestOptions()
              .pre_test(initialize_definitions)
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "a,list_apply,b"));
              })
           );
   TEST_OP(Apply, "{loop1,loop2}", "",
           TestOptions()
              .pre_test(initialize_definitions)
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "loop1,loop2"));
              })
           );
   TEST_OP(Apply, "key", "",
           TestOptions()
              .pre_test(initialize_definitions)
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "key!"));
              })
           );
   TEST_OP(Apply, "{key}", "",
           TestOptions()
              .pre_test(initialize_definitions)
              .post_test([](Env *env)
              {
                 assert(CheckInstructions(env, "key"));
              })
           );
}

static void TestInputByte()
{
   std::unique_ptr<std::istringstream> input;

   TEST_OP(InputByte, "", "marker",
           TestOptions()
              .pre_test([&input](Env *env)
              {
                 input.reset(new std::istringstream(""));
                 env->input = input.get();
              })
           );
   TEST_OP(InputByte, "", "65",
           TestOptions()
              .pre_test([&input](Env *env)
              {
                 input.reset(new std::istringstream("A"));
                 env->input = input.get();
              })
           );
}

static void TestInputLine()
{
   std::unique_ptr<std::istringstream> input;

   TEST_OP(InputLine, "", "marker",
           TestOptions()
              .pre_test([&input](Env *env)
              {
                 input.reset(new std::istringstream(""));
                 env->input = input.get();
              })
           );
   TEST_OP(InputLine, "", "Line 1",
           TestOptions()
              .pre_test([&input](Env *env)
              {
                 input.reset(new std::istringstream("Line 1\nLine 2\n"));
                 env->input = input.get();
              })
           );
   TEST_OP(InputLine, "marker", "marker,",
           TestOptions()
              .pre_test([&input](Env *env)
              {
                 input.reset(new std::istringstream("\nLine 2\n"));
                 env->input = input.get();
              })
           );
   TEST_OP(InputLine, "", "missing newline",
           TestOptions()
              .pre_test([&input](Env *env)
              {
                 input.reset(new std::istringstream("missing newline"));
                 env->input = input.get();
              })
           );
}

static void TestOutput()
{
   std::unique_ptr<std::ostringstream> output;

   TEST_OP(Output, "", "");
   TEST_OP(Output, "marker", "marker");
   TEST_OP(Output, "text", "",
           TestOptions()
              .pre_test([&output](Env *env)
              {
                 output.reset(new std::ostringstream());
                 env->output = output.get();
              })
              .post_test([&output](Env*)
              {
                 assert(output->str() == "text");
              })
           );
   TEST_OP(Output, "{1,2,,3,{4,{5,6}}}", "",
           TestOptions()
              .pre_test([&output](Env *env)
              {
                 output.reset(new std::ostringstream());
                 env->output = output.get();
              })
              .post_test([&output](Env*)
              {
                 assert(output->str() == "123456");
              })
           );
}

static void TestIfElse()
{
   TEST_OP(IfElse, "",    "");
   TEST_OP(IfElse, "1",   "1");
   TEST_OP(IfElse, "1,2", "1,2");

   TEST_OP(IfElse, "0,true,false",      "false");
   TEST_OP(IfElse, "+0,true,false",     "false");
   TEST_OP(IfElse, "-0,true,false",     "false");
   TEST_OP(IfElse, "0/-1,true,false",   "false");
   TEST_OP(IfElse, "1/2,true,false",    "true");
   TEST_OP(IfElse, "nan,true,false",    "true");
   TEST_OP(IfElse, "{},true,false",     "true");
   TEST_OP(IfElse, "marker,true,false", "true");
   TEST_OP(IfElse, "text,true,false",   "true");
   TEST_OP(IfElse, "0x0,true,false",    "false");
   TEST_OP(IfElse, "0x,true,false",     "false");
   TEST_OP(IfElse, "0xo,true,false",    "true");
}

static void TestIfElseApply()
{
   TEST_OP(IfElseApply, "",    "");
   TEST_OP(IfElseApply, "1",   "1");
   TEST_OP(IfElseApply, "1,2", "1,2");

   auto expect_true_instruction = [](Env *env)
   {
      assert(CheckInstructions(env, "true!"));
   };
   auto expect_false_instruction = [](Env *env)
   {
      assert(CheckInstructions(env, "false!"));
   };

   TEST_OP(IfElseApply, "0,true,false",      "",
           TestOptions().post_test(expect_false_instruction));
   TEST_OP(IfElseApply, "+0,true,false",     "",
           TestOptions().post_test(expect_false_instruction));
   TEST_OP(IfElseApply, "-0,true,false",     "",
           TestOptions().post_test(expect_false_instruction));
   TEST_OP(IfElseApply, "0/-1,true,false",   "",
           TestOptions().post_test(expect_false_instruction));
   TEST_OP(IfElseApply, "1/2,true,false",    "",
           TestOptions().post_test(expect_true_instruction));
   TEST_OP(IfElseApply, "nan,true,false",    "",
           TestOptions().post_test(expect_true_instruction));
   TEST_OP(IfElseApply, "{},true,false",     "",
           TestOptions().post_test(expect_true_instruction));
   TEST_OP(IfElseApply, "marker,true,false", "",
           TestOptions().post_test(expect_true_instruction));
   TEST_OP(IfElseApply, "text,true,false",   "",
           TestOptions().post_test(expect_true_instruction));
   TEST_OP(IfElseApply, "0x0,true,false",    "",
           TestOptions().post_test(expect_false_instruction));
   TEST_OP(IfElseApply, "0x,true,false",     "",
           TestOptions().post_test(expect_false_instruction));
   TEST_OP(IfElseApply, "0xo,true,false",    "",
           TestOptions().post_test(expect_true_instruction));

   auto expect_true_list = [](Env *env)
   {
      assert(CheckInstructions(env, "true,list"));
   };
   auto expect_false_list = [](Env *env)
   {
      assert(CheckInstructions(env, "false,list"));
   };

   TEST_OP(IfElseApply, "0,{true,list},{false,list}",      "",
           TestOptions().post_test(expect_false_list));
   TEST_OP(IfElseApply, "+0,{true,list},{false,list}",     "",
           TestOptions().post_test(expect_false_list));
   TEST_OP(IfElseApply, "-0,{true,list},{false,list}",     "",
           TestOptions().post_test(expect_false_list));
   TEST_OP(IfElseApply, "0/-1,{true,list},{false,list}",   "",
           TestOptions().post_test(expect_false_list));
   TEST_OP(IfElseApply, "1/2,{true,list},{false,list}",    "",
           TestOptions().post_test(expect_true_list));
   TEST_OP(IfElseApply, "nan,{true,list},{false,list}",    "",
           TestOptions().post_test(expect_true_list));
   TEST_OP(IfElseApply, "{},{true,list},{false,list}",     "",
           TestOptions().post_test(expect_true_list));
   TEST_OP(IfElseApply, "marker,{true,list},{false,list}", "",
           TestOptions().post_test(expect_true_list));
   TEST_OP(IfElseApply, "text,{true,list},{false,list}",   "",
           TestOptions().post_test(expect_true_list));
   TEST_OP(IfElseApply, "0x0,{true,list},{false,list}",    "",
           TestOptions().post_test(expect_false_list));
   TEST_OP(IfElseApply, "0x,{true,list},{false,list}",     "",
           TestOptions().post_test(expect_false_list));
   TEST_OP(IfElseApply, "0xo,{true,list},{false,list}",    "",
           TestOptions().post_test(expect_true_list));
}

static void TestTypeCheckScalar()
{
   TEST_OP(TypeCheckScalar, "",        "0");
   TEST_OP(TypeCheckScalar, "marker",  "0");
   TEST_OP(TypeCheckScalar, "text,",   "text,1");
   TEST_OP(TypeCheckScalar, "marker,", "marker,1");
   TEST_OP(TypeCheckScalar, "text",    "1");
   TEST_OP(TypeCheckScalar, "{}",      "0");
}

static void TestTypeCheckList()
{
   TEST_OP(TypeCheckList, "",        "0");
   TEST_OP(TypeCheckList, "marker",  "0");
   TEST_OP(TypeCheckList, "text,",   "text,0");
   TEST_OP(TypeCheckList, "marker,", "marker,0");
   TEST_OP(TypeCheckList, "text",    "0");
   TEST_OP(TypeCheckList, "{}",      "1");
}

static void TestTypeCheckMarker()
{
   TEST_OP(TypeCheckMarker, "",        "1");
   TEST_OP(TypeCheckMarker, "marker",  "1");
   TEST_OP(TypeCheckMarker, "text,",   "text,0");
   TEST_OP(TypeCheckMarker, "marker,", "marker,0");
   TEST_OP(TypeCheckMarker, "text",    "0");
   TEST_OP(TypeCheckMarker, "{}",      "0");
}

static void TestDebugSourceLocation()
{
   TEST_OP(DebugSourceLocation, "",  "0,0");
   TEST_OP(DebugSourceLocation, "1", "0,0");

   auto set_location = [](Env *env)
   {
      env->stack.Get(0)->SetSourceLocation(42, 54);
   };

   TEST_OP(DebugSourceLocation, "2", "42,54",
           TestOptions().pre_test(set_location));
}

static void TestDebugStepCounter()
{
   std::istringstream input_stream("");
   std::ostringstream output_stream;
   Env env(&input_stream, &output_stream);

   RunBuiltin(&env, Builtin::DebugStepCounter);
   assert(CheckStack(&env, "", "0"));
   env.steps = 42;
   RunBuiltin(&env, Builtin::DebugStepCounter);
   assert(CheckStack(&env, "0", "0,42"));
}

static void TestMarker()
{
   TEST_OP(Marker, "",       "marker");
   TEST_OP(Marker, "{}",     "{},marker");
   TEST_OP(Marker, "marker", "marker,marker");
}

static void TestListPack()
{
   TEST_OP(ListPack, "",               "{}");
   TEST_OP(ListPack, "marker",         "{}");
   TEST_OP(ListPack, "marker,marker",  "marker,{}");
   TEST_OP(ListPack, "marker,1",       "{1}");
   TEST_OP(ListPack, "marker,1,2",     "{1,2}");
   TEST_OP(ListPack, "marker,1,2,3",   "{1,2,3}");
   TEST_OP(ListPack, "marker,1,{2},3", "{1,{2},3}");
   TEST_OP(ListPack, "marker,1,{},3",  "{1,{},3}");
   TEST_OP(ListPack, "marker,1,,3",    "{1,,3}");
}

static void TestListUnpack()
{
   TEST_OP(ListUnpack, "", "");
   TEST_OP(ListUnpack, "marker",    "marker");
   TEST_OP(ListUnpack, "scalar",    "scalar");
   TEST_OP(ListUnpack, "{}",        "");
   TEST_OP(ListUnpack, "{1}",       "1");
   TEST_OP(ListUnpack, "{1,2}",     "1,2");
   TEST_OP(ListUnpack, "{1,2,3}",   "1,2,3");
   TEST_OP(ListUnpack, "{1,{2},3}", "1,{2},3");
   TEST_OP(ListUnpack, "{1,{},3}",  "1,{},3");
   TEST_OP(ListUnpack, "{1,,3}",    "1,,3");
}

static void TestDictionaryGet()
{
   TEST_OP(DictionaryGet, "", "");
   TEST_OP(DictionaryGet, "marker", "marker");
   TEST_OP(DictionaryGet, "missing_key", "missing_key");

   TEST_OP(DictionaryGet, "key", "value",
           TestOptions()
              .pre_test([](Env *env)
              {
                 env->dictionary.Add("key", Value::NewScalar("value"));
              })
           );
   TEST_OP(DictionaryGet, "{}", "value",
           TestOptions()
              .pre_test([](Env *env)
              {
                 env->dictionary.Add("", Value::NewScalar("value"));
              })
           );
   TEST_OP(DictionaryGet, "{1,{2,3},4}", "value",
           TestOptions()
              .pre_test([](Env *env)
              {
                 env->dictionary.Add("1234", Value::NewScalar("value"));
              })
           );

   auto add_chain = [](Env *env)
   {
      env->dictionary.Add("a", Value::NewScalar("b"));
      env->dictionary.Add("b", Value::NewScalar("c"));
      env->dictionary.Add("c", Value::NewScalar("d"));
   };
   TEST_OP(DictionaryGet, "a", "b", TestOptions().pre_test(add_chain));
   TEST_OP(DictionaryGet, "b", "c", TestOptions().pre_test(add_chain));
   TEST_OP(DictionaryGet, "c", "d", TestOptions().pre_test(add_chain));
}

static void TestDictionarySet()
{
   TEST_OP(DictionarySet, "", "");
   TEST_OP(DictionarySet, "marker", "marker");
   TEST_OP(DictionarySet, "marker,marker", "marker,marker");
   TEST_OP(DictionarySet, "value,key", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(env->dictionary.Lookup("key")->AsString() == "value");
              })
           );
   TEST_OP(DictionarySet, "value,{k,e,y}", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(env->dictionary.Lookup("key")->AsString() == "value");
              })
           );
   TEST_OP(DictionarySet, "marker,key", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(env->dictionary.Lookup("key")->type() ==
                        Value::Type::Marker);
              })
           );
   TEST_OP(DictionarySet, "{},key", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(env->dictionary.Lookup("key")->type() ==
                        Value::Type::List);
              })
           );
   TEST_OP(DictionarySet, "key", "",
           TestOptions()
              .post_test([](Env *env)
              {
                 assert(env->dictionary.Lookup("key")->type() ==
                        Value::Type::Marker);
              })
           );
}

static void TestSeqHead()
{
   TEST_OP(SeqHead, "",              "");
   TEST_OP(SeqHead, "marker",        "marker");
   TEST_OP(SeqHead, "marker,marker", "marker,marker");
   TEST_OP(SeqHead, "marker,{}",     "marker,{}");
   TEST_OP(SeqHead, "marker,scalar", "marker,scalar");
   TEST_OP(SeqHead, "{},marker",     "{},marker");
   TEST_OP(SeqHead, "scalar,marker", "scalar,marker");

   TEST_OP(SeqHead, "marker,,0",       "marker,");
   TEST_OP(SeqHead, "marker,abc,0",    "marker,");
   TEST_OP(SeqHead, "marker,abc,1",    "marker,a");
   TEST_OP(SeqHead, "marker,abc,2",    "marker,ab");
   TEST_OP(SeqHead, "marker,abc,3",    "marker,abc");
   TEST_OP(SeqHead, "marker,abc,4",    "marker,abc");
   TEST_OP(SeqHead, "marker,abc,5/2",  "marker,ab");
   TEST_OP(SeqHead, "marker,abc,inf",  "marker,abc");
   TEST_OP(SeqHead, "marker,abc,-inf", "marker,");
   TEST_OP(SeqHead, "marker,abc,nan",  "marker,");
   TEST_OP(SeqHead, "marker,abc,{}",   "marker,");
   TEST_OP(SeqHead, "marker,abc,text", "marker,");

   TEST_OP(SeqHead, "{},0",         "{}");
   TEST_OP(SeqHead, "{a,b,c},0",    "{}");
   TEST_OP(SeqHead, "{a,b,c},1",    "{a}");
   TEST_OP(SeqHead, "{a,b,c},2",    "{a,b}");
   TEST_OP(SeqHead, "{a,b,c},3",    "{a,b,c}");
   TEST_OP(SeqHead, "{a,b,c},4",    "{a,b,c}");
   TEST_OP(SeqHead, "{a,b,c},5/2",  "{a,b}");
   TEST_OP(SeqHead, "{a,b,c},inf",  "{a,b,c}");
   TEST_OP(SeqHead, "{a,b,c},-inf", "{}");
   TEST_OP(SeqHead, "{a,b,c},nan",  "{}");
   TEST_OP(SeqHead, "{a,b,c},{}",   "{}");
   TEST_OP(SeqHead, "{a,b,c},text", "{}");

   auto add_reference = [](Env *env)
   {
      RunBuiltin(env, Builtin::StackSwap);
      RunBuiltin(env, Builtin::StackDup);
      env->stack.Push(Value::NewScalar("3"));
      env->stack.Push(Value::NewScalar("-1"));
      RunBuiltin(env, Builtin::StackRoll);
   };

   TEST_OP(SeqHead, "{},0",         "{},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},0",    "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},1",    "{a,b,c},{a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},2",    "{a,b,c},{a,b}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},3",    "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},4",    "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},5/2",  "{a,b,c},{a,b}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},inf",  "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},-inf", "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},nan",  "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},{}",   "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqHead, "{a,b,c},text", "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
}

static void TestSeqTail()
{
   TEST_OP(SeqTail, "",              "");
   TEST_OP(SeqTail, "marker",        "marker");
   TEST_OP(SeqTail, "marker,marker", "marker,marker");
   TEST_OP(SeqTail, "marker,{}",     "marker,{}");
   TEST_OP(SeqTail, "marker,scalar", "marker,scalar");
   TEST_OP(SeqTail, "{},marker",     "{},marker");
   TEST_OP(SeqTail, "scalar,marker", "scalar,marker");

   TEST_OP(SeqTail, "marker,,0",       "marker,");
   TEST_OP(SeqTail, "marker,abc,0",    "marker,");
   TEST_OP(SeqTail, "marker,abc,1",    "marker,c");
   TEST_OP(SeqTail, "marker,abc,2",    "marker,bc");
   TEST_OP(SeqTail, "marker,abc,3",    "marker,abc");
   TEST_OP(SeqTail, "marker,abc,4",    "marker,abc");
   TEST_OP(SeqTail, "marker,abc,5/2",  "marker,bc");
   TEST_OP(SeqTail, "marker,abc,inf",  "marker,abc");
   TEST_OP(SeqTail, "marker,abc,-inf", "marker,");
   TEST_OP(SeqTail, "marker,abc,nan",  "marker,");
   TEST_OP(SeqTail, "marker,abc,{}",   "marker,");
   TEST_OP(SeqTail, "marker,abc,text", "marker,");

   TEST_OP(SeqTail, "{},0",         "{}");
   TEST_OP(SeqTail, "{a,b,c},0",    "{}");
   TEST_OP(SeqTail, "{a,b,c},1",    "{c}");
   TEST_OP(SeqTail, "{a,b,c},2",    "{b,c}");
   TEST_OP(SeqTail, "{a,b,c},3",    "{a,b,c}");
   TEST_OP(SeqTail, "{a,b,c},4",    "{a,b,c}");
   TEST_OP(SeqTail, "{a,b,c},5/2",  "{b,c}");
   TEST_OP(SeqTail, "{a,b,c},inf",  "{a,b,c}");
   TEST_OP(SeqTail, "{a,b,c},-inf", "{}");
   TEST_OP(SeqTail, "{a,b,c},nan",  "{}");
   TEST_OP(SeqTail, "{a,b,c},{}",   "{}");
   TEST_OP(SeqTail, "{a,b,c},text", "{}");

   auto add_reference = [](Env *env)
   {
      RunBuiltin(env, Builtin::StackSwap);
      RunBuiltin(env, Builtin::StackDup);
      env->stack.Push(Value::NewScalar("3"));
      env->stack.Push(Value::NewScalar("-1"));
      RunBuiltin(env, Builtin::StackRoll);
   };

   TEST_OP(SeqTail, "{},0",         "{},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},0",    "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},1",    "{a,b,c},{c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},2",    "{a,b,c},{b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},3",    "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},4",    "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},5/2",  "{a,b,c},{b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},inf",  "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},-inf", "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},nan",  "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},{}",   "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqTail, "{a,b,c},text", "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
}

static void TestSeqSub()
{
   TEST_OP(SeqSub, "",              "");
   TEST_OP(SeqSub, "marker",        "marker");
   TEST_OP(SeqSub, "marker,marker", "marker,marker");
   TEST_OP(SeqSub, "marker,{}",     "marker,{}");
   TEST_OP(SeqSub, "marker,scalar", "marker,scalar");
   TEST_OP(SeqSub, "{},marker",     "{},marker");
   TEST_OP(SeqSub, "scalar,marker", "scalar,marker");

   TEST_OP(SeqSub, "marker,,0",       "marker,");
   TEST_OP(SeqSub, "marker,abc,0",    "marker,abc");
   TEST_OP(SeqSub, "marker,abc,1",    "marker,bc");
   TEST_OP(SeqSub, "marker,abc,2",    "marker,c");
   TEST_OP(SeqSub, "marker,abc,3",    "marker,");
   TEST_OP(SeqSub, "marker,abc,4",    "marker,");
   TEST_OP(SeqSub, "marker,abc,5/2",  "marker,c");
   TEST_OP(SeqSub, "marker,abc,inf",  "marker,");
   TEST_OP(SeqSub, "marker,abc,-inf", "marker,abc");
   TEST_OP(SeqSub, "marker,abc,nan",  "marker,abc");
   TEST_OP(SeqSub, "marker,abc,{}",   "marker,abc");
   TEST_OP(SeqSub, "marker,abc,text", "marker,abc");

   TEST_OP(SeqSub, "{},0",         "{}");
   TEST_OP(SeqSub, "{a,b,c},0",    "{a,b,c}");
   TEST_OP(SeqSub, "{a,b,c},1",    "{b,c}");
   TEST_OP(SeqSub, "{a,b,c},2",    "{c}");
   TEST_OP(SeqSub, "{a,b,c},3",    "{}");
   TEST_OP(SeqSub, "{a,b,c},4",    "{}");
   TEST_OP(SeqSub, "{a,b,c},5/2",  "{c}");
   TEST_OP(SeqSub, "{a,b,c},inf",  "{}");
   TEST_OP(SeqSub, "{a,b,c},-inf", "{a,b,c}");
   TEST_OP(SeqSub, "{a,b,c},nan",  "{a,b,c}");
   TEST_OP(SeqSub, "{a,b,c},{}",   "{a,b,c}");
   TEST_OP(SeqSub, "{a,b,c},text", "{a,b,c}");

   auto add_reference = [](Env *env)
   {
      RunBuiltin(env, Builtin::StackSwap);
      RunBuiltin(env, Builtin::StackDup);
      env->stack.Push(Value::NewScalar("3"));
      env->stack.Push(Value::NewScalar("-1"));
      RunBuiltin(env, Builtin::StackRoll);
   };

   TEST_OP(SeqSub, "{},0",         "{},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},0",    "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},1",    "{a,b,c},{b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},2",    "{a,b,c},{c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},3",    "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},4",    "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},5/2",  "{a,b,c},{c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},inf",  "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},-inf", "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},nan",  "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},{}",   "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqSub, "{a,b,c},text", "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
}

static void TestSeqChop()
{
   TEST_OP(SeqChop, "",              "");
   TEST_OP(SeqChop, "marker",        "marker");
   TEST_OP(SeqChop, "marker,marker", "marker,marker");
   TEST_OP(SeqChop, "marker,{}",     "marker,{}");
   TEST_OP(SeqChop, "marker,scalar", "marker,scalar");
   TEST_OP(SeqChop, "{},marker",     "{},marker");
   TEST_OP(SeqChop, "scalar,marker", "scalar,marker");

   TEST_OP(SeqChop, "marker,,0",       "marker,");
   TEST_OP(SeqChop, "marker,abc,0",    "marker,abc");
   TEST_OP(SeqChop, "marker,abc,1",    "marker,ab");
   TEST_OP(SeqChop, "marker,abc,2",    "marker,a");
   TEST_OP(SeqChop, "marker,abc,3",    "marker,");
   TEST_OP(SeqChop, "marker,abc,4",    "marker,");
   TEST_OP(SeqChop, "marker,abc,5/2",  "marker,a");
   TEST_OP(SeqChop, "marker,abc,inf",  "marker,");
   TEST_OP(SeqChop, "marker,abc,-inf", "marker,abc");
   TEST_OP(SeqChop, "marker,abc,nan",  "marker,abc");
   TEST_OP(SeqChop, "marker,abc,{}",   "marker,abc");
   TEST_OP(SeqChop, "marker,abc,text", "marker,abc");

   TEST_OP(SeqChop, "{},0",         "{}");
   TEST_OP(SeqChop, "{a,b,c},0",    "{a,b,c}");
   TEST_OP(SeqChop, "{a,b,c},1",    "{a,b}");
   TEST_OP(SeqChop, "{a,b,c},2",    "{a}");
   TEST_OP(SeqChop, "{a,b,c},3",    "{}");
   TEST_OP(SeqChop, "{a,b,c},4",    "{}");
   TEST_OP(SeqChop, "{a,b,c},5/2",  "{a}");
   TEST_OP(SeqChop, "{a,b,c},inf",  "{}");
   TEST_OP(SeqChop, "{a,b,c},-inf", "{a,b,c}");
   TEST_OP(SeqChop, "{a,b,c},nan",  "{a,b,c}");
   TEST_OP(SeqChop, "{a,b,c},{}",   "{a,b,c}");
   TEST_OP(SeqChop, "{a,b,c},text", "{a,b,c}");

   auto add_reference = [](Env *env)
   {
      RunBuiltin(env, Builtin::StackSwap);
      RunBuiltin(env, Builtin::StackDup);
      env->stack.Push(Value::NewScalar("3"));
      env->stack.Push(Value::NewScalar("-1"));
      RunBuiltin(env, Builtin::StackRoll);
   };

   TEST_OP(SeqChop, "{},0",         "{},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},0",    "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},1",    "{a,b,c},{a,b}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},2",    "{a,b,c},{a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},3",    "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},4",    "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},5/2",  "{a,b,c},{a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},inf",  "{a,b,c},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},-inf", "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},nan",  "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},{}",   "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqChop, "{a,b,c},text", "{a,b,c},{a,b,c}",
           TestOptions().pre_test(add_reference));
}

static void TestSeqReverse()
{
   TEST_OP(SeqReverse, "",              "");
   TEST_OP(SeqReverse, "marker",        "marker");
   TEST_OP(SeqReverse, "marker,",       "marker,");
   TEST_OP(SeqReverse, "marker,marker", "marker,marker");

   TEST_OP(SeqReverse, "a",   "a");
   TEST_OP(SeqReverse, "ab",  "ba");
   TEST_OP(SeqReverse, "abc", "cba");

   TEST_OP(SeqReverse, "{}",               "{}");
   TEST_OP(SeqReverse, "{a}",              "{a}");
   TEST_OP(SeqReverse, "{a,b}",            "{b,a}");
   TEST_OP(SeqReverse, "{a,b,c}",          "{c,b,a}");
   TEST_OP(SeqReverse, "{{},{{}},{{{}}}}", "{{{{}}},{{}},{}}");

   auto add_reference = [](Env *env) { RunBuiltin(env, Builtin::StackDup); };

   TEST_OP(SeqReverse, "a",   "a,a",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqReverse, "ab",  "ab,ba",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqReverse, "abc", "abc,cba",
           TestOptions().pre_test(add_reference));

   TEST_OP(SeqReverse, "{}",               "{},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqReverse, "{a}",              "{a},{a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqReverse, "{a,b}",            "{a,b},{b,a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqReverse, "{a,b,c}",          "{a,b,c},{c,b,a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqReverse, "{{},{{}},{{{}}}}", "{{},{{}},{{{}}}},{{{{}}},{{}},{}}",
           TestOptions().pre_test(add_reference));
}

static void TestSeqAppend()
{
   TEST_OP(SeqAppend, "",              "");
   TEST_OP(SeqAppend, "marker",        "marker");
   TEST_OP(SeqAppend, "marker,marker", "marker,marker");
   TEST_OP(SeqAppend, "marker,{}",     "marker,{}");
   TEST_OP(SeqAppend, "{},marker",     "{},marker");
   TEST_OP(SeqAppend, "text,marker",   "text,marker");

   TEST_OP(SeqAppend, ",a",                 "a");
   TEST_OP(SeqAppend, "a,",                 "a");
   TEST_OP(SeqAppend, "a,b",                "ab");
   TEST_OP(SeqAppend, "a,{b,c}",            "abc");
   TEST_OP(SeqAppend, "a,{b,{c,d}}",        "abcd");
   TEST_OP(SeqAppend, ",{b,c}",             "bc");
   TEST_OP(SeqAppend, ",{b,{c,d}}",         "bcd");
   TEST_OP(SeqAppend, ",",                  "");
   TEST_OP(SeqAppend, ",,",                 ",");
   TEST_OP(SeqAppend, "marker,,a",          "marker,a");
   TEST_OP(SeqAppend, "marker,a,",          "marker,a");
   TEST_OP(SeqAppend, "marker,a,b",         "marker,ab");
   TEST_OP(SeqAppend, "marker,a,{b,c}",     "marker,abc");
   TEST_OP(SeqAppend, "marker,a,{b,{c,d}}", "marker,abcd");

   TEST_OP(SeqAppend, "{},{}",       "{}");
   TEST_OP(SeqAppend, "{},{a}",      "{a}");
   TEST_OP(SeqAppend, "{a},{b}",     "{a,b}");
   TEST_OP(SeqAppend, "{a,b},{c}",   "{a,b,c}");
   TEST_OP(SeqAppend, "{a},{b,c}",   "{a,b,c}");
   TEST_OP(SeqAppend, "{a,b},{c,d}", "{a,b,c,d}");
   TEST_OP(SeqAppend, "{a,b},{{}}",  "{a,b,{}}");
   TEST_OP(SeqAppend, "{a,b},{{c}}", "{a,b,{c}}");
   TEST_OP(SeqAppend, "{},",         "{}");
   TEST_OP(SeqAppend, "{},a",        "{a}");
   TEST_OP(SeqAppend, "{a},b",       "{a,b}");
   TEST_OP(SeqAppend, "{a,b},c",     "{a,b,c}");

   auto add_reference = [](Env *env)
   {
      RunBuiltin(env, Builtin::StackSwap);
      RunBuiltin(env, Builtin::StackDup);
      env->stack.Push(Value::NewScalar("3"));
      env->stack.Push(Value::NewScalar("-1"));
      RunBuiltin(env, Builtin::StackRoll);
   };

   TEST_OP(SeqAppend, "{},{}",       "{},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{},{a}",      "{},{a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a},{b}",     "{a},{a,b}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a,b},{c}",   "{a,b},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a},{b,c}",   "{a},{a,b,c}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a,b},{c,d}", "{a,b},{a,b,c,d}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a,b},{{}}",  "{a,b},{a,b,{}}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a,b},{{c}}", "{a,b},{a,b,{c}}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{},",         "{},{}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{},a",        "{},{a}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a},b",       "{a},{a,b}",
           TestOptions().pre_test(add_reference));
   TEST_OP(SeqAppend, "{a,b},c",     "{a,b},{a,b,c}",
           TestOptions().pre_test(add_reference));

   TEST_OP(SeqAppend, "{a,b,c}", "{a,b,c,a,b,c}",
           TestOptions()
              .pre_test([](Env *env)
              {
                 RunBuiltin(env, Builtin::StackDup);
              })
           );
   TEST_OP(SeqAppend, "{a,b,c},marker,1", "{a,b,c,{a,b,c}}",
           TestOptions()
              .pre_test([](Env *env)
              {
                 RunBuiltin(env, Builtin::StackGet);
                 RunBuiltin(env, Builtin::ListPack);
              })
           );
}

static void TestSeqElement()
{
   TEST_OP(SeqElement, "",          "");
   TEST_OP(SeqElement, "marker",    "marker");
   TEST_OP(SeqElement, "marker,0",  "marker,0");
   TEST_OP(SeqElement, "marker,{}", "marker,{}");

   TEST_OP(SeqElement, "-,abc,0",    "-,a");
   TEST_OP(SeqElement, "-,abc,1",    "-,b");
   TEST_OP(SeqElement, "-,abc,2",    "-,c");
   TEST_OP(SeqElement, "-,abc,3",    "-,");
   TEST_OP(SeqElement, "-,abc,-1",   "-,c");
   TEST_OP(SeqElement, "-,abc,-2",   "-,b");
   TEST_OP(SeqElement, "-,abc,-3",   "-,a");
   TEST_OP(SeqElement, "-,abc,-4",   "-,");
   TEST_OP(SeqElement, "-,abc,",     "-,");
   TEST_OP(SeqElement, "-,abc,nan",  "-,");
   TEST_OP(SeqElement, "-,abc,inf",  "-,");
   TEST_OP(SeqElement, "-,abc,{}",   "-,");
   TEST_OP(SeqElement, "-,abc,1/2",  "-,a");
   TEST_OP(SeqElement, "-,abc,7/3",  "-,c");
   TEST_OP(SeqElement, "-,abc,-5/4", "-,c");
   TEST_OP(SeqElement, "-,abc,9/2",  "-,");
   TEST_OP(SeqElement, "-,abc,9/-2", "-,");

   TEST_OP(SeqElement, "-,,0",    "-,");
   TEST_OP(SeqElement, "-,,1",    "-,");
   TEST_OP(SeqElement, "-,,-1",   "-,");
   TEST_OP(SeqElement, "-,,nan",  "-,");
   TEST_OP(SeqElement, "-,,inf",  "-,");
   TEST_OP(SeqElement, "-,,{}",   "-,");
   TEST_OP(SeqElement, "-,,1/2",  "-,");
   TEST_OP(SeqElement, "-,,7/3",  "-,");
   TEST_OP(SeqElement, "-,,-5/4", "-,");
   TEST_OP(SeqElement, "-,,9/2",  "-,");
   TEST_OP(SeqElement, "-,,9/-2", "-,");

   TEST_OP(SeqElement, "-,{a,b,{c},,{}},0",     "-,a");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},1",     "-,b");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},2",     "-,{c}");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},3",     "-,");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},4",     "-,{}");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},5",     "-,marker");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},-1",    "-,{}");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},-2",    "-,");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},-3",    "-,{c}");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},-4",    "-,b");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},-5",    "-,a");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},-6",    "-,marker");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},",      "-,marker");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},nan",   "-,marker");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},inf",   "-,marker");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},{}",    "-,marker");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},1/2",   "-,a");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},7/3",   "-,{c}");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},-5/4",  "-,{}");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},13/2",  "-,marker");
   TEST_OP(SeqElement, "-,{a,b,{c},,{}},13/-2", "-,marker");

   TEST_OP(SeqElement, "-,{},0",     "-,marker");
   TEST_OP(SeqElement, "-,{},1",     "-,marker");
   TEST_OP(SeqElement, "-,{},-1",    "-,marker");
   TEST_OP(SeqElement, "-,{},nan",   "-,marker");
   TEST_OP(SeqElement, "-,{},inf",   "-,marker");
   TEST_OP(SeqElement, "-,{},{}",    "-,marker");
   TEST_OP(SeqElement, "-,{},1/2",   "-,marker");
   TEST_OP(SeqElement, "-,{},7/3",   "-,marker");
   TEST_OP(SeqElement, "-,{},-5/4",  "-,marker");
   TEST_OP(SeqElement, "-,{},13/2",  "-,marker");
   TEST_OP(SeqElement, "-,{},13/-2", "-,marker");
}

static void TestSeqSize()
{
   TEST_OP(SeqSize, "",       "");
   TEST_OP(SeqSize, "marker", "marker");

   TEST_OP(SeqSize, ",",          ",0");
   TEST_OP(SeqSize, "a",          "1");
   TEST_OP(SeqSize, "ab",         "2");
   TEST_OP(SeqSize, "abc",        "3");
   TEST_OP(SeqSize, "marker,",    "marker,0");
   TEST_OP(SeqSize, "marker,a",   "marker,1");
   TEST_OP(SeqSize, "marker,ab",  "marker,2");
   TEST_OP(SeqSize, "marker,abc", "marker,3");

   TEST_OP(SeqSize, "{}",               "0");
   TEST_OP(SeqSize, "{a}",              "1");
   TEST_OP(SeqSize, "{a,b}",            "2");
   TEST_OP(SeqSize, "{a,{b,c}}",        "2");
   TEST_OP(SeqSize, "marker,{}",        "marker,0");
   TEST_OP(SeqSize, "marker,{a}",       "marker,1");
   TEST_OP(SeqSize, "marker,{a,b}",     "marker,2");
   TEST_OP(SeqSize, "marker,{a,{b,c}}", "marker,2");
}

static void TestStackDup()
{
   TEST_OP(StackDup, "",            "marker");
   TEST_OP(StackDup, "marker",      "marker,marker");
   TEST_OP(StackDup, "1",           "1,1");
   TEST_OP(StackDup, "1,2",         "1,2,2");
   TEST_OP(StackDup, "{1,2,{3,4}}", "{1,2,{3,4}},{1,2,{3,4}}");
}

static void TestStackPop()
{
   TEST_OP(StackPop, "",        "");
   TEST_OP(StackPop, "marker",  "");
   TEST_OP(StackPop, "1,1",     "1");
   TEST_OP(StackPop, "1,2,3",   "1,2");
   TEST_OP(StackPop, "1,2,{3}", "1,2");
}

static void TestStackCopy()
{
   TEST_OP(StackCopy, "",           "");
   TEST_OP(StackCopy, "marker",     "marker");
   TEST_OP(StackCopy, "{}",         "{}");

   TEST_OP(StackCopy, "a,b,c,0",    "a,b,c");
   TEST_OP(StackCopy, "a,b,c,-1",   "a,b,c");
   TEST_OP(StackCopy, "a,b,c,nan",  "a,b,c");
   TEST_OP(StackCopy, "a,b,c,-inf", "a,b,c");

   TEST_OP(StackCopy, "a,b,c,1",    "a,b,c,c");
   TEST_OP(StackCopy, "a,b,c,2",    "a,b,c,b,c");
   TEST_OP(StackCopy, "a,b,c,3",    "a,b,c,a,b,c");
   TEST_OP(StackCopy, "a,b,c,4",    "a,b,c,a,b,c");
   TEST_OP(StackCopy, "a,b,c,inf",  "a,b,c,a,b,c");
   TEST_OP(StackCopy, "a,b,c,1/2",  "a,b,c");
   TEST_OP(StackCopy, "a,b,c,5/3",  "a,b,c,c");
   TEST_OP(StackCopy, "a,b,c,9/4",  "a,b,c,b,c");
   TEST_OP(StackCopy, "a,b,c,7/2",  "a,b,c,a,b,c");
}

static void TestStackDrop()
{
   TEST_OP(StackDrop, "",           "");
   TEST_OP(StackDrop, "marker",     "marker");
   TEST_OP(StackDrop, "{}",         "{}");

   TEST_OP(StackDrop, "a,b,c,0",    "a,b,c");
   TEST_OP(StackDrop, "a,b,c,-1",   "a,b,c");
   TEST_OP(StackDrop, "a,b,c,nan",  "a,b,c");
   TEST_OP(StackDrop, "a,b,c,-inf", "a,b,c");

   TEST_OP(StackDrop, "a,b,c,1",    "a,b");
   TEST_OP(StackDrop, "a,b,c,2",    "a");
   TEST_OP(StackDrop, "a,b,c,3",    "");
   TEST_OP(StackDrop, "a,b,c,4",    "");
   TEST_OP(StackDrop, "a,b,c,inf",  "");
   TEST_OP(StackDrop, "a,b,c,1/2",  "a,b,c");
   TEST_OP(StackDrop, "a,b,c,5/3",  "a,b");
   TEST_OP(StackDrop, "a,b,c,9/4",  "a");
   TEST_OP(StackDrop, "a,b,c,7/2",  "");
}

static void TestStackSwap()
{
   TEST_OP(StackSwap, "",       "");
   TEST_OP(StackSwap, "1",      "1");
   TEST_OP(StackSwap, "marker", "marker");
   TEST_OP(StackSwap, "{}",     "{}");

   TEST_OP(StackSwap, ",",             ",");
   TEST_OP(StackSwap, "a,",            ",a");
   TEST_OP(StackSwap, "a,b",           "b,a");
   TEST_OP(StackSwap, "a,{2}",         "{2},a");
   TEST_OP(StackSwap, "a,marker",      "marker,a");
   TEST_OP(StackSwap, "{1},",          ",{1}");
   TEST_OP(StackSwap, "{1},b",         "b,{1}");
   TEST_OP(StackSwap, "{1},{2}",       "{2},{1}");
   TEST_OP(StackSwap, "{1},marker",    "marker,{1}");
   TEST_OP(StackSwap, "marker,",       ",marker");
   TEST_OP(StackSwap, "marker,b",      "b,marker");
   TEST_OP(StackSwap, "marker,{2}",    "{2},marker");
   TEST_OP(StackSwap, "marker,marker", "marker,marker");

   TEST_OP(StackSwap, "-,a,",            "-,,a");
   TEST_OP(StackSwap, "-,a,b",           "-,b,a");
   TEST_OP(StackSwap, "-,a,{2}",         "-,{2},a");
   TEST_OP(StackSwap, "-,a,marker",      "-,marker,a");
   TEST_OP(StackSwap, "-,{1},",          "-,,{1}");
   TEST_OP(StackSwap, "-,{1},b",         "-,b,{1}");
   TEST_OP(StackSwap, "-,{1},{2}",       "-,{2},{1}");
   TEST_OP(StackSwap, "-,{1},marker",    "-,marker,{1}");
   TEST_OP(StackSwap, "-,marker,",       "-,,marker");
   TEST_OP(StackSwap, "-,marker,b",      "-,b,marker");
   TEST_OP(StackSwap, "-,marker,{2}",    "-,{2},marker");
   TEST_OP(StackSwap, "-,marker,marker", "-,marker,marker");
}

static void TestStackGet()
{
   TEST_OP(StackGet, "",              "");
   TEST_OP(StackGet, "marker",        "marker");
   TEST_OP(StackGet, "marker,marker", "marker,marker");

   TEST_OP(StackGet, "e,d,c,marker,b,a,0",    "e,d,c,marker,b,a,a");
   TEST_OP(StackGet, "e,d,c,marker,b,a,1",    "e,d,c,marker,b,a,b");
   TEST_OP(StackGet, "e,d,c,marker,b,a,2",    "e,d,c,marker,b,a,marker");
   TEST_OP(StackGet, "e,d,c,marker,b,a,3",    "e,d,c,marker,b,a,c");
   TEST_OP(StackGet, "e,d,c,marker,b,a,4",    "e,d,c,marker,b,a,d");
   TEST_OP(StackGet, "e,d,c,marker,b,a,5",    "e,d,c,marker,b,a,e");
   TEST_OP(StackGet, "e,d,c,marker,b,a,6",    "e,d,c,marker,b,a,marker");
   TEST_OP(StackGet, "e,d,c,marker,b,a,-1",   "e,d,c,marker,b,a,marker");
   TEST_OP(StackGet, "e,d,c,marker,b,a,3/2",  "e,d,c,marker,b,a,b");

   TEST_OP(StackGet, "e,d,c,marker,b,a,inf",  "e,d,c,marker,b,a,marker");
   TEST_OP(StackGet, "e,d,c,marker,b,a,-inf", "e,d,c,marker,b,a,marker");
   TEST_OP(StackGet, "e,d,c,marker,b,a,nan",  "e,d,c,marker,b,a,marker");
   TEST_OP(StackGet, "e,d,c,marker,b,a,{}",   "e,d,c,marker,b,a,marker");
   TEST_OP(StackGet, "e,d,c,marker,b,a,",     "e,d,c,marker,b,a,marker");
}

static void TestStackSet()
{
   TEST_OP(StackSet, "",              "");
   TEST_OP(StackSet, "marker",        "marker");
   TEST_OP(StackSet, "marker,marker", "marker,marker");

   TEST_OP(StackSet, "e,d,c,marker,b,a,X,0",    "e,d,c,marker,b,X");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,1",    "e,d,c,marker,X,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,2",    "e,d,c,X,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,3",    "e,d,X,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,4",    "e,X,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,5",    "X,d,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,6",    "e,d,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,-1",   "e,d,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,3/2",  "e,d,c,marker,X,a");

   TEST_OP(StackSet, "e,d,c,marker,b,a,X,inf",  "e,d,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,-inf", "e,d,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,nan",  "e,d,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,{}",   "e,d,c,marker,b,a");
   TEST_OP(StackSet, "e,d,c,marker,b,a,X,",     "e,d,c,marker,b,a");
}

static void TestStackPeek()
{
   TEST_OP(StackPeek, "",              "");
   TEST_OP(StackPeek, "marker",        "marker");
   TEST_OP(StackPeek, "marker,marker", "marker,marker");

   TEST_OP(StackPeek, "e,d,c,marker,b,a,0",    "e,d,c,marker,b,a,marker");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,1",    "e,d,c,marker,b,a,c");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,2",    "e,d,c,marker,b,a,d");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,3",    "e,d,c,marker,b,a,e");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,4",    "e,d,c,marker,b,a,marker");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,5",    "e,d,c,marker,b,a,marker");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,-1",   "e,d,c,marker,b,a,b");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,-2",   "e,d,c,marker,b,a,a");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,3/2",  "e,d,c,marker,b,a,c");

   TEST_OP(StackPeek, "e,d,c,marker,b,a,inf",  "e,d,c,marker,b,a,marker");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,-inf", "e,d,c,marker,b,a,marker");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,nan",  "e,d,c,marker,b,a,marker");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,{}",   "e,d,c,marker,b,a,marker");
   TEST_OP(StackPeek, "e,d,c,marker,b,a,",     "e,d,c,marker,b,a,marker");
}

static void TestStackPoke()
{
   TEST_OP(StackPoke, "",              "");
   TEST_OP(StackPoke, "marker",        "marker");
   TEST_OP(StackPoke, "marker,marker", "marker,marker");

   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,0",    "e,d,c,X,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,1",    "e,d,X,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,2",    "e,X,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,3",    "X,d,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,4",    "e,d,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,5",    "e,d,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,-1",   "e,d,c,marker,X,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,-2",   "e,d,c,marker,b,X");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,3/2",  "e,d,X,marker,b,a");

   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,inf",  "e,d,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,-inf", "e,d,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,nan",  "e,d,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,{}",   "e,d,c,marker,b,a");
   TEST_OP(StackPoke, "e,d,c,marker,b,a,X,",     "e,d,c,marker,b,a");
}

static void TestStackSize()
{
   TEST_OP(StackSize, "",                      "0");
   TEST_OP(StackSize, "1",                     "1,1");
   TEST_OP(StackSize, "1,2",                   "1,2,2");
   TEST_OP(StackSize, "1,2,3",                 "1,2,3,3");
   TEST_OP(StackSize, "1,2,3,marker",          "1,2,3,marker,0");
   TEST_OP(StackSize, "1,2,3,marker,4",        "1,2,3,marker,4,1");
   TEST_OP(StackSize, "1,2,3,marker,4,",       "1,2,3,marker,4,,2");
   TEST_OP(StackSize, "1,2,3,marker,4,{5,6}",  "1,2,3,marker,4,{5,6},2");
   TEST_OP(StackSize, "1,2,3,marker,4,{5,6},", "1,2,3,marker,4,{5,6},,3");
}

static void TestStackFullSize()
{
   TEST_OP(StackFullSize, "",                      "0");
   TEST_OP(StackFullSize, "1",                     "1,1");
   TEST_OP(StackFullSize, "1,2",                   "1,2,2");
   TEST_OP(StackFullSize, "1,2,3",                 "1,2,3,3");
   TEST_OP(StackFullSize, "1,2,3,marker",          "1,2,3,marker,4");
   TEST_OP(StackFullSize, "1,2,3,marker,4",        "1,2,3,marker,4,5");
   TEST_OP(StackFullSize, "1,2,3,marker,4,",       "1,2,3,marker,4,,6");
   TEST_OP(StackFullSize, "1,2,3,marker,4,{5,6}",  "1,2,3,marker,4,{5,6},6");
   TEST_OP(StackFullSize, "1,2,3,marker,4,{5,6},", "1,2,3,marker,4,{5,6},,7");
}

static void TestStackRoll()
{
   TEST_OP(StackRoll, "",              "");
   TEST_OP(StackRoll, "marker",        "marker");
   TEST_OP(StackRoll, "marker,marker", "marker,marker");
   TEST_OP(StackRoll, "{}",            "{}");

   TEST_OP(StackRoll, "-,a,b,c,3,nan",  "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,5",    "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,-5",   "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,inf",  "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,-inf", "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,0",    "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,1/2",  "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,-1/2", "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,",     "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,nan,1",  "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,0,1",    "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,1/2,1",  "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,-1/2,1", "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,-1,1",   "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,,1",     "-,a,b,c");

   TEST_OP(StackRoll, "-,a,b,c,3,1",    "-,c,a,b");
   TEST_OP(StackRoll, "-,a,b,c,3,3/2",  "-,c,a,b");
   TEST_OP(StackRoll, "-,a,b,c,3,2",    "-,b,c,a");
   TEST_OP(StackRoll, "-,a,b,c,3,0",    "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,3,-1",   "-,b,c,a");
   TEST_OP(StackRoll, "-,a,b,c,3,-3/2", "-,b,c,a");
   TEST_OP(StackRoll, "-,a,b,c,3,-2",   "-,c,a,b");

   TEST_OP(StackRoll, "-,a,b,c,7/2,1",    "-,c,a,b");
   TEST_OP(StackRoll, "-,a,b,c,7/2,3/2",  "-,c,a,b");
   TEST_OP(StackRoll, "-,a,b,c,7/2,2",    "-,b,c,a");
   TEST_OP(StackRoll, "-,a,b,c,7/2,0",    "-,a,b,c");
   TEST_OP(StackRoll, "-,a,b,c,7/2,-1",   "-,b,c,a");
   TEST_OP(StackRoll, "-,a,b,c,7/2,-3/2", "-,b,c,a");
   TEST_OP(StackRoll, "-,a,b,c,7/2,-2",   "-,c,a,b");

   TEST_OP(StackRoll, "a,b,c,5,1",      "c,a,b");
   TEST_OP(StackRoll, "a,b,c,5,-1",     "b,c,a");
   TEST_OP(StackRoll, "a,b,c,inf,1",    "c,a,b");
   TEST_OP(StackRoll, "a,b,c,inf,-1",   "b,c,a");
   TEST_OP(StackRoll, "a,b,c,inf,inf",  "a,b,c");
   TEST_OP(StackRoll, "a,b,c,inf,-inf", "a,b,c");
}

static void TestStringLessThan()
{
   TEST_OP(StringLessThan, "",              "");
   TEST_OP(StringLessThan, "marker",        "marker");
   TEST_OP(StringLessThan, "marker,marker", "marker,marker");
   TEST_OP(StringLessThan, "marker,nan",    "marker,nan");

   TEST_OP(StringLessThan, "c,c",            "0");
   TEST_OP(StringLessThan, "cc,c",           "0");
   TEST_OP(StringLessThan, "c,cc",           "1");
   TEST_OP(StringLessThan, ",",              "0");
   TEST_OP(StringLessThan, ",c",             "1");
   TEST_OP(StringLessThan, "c,",             "0");
   TEST_OP(StringLessThan, "c,b",            "0");
   TEST_OP(StringLessThan, "c,d",            "1");
   TEST_OP(StringLessThan, "b,c",            "1");
   TEST_OP(StringLessThan, "d,c",            "0");
   TEST_OP(StringLessThan, "c,{c}",          "0");
   TEST_OP(StringLessThan, "cc,{c,c}",       "0");
   TEST_OP(StringLessThan, "cc,{c,d}",       "1");
   TEST_OP(StringLessThan, "cc,{c,b}",       "0");
   TEST_OP(StringLessThan, "{c,c},cc",       "0");
   TEST_OP(StringLessThan, "{c,d},cc",       "0");
   TEST_OP(StringLessThan, "{c,b},cc",       "1");
   TEST_OP(StringLessThan, "{a,bc},{ab,c}",  "0");
   TEST_OP(StringLessThan, "{,abc},{a,b,c}", "0");
}

static void TestStringLessThanOrEqualTo()
{
   TEST_OP(StringLessThanOrEqualTo, "",              "");
   TEST_OP(StringLessThanOrEqualTo, "marker",        "marker");
   TEST_OP(StringLessThanOrEqualTo, "marker,marker", "marker,marker");
   TEST_OP(StringLessThanOrEqualTo, "marker,nan",    "marker,nan");

   TEST_OP(StringLessThanOrEqualTo, "c,c",            "1");
   TEST_OP(StringLessThanOrEqualTo, "cc,c",           "0");
   TEST_OP(StringLessThanOrEqualTo, "c,cc",           "1");
   TEST_OP(StringLessThanOrEqualTo, ",",              "1");
   TEST_OP(StringLessThanOrEqualTo, ",c",             "1");
   TEST_OP(StringLessThanOrEqualTo, "c,",             "0");
   TEST_OP(StringLessThanOrEqualTo, "c,b",            "0");
   TEST_OP(StringLessThanOrEqualTo, "c,d",            "1");
   TEST_OP(StringLessThanOrEqualTo, "b,c",            "1");
   TEST_OP(StringLessThanOrEqualTo, "d,c",            "0");
   TEST_OP(StringLessThanOrEqualTo, "c,{c}",          "1");
   TEST_OP(StringLessThanOrEqualTo, "cc,{c,c}",       "1");
   TEST_OP(StringLessThanOrEqualTo, "cc,{c,d}",       "1");
   TEST_OP(StringLessThanOrEqualTo, "cc,{c,b}",       "0");
   TEST_OP(StringLessThanOrEqualTo, "{c,c},cc",       "1");
   TEST_OP(StringLessThanOrEqualTo, "{c,d},cc",       "0");
   TEST_OP(StringLessThanOrEqualTo, "{c,b},cc",       "1");
   TEST_OP(StringLessThanOrEqualTo, "{a,bc},{ab,c}",  "1");
   TEST_OP(StringLessThanOrEqualTo, "{,abc},{a,b,c}", "1");
}

static void TestStringGreaterThan()
{
   TEST_OP(StringGreaterThan, "",              "");
   TEST_OP(StringGreaterThan, "marker",        "marker");
   TEST_OP(StringGreaterThan, "marker,marker", "marker,marker");
   TEST_OP(StringGreaterThan, "marker,nan",    "marker,nan");

   TEST_OP(StringGreaterThan, "c,c",            "0");
   TEST_OP(StringGreaterThan, "cc,c",           "1");
   TEST_OP(StringGreaterThan, "c,cc",           "0");
   TEST_OP(StringGreaterThan, ",",              "0");
   TEST_OP(StringGreaterThan, ",c",             "0");
   TEST_OP(StringGreaterThan, "c,",             "1");
   TEST_OP(StringGreaterThan, "c,b",            "1");
   TEST_OP(StringGreaterThan, "c,d",            "0");
   TEST_OP(StringGreaterThan, "b,c",            "0");
   TEST_OP(StringGreaterThan, "d,c",            "1");
   TEST_OP(StringGreaterThan, "c,{c}",          "0");
   TEST_OP(StringGreaterThan, "cc,{c,c}",       "0");
   TEST_OP(StringGreaterThan, "cc,{c,d}",       "0");
   TEST_OP(StringGreaterThan, "cc,{c,b}",       "1");
   TEST_OP(StringGreaterThan, "{c,c},cc",       "0");
   TEST_OP(StringGreaterThan, "{c,d},cc",       "1");
   TEST_OP(StringGreaterThan, "{c,b},cc",       "0");
   TEST_OP(StringGreaterThan, "{a,bc},{ab,c}",  "0");
   TEST_OP(StringGreaterThan, "{,abc},{a,b,c}", "0");
}

static void TestStringGreaterThanOrEqualTo()
{
   TEST_OP(StringGreaterThanOrEqualTo, "",              "");
   TEST_OP(StringGreaterThanOrEqualTo, "marker",        "marker");
   TEST_OP(StringGreaterThanOrEqualTo, "marker,marker", "marker,marker");
   TEST_OP(StringGreaterThanOrEqualTo, "marker,nan",    "marker,nan");

   TEST_OP(StringGreaterThanOrEqualTo, "c,c",            "1");
   TEST_OP(StringGreaterThanOrEqualTo, "cc,c",           "1");
   TEST_OP(StringGreaterThanOrEqualTo, "c,cc",           "0");
   TEST_OP(StringGreaterThanOrEqualTo, ",",              "1");
   TEST_OP(StringGreaterThanOrEqualTo, ",c",             "0");
   TEST_OP(StringGreaterThanOrEqualTo, "c,",             "1");
   TEST_OP(StringGreaterThanOrEqualTo, "c,b",            "1");
   TEST_OP(StringGreaterThanOrEqualTo, "c,d",            "0");
   TEST_OP(StringGreaterThanOrEqualTo, "b,c",            "0");
   TEST_OP(StringGreaterThanOrEqualTo, "d,c",            "1");
   TEST_OP(StringGreaterThanOrEqualTo, "c,{c}",          "1");
   TEST_OP(StringGreaterThanOrEqualTo, "cc,{c,c}",       "1");
   TEST_OP(StringGreaterThanOrEqualTo, "cc,{c,d}",       "0");
   TEST_OP(StringGreaterThanOrEqualTo, "cc,{c,b}",       "1");
   TEST_OP(StringGreaterThanOrEqualTo, "{c,c},cc",       "1");
   TEST_OP(StringGreaterThanOrEqualTo, "{c,d},cc",       "1");
   TEST_OP(StringGreaterThanOrEqualTo, "{c,b},cc",       "0");
   TEST_OP(StringGreaterThanOrEqualTo, "{a,bc},{ab,c}",  "1");
   TEST_OP(StringGreaterThanOrEqualTo, "{,abc},{a,b,c}", "1");
}

static void TestStringEqualTo()
{
   TEST_OP(StringEqualTo, "",              "");
   TEST_OP(StringEqualTo, "marker",        "marker");
   TEST_OP(StringEqualTo, "marker,marker", "marker,marker");
   TEST_OP(StringEqualTo, "marker,nan",    "marker,nan");

   TEST_OP(StringEqualTo, "c,c",            "1");
   TEST_OP(StringEqualTo, "cc,c",           "0");
   TEST_OP(StringEqualTo, "c,cc",           "0");
   TEST_OP(StringEqualTo, ",",              "1");
   TEST_OP(StringEqualTo, ",c",             "0");
   TEST_OP(StringEqualTo, "c,",             "0");
   TEST_OP(StringEqualTo, "c,b",            "0");
   TEST_OP(StringEqualTo, "c,d",            "0");
   TEST_OP(StringEqualTo, "b,c",            "0");
   TEST_OP(StringEqualTo, "d,c",            "0");
   TEST_OP(StringEqualTo, "c,{c}",          "1");
   TEST_OP(StringEqualTo, "cc,{c,c}",       "1");
   TEST_OP(StringEqualTo, "cc,{c,d}",       "0");
   TEST_OP(StringEqualTo, "cc,{c,b}",       "0");
   TEST_OP(StringEqualTo, "{c,c},cc",       "1");
   TEST_OP(StringEqualTo, "{c,d},cc",       "0");
   TEST_OP(StringEqualTo, "{c,b},cc",       "0");
   TEST_OP(StringEqualTo, "{a,bc},{ab,c}",  "1");
   TEST_OP(StringEqualTo, "{,abc},{a,b,c}", "1");
}

static void TestStringNotEqualTo()
{
   TEST_OP(StringNotEqualTo, "",              "");
   TEST_OP(StringNotEqualTo, "marker",        "marker");
   TEST_OP(StringNotEqualTo, "marker,marker", "marker,marker");
   TEST_OP(StringNotEqualTo, "marker,nan",    "marker,nan");

   TEST_OP(StringNotEqualTo, "c,c",            "0");
   TEST_OP(StringNotEqualTo, "cc,c",           "1");
   TEST_OP(StringNotEqualTo, "c,cc",           "1");
   TEST_OP(StringNotEqualTo, ",",              "0");
   TEST_OP(StringNotEqualTo, ",c",             "1");
   TEST_OP(StringNotEqualTo, "c,",             "1");
   TEST_OP(StringNotEqualTo, "c,b",            "1");
   TEST_OP(StringNotEqualTo, "c,d",            "1");
   TEST_OP(StringNotEqualTo, "b,c",            "1");
   TEST_OP(StringNotEqualTo, "d,c",            "1");
   TEST_OP(StringNotEqualTo, "c,{c}",          "0");
   TEST_OP(StringNotEqualTo, "cc,{c,c}",       "0");
   TEST_OP(StringNotEqualTo, "cc,{c,d}",       "1");
   TEST_OP(StringNotEqualTo, "cc,{c,b}",       "1");
   TEST_OP(StringNotEqualTo, "{c,c},cc",       "0");
   TEST_OP(StringNotEqualTo, "{c,d},cc",       "1");
   TEST_OP(StringNotEqualTo, "{c,b},cc",       "1");
   TEST_OP(StringNotEqualTo, "{a,bc},{ab,c}",  "0");
   TEST_OP(StringNotEqualTo, "{,abc},{a,b,c}", "0");
}

// Most of the numeric tests are rather thin, since we mostly just
// want to verify how the functions interact with the stack.  More
// tests on the numeric operations can be found in number_test.cc.
static void TestNumberAdd()
{
   TEST_OP(NumberAdd, "",          "");
   TEST_OP(NumberAdd, "1",         "1");
   TEST_OP(NumberAdd, "marker",    "marker");
   TEST_OP(NumberAdd, "marker,1",  "marker,1");
   TEST_OP(NumberAdd, "22/7,-3/2", "23/14");
   TEST_OP(NumberAdd, "{},-3/2",   "NaN");
   TEST_OP(NumberAdd, "22/7,{}",   "NaN");
}

static void TestNumberSub()
{
   TEST_OP(NumberSub, "",          "");
   TEST_OP(NumberSub, "1",         "1");
   TEST_OP(NumberSub, "marker",    "marker");
   TEST_OP(NumberSub, "marker,1",  "marker,1");
   TEST_OP(NumberSub, "22/7,-3/2", "65/14");
   TEST_OP(NumberSub, "{},-3/2",   "NaN");
   TEST_OP(NumberSub, "22/7,{}",   "NaN");
}

static void TestNumberMul()
{
   TEST_OP(NumberMul, "",          "");
   TEST_OP(NumberMul, "1",         "1");
   TEST_OP(NumberMul, "marker",    "marker");
   TEST_OP(NumberMul, "marker,1",  "marker,1");
   TEST_OP(NumberMul, "22/7,-3/2", "-33/7");
   TEST_OP(NumberMul, "{},-3/2",   "NaN");
   TEST_OP(NumberMul, "22/7,{}",   "NaN");
}

static void TestNumberDiv()
{
   TEST_OP(NumberDiv, "",          "");
   TEST_OP(NumberDiv, "1",         "1");
   TEST_OP(NumberDiv, "marker",    "marker");
   TEST_OP(NumberDiv, "marker,1",  "marker,1");
   TEST_OP(NumberDiv, "22/7,-3/2", "-44/21");
   TEST_OP(NumberDiv, "{},-3/2",   "NaN");
   TEST_OP(NumberDiv, "22/7,{}",   "NaN");
}

static void TestNumberIDiv()
{
   TEST_OP(NumberIDiv, "",          "");
   TEST_OP(NumberIDiv, "1",         "1");
   TEST_OP(NumberIDiv, "marker",    "marker");
   TEST_OP(NumberIDiv, "marker,1",  "marker,1");
   TEST_OP(NumberIDiv, "22/7,-3/2", "-2");
   TEST_OP(NumberIDiv, "{},-3/2",   "NaN");
   TEST_OP(NumberIDiv, "22/7,{}",   "NaN");
}

static void TestNumberMod()
{
   TEST_OP(NumberMod, "",          "");
   TEST_OP(NumberMod, "1",         "1");
   TEST_OP(NumberMod, "marker",    "marker");
   TEST_OP(NumberMod, "marker,1",  "marker,1");
   TEST_OP(NumberMod, "22/7,-3/2", "1/7");
   TEST_OP(NumberMod, "{},-3/2",   "NaN");
   TEST_OP(NumberMod, "22/7,{}",   "NaN");
}

static void TestNumberBitwiseLeftShift()
{
   TEST_OP(NumberBitwiseLeftShift, "",          "");
   TEST_OP(NumberBitwiseLeftShift, "1",         "1");
   TEST_OP(NumberBitwiseLeftShift, "marker",    "marker");
   TEST_OP(NumberBitwiseLeftShift, "marker,1",  "marker,1");
   TEST_OP(NumberBitwiseLeftShift, "0100,2",    "256");
   TEST_OP(NumberBitwiseLeftShift, "22/7,-3/2", "1");
   TEST_OP(NumberBitwiseLeftShift, "{},-3/2",   "NaN");
   TEST_OP(NumberBitwiseLeftShift, "22/7,{}",   "NaN");
}

static void TestNumberBitwiseRightShift()
{
   TEST_OP(NumberBitwiseRightShift, "",          "");
   TEST_OP(NumberBitwiseRightShift, "1",         "1");
   TEST_OP(NumberBitwiseRightShift, "marker",    "marker");
   TEST_OP(NumberBitwiseRightShift, "marker,1",  "marker,1");
   TEST_OP(NumberBitwiseRightShift, "0100,2",    "16");
   TEST_OP(NumberBitwiseRightShift, "22/7,-3/2", "6");
   TEST_OP(NumberBitwiseRightShift, "{},-3/2",   "NaN");
   TEST_OP(NumberBitwiseRightShift, "22/7,{}",   "NaN");
}

static void TestNumberBitwiseAnd()
{
   TEST_OP(NumberBitwiseAnd, "",          "");
   TEST_OP(NumberBitwiseAnd, "1",         "1");
   TEST_OP(NumberBitwiseAnd, "marker",    "marker");
   TEST_OP(NumberBitwiseAnd, "marker,1",  "marker,1");
   TEST_OP(NumberBitwiseAnd, "22/7,-3/2", "3");
   TEST_OP(NumberBitwiseAnd, "{},-3/2",   "NaN");
   TEST_OP(NumberBitwiseAnd, "22/7,{}",   "NaN");
}

static void TestNumberBitwiseOr()
{
   TEST_OP(NumberBitwiseOr, "",          "");
   TEST_OP(NumberBitwiseOr, "1",         "1");
   TEST_OP(NumberBitwiseOr, "marker",    "marker");
   TEST_OP(NumberBitwiseOr, "marker,1",  "marker,1");
   TEST_OP(NumberBitwiseOr, "22/7,-3/2", "-1");
   TEST_OP(NumberBitwiseOr, "{},-3/2",   "NaN");
   TEST_OP(NumberBitwiseOr, "22/7,{}",   "NaN");
}

static void TestNumberBitwiseXor()
{
   TEST_OP(NumberBitwiseXor, "",          "");
   TEST_OP(NumberBitwiseXor, "1",         "1");
   TEST_OP(NumberBitwiseXor, "marker",    "marker");
   TEST_OP(NumberBitwiseXor, "marker,1",  "marker,1");
   TEST_OP(NumberBitwiseXor, "22/7,-3/2", "-4");
   TEST_OP(NumberBitwiseXor, "{},-3/2",   "NaN");
   TEST_OP(NumberBitwiseXor, "22/7,{}",   "NaN");
}

static void TestNumberLessThan()
{
   TEST_OP(NumberLessThan, "",          "");
   TEST_OP(NumberLessThan, "1",         "1");
   TEST_OP(NumberLessThan, "marker",    "marker");
   TEST_OP(NumberLessThan, "marker,1",  "marker,1");
   TEST_OP(NumberLessThan, "22/7,-3/2", "0");
   TEST_OP(NumberLessThan, "{},-3/2",   "0");
   TEST_OP(NumberLessThan, "22/7,{}",   "0");
}

static void TestNumberLessThanOrEqualTo()
{
   TEST_OP(NumberLessThanOrEqualTo, "",          "");
   TEST_OP(NumberLessThanOrEqualTo, "1",         "1");
   TEST_OP(NumberLessThanOrEqualTo, "marker",    "marker");
   TEST_OP(NumberLessThanOrEqualTo, "marker,1",  "marker,1");
   TEST_OP(NumberLessThanOrEqualTo, "22/7,-3/2", "0");
   TEST_OP(NumberLessThanOrEqualTo, "{},-3/2",   "0");
   TEST_OP(NumberLessThanOrEqualTo, "22/7,{}",   "0");
}

static void TestNumberGreaterThan()
{
   TEST_OP(NumberGreaterThan, "",          "");
   TEST_OP(NumberGreaterThan, "1",         "1");
   TEST_OP(NumberGreaterThan, "marker",    "marker");
   TEST_OP(NumberGreaterThan, "marker,1",  "marker,1");
   TEST_OP(NumberGreaterThan, "22/7,-3/2", "1");
   TEST_OP(NumberGreaterThan, "{},-3/2",   "0");
   TEST_OP(NumberGreaterThan, "22/7,{}",   "0");
}

static void TestNumberGreaterThanOrEqualTo()
{
   TEST_OP(NumberGreaterThanOrEqualTo, "",          "");
   TEST_OP(NumberGreaterThanOrEqualTo, "1",         "1");
   TEST_OP(NumberGreaterThanOrEqualTo, "marker",    "marker");
   TEST_OP(NumberGreaterThanOrEqualTo, "marker,1",  "marker,1");
   TEST_OP(NumberGreaterThanOrEqualTo, "22/7,-3/2", "1");
   TEST_OP(NumberGreaterThanOrEqualTo, "{},-3/2",   "0");
   TEST_OP(NumberGreaterThanOrEqualTo, "22/7,{}",   "0");
}

static void TestNumberEqualTo()
{
   TEST_OP(NumberEqualTo, "",          "");
   TEST_OP(NumberEqualTo, "1",         "1");
   TEST_OP(NumberEqualTo, "marker",    "marker");
   TEST_OP(NumberEqualTo, "marker,1",  "marker,1");
   TEST_OP(NumberEqualTo, "22/7,-3/2", "0");
   TEST_OP(NumberEqualTo, "{},-3/2",   "0");
   TEST_OP(NumberEqualTo, "22/7,{}",   "0");
}

static void TestNumberNotEqualTo()
{
   TEST_OP(NumberNotEqualTo, "",          "");
   TEST_OP(NumberNotEqualTo, "1",         "1");
   TEST_OP(NumberNotEqualTo, "marker",    "marker");
   TEST_OP(NumberNotEqualTo, "marker,1",  "marker,1");
   TEST_OP(NumberNotEqualTo, "22/7,-3/2", "1");
   TEST_OP(NumberNotEqualTo, "{},-3/2",   "1");
   TEST_OP(NumberNotEqualTo, "22/7,{}",   "1");
}

static void TestNumberToBigEndianBytes()
{
   TEST_OP(NumberToBigEndianBytes, "",           "");
   TEST_OP(NumberToBigEndianBytes, "marker",     "marker");
   TEST_OP(NumberToBigEndianBytes, "{}",         "");
   TEST_OP(NumberToBigEndianBytes, "0x61626364", "abcd");
   TEST_OP(NumberToBigEndianBytes, "abcd",       "");
}

static void TestNumberToLittleEndianBytes()
{
   TEST_OP(NumberToLittleEndianBytes, "",           "");
   TEST_OP(NumberToLittleEndianBytes, "marker",     "marker");
   TEST_OP(NumberToLittleEndianBytes, "{}",         "");
   TEST_OP(NumberToLittleEndianBytes, "0x61626364", "dcba");
   TEST_OP(NumberToLittleEndianBytes, "abcd",       "");
}

static void TestNumberFromBigEndianBytes()
{
   TEST_OP(NumberFromBigEndianBytes, "",       "");
   TEST_OP(NumberFromBigEndianBytes, "marker", "marker");
   TEST_OP(NumberFromBigEndianBytes, "{}",     "NaN");
   TEST_OP(NumberFromBigEndianBytes,
           "0x61626364", Number("0x 3078 3631 3632 3633 3634").ToString());
   TEST_OP(NumberFromBigEndianBytes,
          "abcd", Number("0x 61 62 63 64").ToString());
}

static void TestNumberFromLittleEndianBytes()
{
   TEST_OP(NumberFromLittleEndianBytes, "",       "");
   TEST_OP(NumberFromLittleEndianBytes, "marker", "marker");
   TEST_OP(NumberFromLittleEndianBytes, "{}",     "NaN");
   TEST_OP(NumberFromLittleEndianBytes,
           "0x61626364", Number("0x 3436 3336 3236 3136 7830").ToString());
   TEST_OP(NumberFromLittleEndianBytes,
          "abcd", Number("0x 64 63 62 61").ToString());
}

static void TestNumberLimitPrecision()
{
   TEST_OP(NumberLimitPrecision, "",               "");
   TEST_OP(NumberLimitPrecision, "text",           "text");
   TEST_OP(NumberLimitPrecision, "{}",             "{}");
   TEST_OP(NumberLimitPrecision, "marker",         "marker");
   TEST_OP(NumberLimitPrecision, "marker,",        "marker,");
   TEST_OP(NumberLimitPrecision, "marker,text",    "marker,text");
   TEST_OP(NumberLimitPrecision, "marker,{}",      "marker,{}");
   TEST_OP(NumberLimitPrecision, "marker,marker",  "marker,marker");
   TEST_OP(NumberLimitPrecision, "marker,marker,", "marker,marker,");

   TEST_OP(NumberLimitPrecision, "21/40,2",           "1/2");
   TEST_OP(NumberLimitPrecision, "11/40,3",           "2/7");
   TEST_OP(NumberLimitPrecision, "-311/503,4",        "-8/13");
   TEST_OP(NumberLimitPrecision, "142857/1000000,32", "142857/1000000");
   TEST_OP(NumberLimitPrecision, "142857/1000000,16", "1/7");

   TEST_OP(NumberLimitPrecision, "NaN,7",        "NaN");
   TEST_OP(NumberLimitPrecision, "Infinity,7",   "Infinity");
   TEST_OP(NumberLimitPrecision, "-Infinity,7",  "-Infinity");
   TEST_OP(NumberLimitPrecision, "256,7",        "Infinity");
   TEST_OP(NumberLimitPrecision, "-256,7",       "-Infinity");

   TEST_OP(NumberLimitPrecision, "{},7", "{}");
   TEST_OP(NumberLimitPrecision, ",7",   "");
   TEST_OP(NumberLimitPrecision, "7,{}", "7");
   TEST_OP(NumberLimitPrecision, "7,0",  "7");
   TEST_OP(NumberLimitPrecision, "7,1",  "7");
   TEST_OP(NumberLimitPrecision, "7,-1", "7");
}

static void TestNumberFastLimitPrecision()
{
   TEST_OP(NumberFastLimitPrecision, "",        "");
   TEST_OP(NumberFastLimitPrecision, "text",    "text");
   TEST_OP(NumberFastLimitPrecision, "{}",      "{}");
   TEST_OP(NumberFastLimitPrecision, "marker",  "marker");
   TEST_OP(NumberFastLimitPrecision, "marker,", "marker,");

   TEST_OP(NumberFastLimitPrecision, "1/2", "1/2");
   TEST_OP(NumberFastLimitPrecision,
           "100000000000000000001/400000000000000000000", "1/4");
   TEST_OP(NumberFastLimitPrecision,
           "-100000000000000000001/800000000000000000000", "-1/8");
   TEST_OP(NumberFastLimitPrecision, "1e9999",    "Infinity");
   TEST_OP(NumberFastLimitPrecision, "-1e9999",   "-Infinity");
   TEST_OP(NumberFastLimitPrecision, "1e-9999",   "0");
   TEST_OP(NumberFastLimitPrecision, "Infinity",  "Infinity");
   TEST_OP(NumberFastLimitPrecision, "-Infinity", "-Infinity");
   TEST_OP(NumberFastLimitPrecision, "NaN",       "NaN");
}

#undef TEST_OP

static void TestDebugValue()
{
   RefValue value = Value::NewList();
   value->mutable_list()->push_back(Value::NewEmpty());
   value->mutable_list()->push_back(Value::NewList());
   value->mutable_list()->push_back(Value::NewMarker());
   value->mutable_list()->push_back(Value::NewScalar("1"));
   value->mutable_list()->push_back(Value::NewList());
   value->mutable_list()->back()->mutable_list()->push_back(
      Value::NewScalar(new Number("2/3")));
   value->mutable_list()->push_back(Value::NewScalar("\n"));

   std::ostringstream output;
   DebugValue(output, value);
   assert(output.str() == "{,{},(marker),1,{2/3},\\n}");
}

static bool TraceStep(Env *env, std::string_view expected_stack)
{
   if( env->instructions.empty() )
   {
      puts("End of instructions");
      return false;
   }

   Instruction &i = env->instructions.back();
   std::string input;
   if( i.IsNoun() )
   {
      input = i.value->AsString() + " (Noun)";
   }
   else
   {
      if( i.value->type() != Value::Type::List )
      {
         input = i.value->AsString() + " (Verb)";
      }
      else
      {
         assert(!(i.value->list().empty()));
         assert(i.index < static_cast<int>(i.value->list().size()));
         RefValue value = (*(i.value->mutable_list()))[i.index];
         input.append(value->AsString());
         input.append(IsApplyFunction(env, value) ? " (Verb)" : " (Noun)");
      }
   }

   Step(env);
   return CheckStack(env, input, expected_stack);
}

static void TestStep()
{
   // Initialize environment with input and output redirected to strings.
   std::istringstream input_stream("");
   std::ostringstream output_stream;
   Env env(&input_stream, &output_stream);
   env.builtins =
   {
      {"apply", Builtin::Apply},
      {"if-else-apply", Builtin::IfElseApply},
      {"add", Builtin::NumberAdd},
      {"set", Builtin::DictionarySet},
      {"pack", Builtin::ListPack},
      {"drop", Builtin::StackDrop},
   };

   // Initialize list of instructions to run.  This is defined in execution
   // order for convenience, so we will reverse the list before running.
   env.instructions =
   {
      /*  1 */ Instruction::Noun(Value::NewScalar("2")),
      /*  2 */ Instruction::Verb(Value::NewScalar("3")),
      /*  3 */ Instruction::Verb(Value::NewScalar("add")),

      /*  4 */ Instruction::Verb(Value::NewMarker()),
      /*  5 */ Instruction::Noun(Value::NewScalar("5")),
      /*  6 */ Instruction::Noun(Value::NewScalar("7")),
      /*  7 */ Instruction::Noun(Value::NewScalar("add")),
      /*  8 */ Instruction::Noun(Value::NewScalar("apply")),
      /*  9 */ Instruction::Verb(Value::NewScalar("pack")),
      /* 10 */ Instruction::Verb(Value::NewScalar("apply")),

      /* 16 */ Instruction::Noun(Value::NewScalar("add")),
      /* 17 */ Instruction::Noun(Value::NewScalar("plus")),
      /* 18 */ Instruction::Verb(Value::NewScalar("set")),
      /* 19 */ Instruction::Noun(Value::NewScalar("11")),
      /* 20 */ Instruction::Noun(Value::NewScalar("13")),
      /* 21 */ Instruction::Verb(Value::NewScalar("plus")),

      /* 22 */ Instruction::Noun(Value::NewScalar("loop1")),
      /* 23 */ Instruction::Noun(Value::NewScalar("loop2")),
      /* 24 */ Instruction::Verb(Value::NewScalar("set")),
      /* 25 */ Instruction::Noun(Value::NewScalar("loop2")),
      /* 26 */ Instruction::Noun(Value::NewScalar("loop1")),
      /* 27 */ Instruction::Verb(Value::NewScalar("set")),
      /* 28 */ Instruction::Verb(Value::NewScalar("loop1")),
      /* 29 */ Instruction::Verb(Value::NewScalar("loop2")),

      /* 30 */ Instruction::Noun(Value::NewScalar("inf")),
      /* 31 */ Instruction::Verb(Value::NewScalar("drop")),

      /* 32 */ Instruction::Noun(Value::NewScalar("alt_marker")),
      /* 33 */ Instruction::Verb(Value::NewScalar("set")),

      // {23,29,{{add,apply},apply},apply},x,set!,x!
      /* 34 */ Instruction::Verb(Value::NewMarker()),
      /* 35 */ Instruction::Noun(Value::NewScalar("23")),
      /* 36 */ Instruction::Noun(Value::NewScalar("29")),
      /* 37 */ Instruction::Verb(Value::NewMarker()),
      /* 38 */ Instruction::Verb(Value::NewScalar("alt_marker")),
      /* 39 */ Instruction::Noun(Value::NewScalar("add")),
      /* 40 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 41 */ Instruction::Verb(Value::NewScalar("pack")),
      /* 42 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 43 */ Instruction::Verb(Value::NewScalar("pack")),
      /* 44 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 45 */ Instruction::Verb(Value::NewScalar("pack")),

      /* 46 */ Instruction::Noun(Value::NewScalar("x")),
      /* 47 */ Instruction::Verb(Value::NewScalar("set")),

      /* 48 */ Instruction::Verb(Value::NewScalar("x")),

      /* 58 */ Instruction::Noun(Value::NewScalar("inf")),
      /* 59 */ Instruction::Verb(Value::NewScalar("drop")),
      /* 60 */ Instruction::Noun(Value::NewScalar("0")),
      /* 61 */ Instruction::Noun(Value::NewScalar("ignored")),
      /* 62 */ Instruction::Verb(Value::NewMarker()),
      /* 63 */ Instruction::Noun(Value::NewScalar("31")),
      /* 64 */ Instruction::Noun(Value::NewScalar("37")),
      /* 65 */ Instruction::Noun(Value::NewScalar("add")),
      /* 66 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 67 */ Instruction::Verb(Value::NewScalar("pack")),
      /* 68 */ Instruction::Verb(Value::NewScalar("if-else-apply")),
   };
   std::reverse(env.instructions.begin(), env.instructions.end());

   // Step through the instructions and check the stack after each step.
   assert(TraceStep(&env, "2"));
   assert(TraceStep(&env, "2,3"));
   assert(TraceStep(&env, "5"));
   assert(env.steps == 3);

   assert(TraceStep(&env, "5,marker"));
   assert(TraceStep(&env, "5,marker,5"));
   assert(TraceStep(&env, "5,marker,5,7"));
   assert(TraceStep(&env, "5,marker,5,7,add"));
   assert(TraceStep(&env, "5,marker,5,7,add,apply"));
   assert(TraceStep(&env, "5,{5,7,add,apply}"));
   assert(env.steps == 9);

   assert(TraceStep(&env, "5"));
   assert(CheckInstructions(&env, "5,7,add,apply!,..."));
   assert(env.steps == 10);

   assert(TraceStep(&env, "5,5"));
   assert(TraceStep(&env, "5,5,7"));
   assert(TraceStep(&env, "5,5,7,add"));
   assert(TraceStep(&env, "5,5,7"));
   assert(CheckInstructions(&env, "add!,..."));
   assert(TraceStep(&env, "5,12"));
   assert(env.steps == 15);

   assert(TraceStep(&env, "5,12,add"));
   assert(TraceStep(&env, "5,12,add,plus"));
   assert(TraceStep(&env, "5,12"));
   assert(TraceStep(&env, "5,12,11"));
   assert(TraceStep(&env, "5,12,11,13"));
   assert(TraceStep(&env, "5,12,24"));
   assert(env.steps == 21);

   assert(TraceStep(&env, "5,12,24,loop1"));
   assert(TraceStep(&env, "5,12,24,loop1,loop2"));
   assert(TraceStep(&env, "5,12,24"));
   assert(TraceStep(&env, "5,12,24,loop2"));
   assert(TraceStep(&env, "5,12,24,loop2,loop1"));
   assert(TraceStep(&env, "5,12,24"));
   assert(TraceStep(&env, "5,12,24,loop1"));
   assert(TraceStep(&env, "5,12,24,loop1,loop2"));
   assert(env.steps == 29);

   assert(TraceStep(&env, "5,12,24,loop1,loop2,inf"));
   assert(TraceStep(&env, ""));
   assert(env.steps == 31);

   assert(TraceStep(&env, "alt_marker"));
   assert(TraceStep(&env, ""));
   assert(env.steps == 33);

   assert(TraceStep(&env, "marker"));
   assert(TraceStep(&env, "marker,23"));
   assert(TraceStep(&env, "marker,23,29"));
   assert(TraceStep(&env, "marker,23,29,marker"));
   assert(TraceStep(&env, "marker,23,29,marker,marker"));
   assert(TraceStep(&env, "marker,23,29,marker,marker,add"));
   assert(TraceStep(&env, "marker,23,29,marker,marker,add,apply"));
   assert(TraceStep(&env, "marker,23,29,marker,{add,apply}"));
   assert(TraceStep(&env, "marker,23,29,marker,{add,apply},apply"));
   assert(TraceStep(&env, "marker,23,29,{{add,apply},apply}"));
   assert(TraceStep(&env, "marker,23,29,{{add,apply},apply},apply"));
   assert(TraceStep(&env, "{23,29,{{add,apply},apply},apply}"));
   assert(env.steps == 45);

   assert(TraceStep(&env, "{23,29,{{add,apply},apply},apply},x"));
   assert(TraceStep(&env, ""));
   assert(env.steps == 47);

   assert(TraceStep(&env, ""));
   assert(CheckInstructions(&env, "23,29,{{add,apply},apply},apply!,..."));
   assert(TraceStep(&env, "23"));
   assert(CheckInstructions(&env, "29,{{add,apply},apply},apply!,..."));
   assert(TraceStep(&env, "23,29"));
   assert(CheckInstructions(&env, "{{add,apply},apply},apply!,..."));
   assert(TraceStep(&env, "23,29,{{add,apply},apply}"));
   assert(CheckInstructions(&env, "apply!,..."));
   assert(TraceStep(&env, "23,29"));
   assert(CheckInstructions(&env, "{add,apply},apply!,..."));
   assert(TraceStep(&env, "23,29,{add,apply}"));
   assert(CheckInstructions(&env, "apply!,..."));
   assert(TraceStep(&env, "23,29"));
   assert(CheckInstructions(&env, "add,apply!,..."));
   assert(TraceStep(&env, "23,29,add"));
   assert(CheckInstructions(&env, "apply!,..."));
   assert(TraceStep(&env, "23,29"));
   assert(CheckInstructions(&env, "add!,..."));
   assert(TraceStep(&env, "52"));
   assert(env.steps == 57);

   assert(TraceStep(&env, "52,inf"));
   assert(TraceStep(&env, ""));
   assert(TraceStep(&env, "0"));
   assert(TraceStep(&env, "0,ignored"));
   assert(TraceStep(&env, "0,ignored,marker"));
   assert(TraceStep(&env, "0,ignored,marker,31"));
   assert(TraceStep(&env, "0,ignored,marker,31,37"));
   assert(TraceStep(&env, "0,ignored,marker,31,37,add"));
   assert(TraceStep(&env, "0,ignored,marker,31,37,add,apply"));
   assert(TraceStep(&env, "0,ignored,{31,37,add,apply}"));
   assert(CheckInstructions(&env, "if-else-apply!,..."));
   assert(TraceStep(&env, ""));
   assert(CheckInstructions(&env, "31,37,add,apply!,..."));
   assert(env.steps == 68);

   assert(TraceStep(&env, "31"));
   assert(TraceStep(&env, "31,37"));
   assert(TraceStep(&env, "31,37,add"));
   assert(CheckInstructions(&env, "apply!,..."));
   assert(TraceStep(&env, "31,37"));
   assert(CheckInstructions(&env, "add!,..."));
   assert(TraceStep(&env, "68"));
   assert(env.steps == 73);
}

static bool TracePreviewStep(Env *env,
                             std::ostringstream *output,
                             std::string_view expected_stack,
                             std::string_view expected_output)
{
   if( env->instructions.empty() )
   {
      puts("End of instructions");
      return false;
   }

   PreviewStep(env);

   // Output must start with step counter.
   const std::string prefix = std::to_string(env->steps);
   if( output->str().substr(0, prefix.size()) != prefix )
   {
      puts("Missing step counter");
      return false;
   }

   const bool status = TraceStep(env, expected_stack);
   ReviewStep(env);

   // Look for expected substring.
   if( output->str().find(expected_output) == std::string::npos )
   {
      puts("Missing expected output");
      return false;
   }

   // Clear output before returning.
   output->str("");
   return status;
}

static void TestPreviewStep()
{
   // Initialize environment with input and output redirected to strings.
   std::istringstream input_stream("");
   std::ostringstream output_stream;
   Env env(&input_stream, &output_stream);
   env.builtins =
   {
      {"add", Builtin::NumberAdd},
      {"set", Builtin::DictionarySet},
      {"pack", Builtin::ListPack},
      {"drop", Builtin::StackDrop},
      {"apply", Builtin::Apply},
   };

   // Initialize list of instructions to run.  This is defined in execution
   // order for convenience, so we will reverse the list before running.
   env.instructions =
   {
      /*  1 */ Instruction::Noun(Value::NewScalar("loop1")),
      /*  2 */ Instruction::Noun(Value::NewScalar("loop2")),
      /*  3 */ Instruction::Verb(Value::NewScalar("set")),
      /*  4 */ Instruction::Noun(Value::NewScalar("loop2")),
      /*  5 */ Instruction::Noun(Value::NewScalar("loop1")),
      /*  6 */ Instruction::Verb(Value::NewScalar("set")),
      /*  7 */ Instruction::Verb(Value::NewScalar("loop1")),
      /*  8 */ Instruction::Noun(Value::NewScalar("inf")),
      /*  9 */ Instruction::Verb(Value::NewScalar("drop")),

      /* 10 */ Instruction::Noun(Value::NewScalar("set")),
      /* 11 */ Instruction::Noun(Value::NewScalar("alternative_set")),
      /* 12 */ Instruction::Verb(Value::NewScalar("set")),
      /* 13 */ Instruction::Noun(Value::NewScalar("value")),
      /* 14 */ Instruction::Noun(Value::NewScalar("key")),
      /* 15 */ Instruction::Verb(Value::NewScalar("alternative_set")),

      /* 16 */ Instruction::Noun(Value::NewMarker()),
      /* 17 */ Instruction::Verb(Value::NewScalar("marker_alias")),
      /* 18 */ Instruction::Verb(Value::NewScalar("set")),
      /* 19 */ Instruction::Verb(Value::NewScalar("marker_alias")),
      /* 20 */ Instruction::Noun(Value::NewScalar("key")),
      /* 21 */ Instruction::Verb(Value::NewScalar("key")),
      /* 22 */ Instruction::Verb(Value::NewScalar("pack")),
      /* 23 */ Instruction::Verb(Value::NewMarker()),

      /* 24 */ Instruction::Noun(Value::NewScalar("inf")),
      /* 25 */ Instruction::Verb(Value::NewScalar("drop")),
      /* 26 */ Instruction::Noun(Value::NewScalar("1")),
      /* 27 */ Instruction::Noun(Value::NewScalar("2")),
      /* 28 */ Instruction::Verb(Value::NewScalar("set")),
      /* 29 */ Instruction::Noun(Value::NewScalar("2")),
      /* 30 */ Instruction::Verb(Value::NewScalar("apply")),
      /* 32 */ Instruction::Verb(Value::NewScalar("2")),

      /* 33 */ Instruction::Noun(Value::NewScalar("3")),
      /* 34 */ Instruction::Verb(Value::NewScalar("apply")),
      /* 36 */ Instruction::Verb(Value::NewScalar("3")),

      /* 36 */ Instruction::Noun(Value::NewScalar("2")),
      /* 37 */ Instruction::Verb(Value::NewScalar("2")),
      /* 38 */ Instruction::Verb(Value::NewScalar("add")),
   };
   std::reverse(env.instructions.begin(), env.instructions.end());

   assert(TracePreviewStep(&env, &output_stream, "loop1", ""));
   assert(TracePreviewStep(&env, &output_stream, "loop1,loop2", ""));
   assert(TracePreviewStep(&env, &output_stream, "", "DictionarySet"));
   assert(TracePreviewStep(&env, &output_stream, "loop2", ""));
   assert(TracePreviewStep(&env, &output_stream, "loop2,loop1", ""));
   assert(TracePreviewStep(&env, &output_stream, "", "DictionarySet"));
   assert(TracePreviewStep(&env, &output_stream, "loop1", ""));
   assert(TracePreviewStep(&env, &output_stream, "loop1,inf", ""));
   assert(TracePreviewStep(&env, &output_stream, "", "StackDrop"));
   assert(env.steps == 9);

   assert(TracePreviewStep(&env, &output_stream, "set", ""));
   assert(TracePreviewStep(&env, &output_stream, "set,alternative_set", ""));
   assert(TracePreviewStep(&env, &output_stream, "", "DictionarySet"));
   assert(TracePreviewStep(&env, &output_stream, "value", ""));
   assert(TracePreviewStep(&env, &output_stream, "value,key", ""));
   assert(TracePreviewStep(&env, &output_stream, "", "DictionarySet"));
   assert(env.steps == 15);

   assert(TracePreviewStep(&env, &output_stream, "marker", ""));
   assert(TracePreviewStep(&env, &output_stream, "marker,marker_alias", ""));
   assert(TracePreviewStep(&env, &output_stream, "", "DictionarySet"));
   assert(TracePreviewStep(&env, &output_stream, "marker", "marker"));
   assert(TracePreviewStep(&env, &output_stream, "marker,key", ""));
   assert(TracePreviewStep(&env, &output_stream, "marker,key,value", "->"));
   assert(TracePreviewStep(&env, &output_stream, "{key,value}", "ListPack"));
   assert(TracePreviewStep(&env, &output_stream, "{key,value},marker", ""));
   assert(env.steps == 23);

   assert(TracePreviewStep(&env, &output_stream, "{key,value},marker,inf", ""));
   assert(TracePreviewStep(&env, &output_stream, "", ""));
   assert(TracePreviewStep(&env, &output_stream, "1", ""));
   assert(TracePreviewStep(&env, &output_stream, "1,2", ""));
   assert(TracePreviewStep(&env, &output_stream, "", ""));
   assert(TracePreviewStep(&env, &output_stream, "2", ""));
   assert(TracePreviewStep(&env, &output_stream, "", ""));
   assert(TracePreviewStep(&env, &output_stream, "1", ""));
   assert(TracePreviewStep(&env, &output_stream, "1,1", ""));
   assert(env.steps == 32);

   assert(TracePreviewStep(&env, &output_stream, "1,1,3", ""));
   assert(TracePreviewStep(&env, &output_stream, "1,1", ""));
   assert(TracePreviewStep(&env, &output_stream, "1,1,3", ""));
   assert(TracePreviewStep(&env, &output_stream, "1,1,3,3", ""));
   assert(env.steps == 36);

   assert(TracePreviewStep(&env, &output_stream, "1,1,3,3,2", ""));
   assert(TracePreviewStep(&env, &output_stream, "1,1,3,3,2,1", "[2]->[1]"));
   assert(TracePreviewStep(&env, &output_stream, "1,1,3,3,3", "=[3]"));
   assert(env.steps == 39);
}

static void TestNestedFunctions()
{
   std::istringstream input_stream("");
   std::ostringstream output_stream;
   Env env(&input_stream, &output_stream);
   env.builtins =
   {
      {"begin", Builtin::Marker},
      {"end", Builtin::ListPack},
      {"apply", Builtin::Apply},
      {"set", Builtin::DictionarySet},
   };

   // Initialize list of instructions to run.  This is defined in execution
   // order for convenience, so we will reverse the list before running.
   env.instructions =
   {
      /*  1 */ Instruction::Verb(Value::NewScalar("begin")),
      /*  2 */ Instruction::Verb(Value::NewScalar("end")),
      /*  3 */ Instruction::Noun(Value::NewScalar("f0")),
      /*  4 */ Instruction::Verb(Value::NewScalar("set")),

      /*  5 */ Instruction::Verb(Value::NewScalar("begin")),
      /*  6 */ Instruction::Noun(Value::NewScalar("A")),
      /*  7 */ Instruction::Verb(Value::NewScalar("end")),
      /*  8 */ Instruction::Noun(Value::NewScalar("f1")),
      /*  9 */ Instruction::Verb(Value::NewScalar("set")),

      /* 10 */ Instruction::Verb(Value::NewScalar("begin")),
      /* 11 */ Instruction::Noun(Value::NewScalar("B")),
      /* 12 */ Instruction::Noun(Value::NewScalar("C")),
      /* 13 */ Instruction::Verb(Value::NewScalar("end")),
      /* 14 */ Instruction::Noun(Value::NewScalar("f2")),
      /* 15 */ Instruction::Verb(Value::NewScalar("set")),

      /* 16 */ Instruction::Verb(Value::NewScalar("begin")),
      /* 17 */ Instruction::Noun(Value::NewScalar("f0")),
      /* 18 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 19 */ Instruction::Verb(Value::NewScalar("end")),
      /* 20 */ Instruction::Noun(Value::NewScalar("f3")),
      /* 21 */ Instruction::Verb(Value::NewScalar("set")),

      /* 22 */ Instruction::Verb(Value::NewScalar("begin")),
      /* 23 */ Instruction::Noun(Value::NewScalar("f1")),
      /* 24 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 25 */ Instruction::Noun(Value::NewScalar("f2")),
      /* 26 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 27 */ Instruction::Verb(Value::NewScalar("end")),
      /* 28 */ Instruction::Noun(Value::NewScalar("f4")),
      /* 29 */ Instruction::Verb(Value::NewScalar("set")),

      /* 30 */ Instruction::Verb(Value::NewScalar("begin")),
      /* 31 */ Instruction::Noun(Value::NewScalar("f0")),
      /* 32 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 33 */ Instruction::Noun(Value::NewScalar("f1")),
      /* 34 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 35 */ Instruction::Noun(Value::NewScalar("f2")),
      /* 36 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 37 */ Instruction::Noun(Value::NewScalar("f3")),
      /* 38 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 39 */ Instruction::Noun(Value::NewScalar("f4")),
      /* 40 */ Instruction::Noun(Value::NewScalar("apply")),
      /* 41 */ Instruction::Verb(Value::NewScalar("end")),
      /* 42 */ Instruction::Noun(Value::NewScalar("f5")),
      /* 43 */ Instruction::Verb(Value::NewScalar("set")),

      /* 44 */ Instruction::Noun(Value::NewScalar("f5")),
      /* 45 */ Instruction::Noun(Value::NewScalar("f6")),
      /* 46 */ Instruction::Verb(Value::NewScalar("set")),

      /* 47 */ Instruction::Verb(Value::NewScalar("f6")),
   };
   std::reverse(env.instructions.begin(), env.instructions.end());

   for(int i = 0; i < 45; i++)
      Step(&env);
   assert(TracePreviewStep(&env, &output_stream, "", ""));
   assert(CheckInstructions(&env, "f6!"));
   assert(env.steps == 46);

   // Expected trace substrings.
   static constexpr const std::string_view kNoun = "  ";
   static constexpr const std::string_view kVerb = "* ";

   assert(TracePreviewStep(&env, &output_stream, "", kVerb));
   assert(CheckInstructions(
      &env, "f0,apply!,f1,apply!,f2,apply!,f3,apply!,f4,apply!"));

   assert(TracePreviewStep(&env, &output_stream, "f0", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "", kVerb));
   assert(CheckInstructions(&env, "f0!,f1,..."));
   assert(TracePreviewStep(&env, &output_stream, "", kVerb));
   assert(CheckInstructions(&env, "f1,apply!,f2,apply!,f3,apply!,f4,apply!"));

   assert(TracePreviewStep(&env, &output_stream, "f1", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "", kVerb));
   assert(CheckInstructions(&env, "f1!,f2,..."));
   assert(TracePreviewStep(&env, &output_stream, "", kVerb));
   assert(CheckInstructions(&env, "A,f2,..."));
   assert(TracePreviewStep(&env, &output_stream, "A", kNoun));
   assert(CheckInstructions(&env, "f2,apply!,f3,apply!,f4,apply!"));

   assert(TracePreviewStep(&env, &output_stream, "A,f2", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A", kVerb));
   assert(CheckInstructions(&env, "f2!,f3,..."));
   assert(TracePreviewStep(&env, &output_stream, "A", kVerb));
   assert(CheckInstructions(&env, "B,C,f3,..."));
   assert(TracePreviewStep(&env, &output_stream, "A,B", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kNoun));
   assert(CheckInstructions(&env, "f3,apply!,f4,apply!"));

   assert(TracePreviewStep(&env, &output_stream, "A,B,C,f3", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "f3!,f4,..."));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "f0,apply!,f4,..."));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C,f0", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "f0!,f4,..."));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "f4,apply!"));

   assert(TracePreviewStep(&env, &output_stream, "A,B,C,f4", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "f4!"));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "f1,apply!,f2,apply!"));

   assert(TracePreviewStep(&env, &output_stream, "A,B,C,f1", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "f1!,f2,apply!"));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C", kVerb));
   assert(CheckInstructions(&env, "A,f2,apply!"));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C,A", kNoun));
   assert(CheckInstructions(&env, "f2,apply!"));

   assert(TracePreviewStep(&env, &output_stream, "A,B,C,A,f2", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C,A", kVerb));
   assert(CheckInstructions(&env, "f2!"));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C,A", kVerb));
   assert(CheckInstructions(&env, "B,C"));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C,A,B", kNoun));
   assert(TracePreviewStep(&env, &output_stream, "A,B,C,A,B,C", kNoun));
   assert(CheckInstructions(&env, ""));
}

static void TestListToString()
{
   std::istringstream input_stream("");
   std::ostringstream output_stream;
   Env env(&input_stream, &output_stream);
   env.builtins =
   {
      {"begin", Builtin::Marker},
      {"end", Builtin::ListPack},
      {"append", Builtin::SeqAppend},
      {"get", Builtin::StackGet},
      {"roll", Builtin::StackRoll},
      {"drop", Builtin::StackDrop},
      {"pop", Builtin::StackPop},
      {"head", Builtin::SeqHead},
      {"tail", Builtin::SeqTail},
      {"sub", Builtin::SeqSub},
      {"chop", Builtin::SeqChop},
      {"rev", Builtin::SeqReverse},
   };

   env.instructions =
   {
      Instruction::Noun(Value::NewScalar("A=")),
      Instruction::Verb(Value::NewScalar("begin")),
      Instruction::Verb(Value::NewScalar("end")),
      Instruction::Verb(Value::NewScalar("append")),

      Instruction::Noun(Value::NewScalar("B=")),
      Instruction::Verb(Value::NewScalar("begin")),
      Instruction::Noun(Value::NewScalar("1")),
      Instruction::Noun(Value::NewScalar("2")),
      Instruction::Verb(Value::NewScalar("end")),
      Instruction::Verb(Value::NewScalar("append")),

      Instruction::Noun(Value::NewScalar("D=")),
      Instruction::Verb(Value::NewScalar("begin")),
      Instruction::Noun(Value::NewScalar("1")),
      Instruction::Verb(Value::NewScalar("begin")),
      Instruction::Noun(Value::NewScalar("2")),
      Instruction::Noun(Value::NewScalar("3")),
      Instruction::Verb(Value::NewScalar("end")),
      Instruction::Noun(Value::NewScalar("4")),
      Instruction::Verb(Value::NewScalar("begin")),
      Instruction::Noun(Value::NewScalar("5")),
      Instruction::Noun(Value::NewScalar("6")),
      Instruction::Verb(Value::NewScalar("begin")),
      Instruction::Noun(Value::NewScalar("7")),
      Instruction::Verb(Value::NewScalar("end")),
      Instruction::Verb(Value::NewScalar("end")),
      Instruction::Noun(Value::NewScalar("8")),
      Instruction::Verb(Value::NewScalar("end")),

      Instruction::Noun(Value::NewScalar("C=")),
      Instruction::Noun(Value::NewScalar("1")),
      Instruction::Verb(Value::NewScalar("get")),
      Instruction::Verb(Value::NewScalar("append")),

      Instruction::Noun(Value::NewScalar("3")),
      Instruction::Noun(Value::NewScalar("1")),
      Instruction::Verb(Value::NewScalar("roll")),
      Instruction::Noun(Value::NewScalar("9")),
      Instruction::Verb(Value::NewScalar("append")),
      Instruction::Verb(Value::NewScalar("append")),
   };

   static const char *kSequenceOperations[5] =
   {
      "head", "tail", "sub", "chop", "rev"
   };
   for(const char *op : kSequenceOperations)
   {
      env.instructions.push_back(Instruction::Noun(Value::NewScalar("inf")));
      env.instructions.push_back(Instruction::Verb(Value::NewScalar("drop")));
      env.instructions.push_back(Instruction::Noun(Value::NewScalar("E=")));
      env.instructions.push_back(Instruction::Verb(Value::NewScalar("begin")));
      env.instructions.push_back(Instruction::Noun(Value::NewScalar("1")));
      env.instructions.push_back(Instruction::Noun(Value::NewScalar("2")));
      env.instructions.push_back(Instruction::Noun(Value::NewScalar("3")));
      env.instructions.push_back(Instruction::Verb(Value::NewScalar("end")));
      env.instructions.push_back(Instruction::Noun(Value::NewScalar("F=")));
      env.instructions.push_back(Instruction::Noun(Value::NewScalar("1")));
      env.instructions.push_back(Instruction::Verb(Value::NewScalar("get")));
      env.instructions.push_back(Instruction::Verb(Value::NewScalar("append")));

      env.instructions.push_back(Instruction::Verb(Value::NewScalar("pop")));
      if( std::string_view(op) != "rev" )
         env.instructions.push_back(Instruction::Noun(Value::NewScalar("1")));
      env.instructions.push_back(Instruction::Verb(Value::NewScalar(op)));
      env.instructions.push_back(Instruction::Verb(Value::NewScalar("append")));
   }

   std::reverse(env.instructions.begin(), env.instructions.end());

   assert(TraceStep(&env, "A="));
   assert(TraceStep(&env, "A=,marker"));
   assert(TraceStep(&env, "A=,{}"));
   assert(TraceStep(&env, "A="));

   assert(TraceStep(&env, "A=,B="));
   assert(TraceStep(&env, "A=,B=,marker"));
   assert(TraceStep(&env, "A=,B=,marker,1"));
   assert(TraceStep(&env, "A=,B=,marker,1,2"));
   assert(TraceStep(&env, "A=,B=,{1,2}"));
   assert(TraceStep(&env, "A=,B=12"));

   assert(TraceStep(&env, "A=,B=12,D="));
   assert(TraceStep(&env, "A=,B=12,D=,marker"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,marker"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,marker,2"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,marker,2,3"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3}"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,marker"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,marker,5"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,marker,5,6"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,marker,5,6,marker"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,marker,5,6,marker,7"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,marker,5,6,{7}"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,{5,6,{7}}"));
   assert(TraceStep(&env, "A=,B=12,D=,marker,1,{2,3},4,{5,6,{7}},8"));
   assert(TraceStep(&env, "A=,B=12,D=,{1,{2,3},4,{5,6,{7}},8}"));

   assert(TraceStep(&env, "A=,B=12,D=,{1,{2,3},4,{5,6,{7}},8},C="));
   assert(TraceStep(&env, "A=,B=12,D=,{1,{2,3},4,{5,6,{7}},8},C=,1"));
   assert(TraceStep(&env,
                    "A=,B=12,D=,{1,{2,3},4,{5,6,{7}},8},"
                    "C=,{1,{2,3},4,{5,6,{7}},8}"));
   assert(TraceStep(&env, "A=,B=12,D=,{1,{2,3},4,{5,6,{7}},8},C=12345678"));

   assert(TraceStep(&env, "A=,B=12,D=,{1,{2,3},4,{5,6,{7}},8},C=12345678,3"));
   assert(TraceStep(&env, "A=,B=12,D=,{1,{2,3},4,{5,6,{7}},8},C=12345678,3,1"));
   assert(TraceStep(&env, "A=,B=12,C=12345678,D=,{1,{2,3},4,{5,6,{7}},8}"));
   assert(TraceStep(&env, "A=,B=12,C=12345678,D=,{1,{2,3},4,{5,6,{7}},8},9"));
   assert(TraceStep(&env, "A=,B=12,C=12345678,D=,{1,{2,3},4,{5,6,{7}},8,9}"));
   assert(TraceStep(&env, "A=,B=12,C=12345678,D=123456789"));

   auto common_check_steps = [&env]()
   {
      assert(TraceStep(&env, ""));
      assert(TraceStep(&env, "E="));
      assert(TraceStep(&env, "E=,marker"));
      assert(TraceStep(&env, "E=,marker,1"));
      assert(TraceStep(&env, "E=,marker,1,2"));
      assert(TraceStep(&env, "E=,marker,1,2,3"));
      assert(TraceStep(&env, "E=,{1,2,3}"));
      assert(TraceStep(&env, "E=,{1,2,3},F="));
      assert(TraceStep(&env, "E=,{1,2,3},F=,1"));
      assert(TraceStep(&env, "E=,{1,2,3},F=,{1,2,3}"));
      assert(TraceStep(&env, "E=,{1,2,3},F=123"));
      assert(TraceStep(&env, "E=,{1,2,3}"));
   };

   assert(TraceStep(&env, "A=,B=12,C=12345678,D=123456789,inf"));
   common_check_steps();
   assert(TraceStep(&env, "E=,{1,2,3},1"));
   assert(TraceStep(&env, "E=,{1}"));
   assert(TraceStep(&env, "E=1"));

   assert(TraceStep(&env, "E=1,inf"));
   common_check_steps();
   assert(TraceStep(&env, "E=,{1,2,3},1"));
   assert(TraceStep(&env, "E=,{3}"));
   assert(TraceStep(&env, "E=3"));

   assert(TraceStep(&env, "E=3,inf"));
   common_check_steps();
   assert(TraceStep(&env, "E=,{1,2,3},1"));
   assert(TraceStep(&env, "E=,{2,3}"));
   assert(TraceStep(&env, "E=23"));

   assert(TraceStep(&env, "E=23,inf"));
   common_check_steps();
   assert(TraceStep(&env, "E=,{1,2,3},1"));
   assert(TraceStep(&env, "E=,{1,2}"));
   assert(TraceStep(&env, "E=12"));

   assert(TraceStep(&env, "E=12,inf"));
   common_check_steps();
   assert(TraceStep(&env, "E=,{3,2,1}"));
   assert(TraceStep(&env, "E=321"));
}

}  // namespace
}  // namespace stutter

int main()
{
   stutter::TestTest();
   stutter::TestNoOp();
   stutter::TestApply();
   stutter::TestInputByte();
   stutter::TestInputLine();
   stutter::TestOutput();
   stutter::TestIfElse();
   stutter::TestIfElseApply();
   stutter::TestTypeCheckScalar();
   stutter::TestTypeCheckList();
   stutter::TestTypeCheckMarker();
   stutter::TestDebugSourceLocation();
   stutter::TestDebugStepCounter();
   stutter::TestMarker();
   stutter::TestListPack();
   stutter::TestListUnpack();
   stutter::TestDictionaryGet();
   stutter::TestDictionarySet();
   stutter::TestSeqHead();
   stutter::TestSeqTail();
   stutter::TestSeqSub();
   stutter::TestSeqChop();
   stutter::TestSeqReverse();
   stutter::TestSeqAppend();
   stutter::TestSeqElement();
   stutter::TestSeqSize();
   stutter::TestStackDup();
   stutter::TestStackPop();
   stutter::TestStackCopy();
   stutter::TestStackDrop();
   stutter::TestStackSwap();
   stutter::TestStackGet();
   stutter::TestStackSet();
   stutter::TestStackPeek();
   stutter::TestStackPoke();
   stutter::TestStackSize();
   stutter::TestStackFullSize();
   stutter::TestStackRoll();
   stutter::TestStringLessThan();
   stutter::TestStringLessThanOrEqualTo();
   stutter::TestStringGreaterThan();
   stutter::TestStringGreaterThanOrEqualTo();
   stutter::TestStringEqualTo();
   stutter::TestStringNotEqualTo();
   stutter::TestNumberAdd();
   stutter::TestNumberSub();
   stutter::TestNumberMul();
   stutter::TestNumberDiv();
   stutter::TestNumberIDiv();
   stutter::TestNumberMod();
   stutter::TestNumberBitwiseLeftShift();
   stutter::TestNumberBitwiseRightShift();
   stutter::TestNumberBitwiseAnd();
   stutter::TestNumberBitwiseOr();
   stutter::TestNumberBitwiseXor();
   stutter::TestNumberLessThan();
   stutter::TestNumberLessThanOrEqualTo();
   stutter::TestNumberGreaterThan();
   stutter::TestNumberGreaterThanOrEqualTo();
   stutter::TestNumberEqualTo();
   stutter::TestNumberNotEqualTo();
   stutter::TestNumberToBigEndianBytes();
   stutter::TestNumberToLittleEndianBytes();
   stutter::TestNumberFromBigEndianBytes();
   stutter::TestNumberFromLittleEndianBytes();
   stutter::TestNumberLimitPrecision();
   stutter::TestNumberFastLimitPrecision();
   stutter::TestDebugValue();
   stutter::TestStep();
   stutter::TestPreviewStep();
   stutter::TestNestedFunctions();
   stutter::TestListToString();
   return 0;
}

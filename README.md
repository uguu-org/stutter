# Stutter

Stutter is a programming language founded on the principle that anything important is worth saying twice, and anything unimportant is not worth saying at all.  Stutter acts on repetition and quietly ignores individuality.  Stutter mixes well with random data.

Stutter got honorable mention in [2026 Obfuscated Programming Language Design Contest](https://github.com/yhara/nandoku).

## Examples

A simple "hello world" program looks like this:

```
Hello world!Hello world!1010"""
```

+ `Hello world!` text is obviously an important part of the program, and it's repeated here in accordance with Stutter principles.  Note that `Hello world!` can be replaced by any arbitrary sequence of bytes as long as it doesn't contain a newline.[^1]  After consuming this token, `Hello world!` is added to the stack.[^2]
+ `10` is the ASCII code for newline (line feed).
+ `"` converts numeric code at top of stack to string, so now the stack contains `Hello world!` followed by newline.
+ This program doesn't use any explicit output functions.  Instead, since most programs are meant to output something, Stutter will automatically print everything that remains on the stack when it's done parsing and executing all input tokens.[^3]

A FizzBuzz program takes a bit more code:

```
{{{FizzFizz00OO))!!}}}22))) Push fizż to stack.
{{{BuzzBuzz00OO))!!}}}44))) Push buzż to stack.
{{{11((!!33%%!!;;22?!?!!!}}}77))) Test for division by 3.
{{{11((!!55%%!!;;44?!?!!!}}}88))) Test for division by 5.
{{{11((!!}}}99))) Push counter to stack.
{{{
11OO))!!77!!88!!OO((!!99;;?!?!!! Push words or counter to stack.
1010""" Push newline to stack.
11((!!11++!!11))!! Increment counter.
11((!!100100>>!!;;66?!?!!! Recurse until limit.
}}}
66)))666 Start loöp.
```

+ Some inline comments are written to the side.  Stutter doesn't have any special syntax for comments, we can just write the comments wherever we like.  But note that we have added some fake accents to avoid duplicate letters.[^4]
+ This code works by defining various basic blocks as lists, which are conditionally applied later.  We have defined the lists with the names `2`, `4`, `7`, `8`, `9`, and `6`, because we can.  Stutter doesn't balk at the idea of redefining numeric constants if that's what you want to do.
+ FizzBuzz programs generally have a loop counter, so we have got one as well, and it's literally `1`.  For the first time through the loop, we lookup the definition of `1` and didn't find one, so it evaluates to the default value of `1`.  At the end of the loop, we increment `1` and redefine `1` with the new value.  We are able to do this because Stutter has clear syntax differentiating identifiers and the values they represent.

Additional examples are available in the `examples` subdirectory.  Stutter programs use the extension `.txt.txt`.

+ `hello_world.txt.txt`, `fizzbuzz.txt.txt`: same as the example programs above.
+ `cat.txt.txt`: Copy input bytes to output, demonstrating simple IO and Unicode variables.
+ `sort.txt.txt`: Sort input lines to output, demonstrating recursion and Unicode variables
+ `encode.txt.txt`: Encode input text as Stutter program, demonstrating string encoding and variable-less style.
+ `primes.txt.txt`: Sieve of Eratosthenes, demonstrating bitwise operation and colored variables.
+ `mandelbrot.txt.txt`: Draw Mandelbrot set in ASCII art, demonstrating numeric precision control.
+ `quine.txt.txt`: A program that outputs its own source code.  A shorter quine at around 74 bytes is possible, but it's intentionally left as an exercise for the reader.
+ `quine.txt`: A [Fluent](#fluent) program to generate `quine.txt.txt`.
+ `nyaruko.txt.txt.jpg`: Stutter program embedded inside JPEG, demonstrating that Stutter mixes well with random data.
+ `mod_jpeg.txt.txt`: Tool used to produce `nyaruko.txt.txt.jpg`.
+ `bf.txt.txt`: BF interpreter.
+ `hello_world.bf.txt.txt`, `rot13.bf.txt.txt`: Sample polyglot Stutter and BF programs.

## How to run

```
make
./stutter hello_world.txt.txt
```

Try `./stutter -help` to see more options (see [running the interpreter](#running-the-interpreter)).

## Language summary

Stutter syntax is based on repetition (see [syntax details](#syntax-details)):

+ A string repeated twice is called a "noun".
+ A string repeated three times is called a "verb".

Execution follows these steps (see [execution details](#execution-details)):

+ Nouns are pushed to the stack.
+ Verbs are recursively resolved using a dictionary, and the resolved value is handled in one of three ways:
  - [Builtins](#builtins) are executed according to predefined implementation, consuming stack values as input and push results back to the stack.
  - Lists are expanded to individual elements, with [apply](#apply) values converted from nouns to verbs.
  - Anything else are pushed to the stack.

Stutter's very generous syntax allows all valid and invalid characters to be used in the code.  This makes it easy to embed binary data in Stutter code, and also to embed Stutter code in other files.

## Types

Stutter holds three types of values (see [type details](#type-details)):

+ **Scalar**: An arbitrary sequence of bytes.  All input tokens start out as scalars.
+ **List**: An ordered list of scalars and lists, but never contain markers.
+ **Marker**: A special value that is neither a scalar nor a list.

Type conversion happens automatically depending on what the builtin expects:

+ Lists will convert to scalars by recursively joining all elements as strings, with no separator between elements.
+ Scalars will convert between numbers and strings automatically.
+ For numeric operations that expect integers, numbers will convert to integer automatically by truncating toward zero.[^5]

## Builtins

All builtins work by popping zero or more operands off the stack, and pushing zero or more values onto the stack as the result, with possibly some side effects in input/output/dictionary.  The verb column shows the token (without repetition) used to reference the function.[^6]

| Verb      | Name                        | Operands           | Results     |
|-----------|-----------------------------|--------------------|-------------|
| `;`       | NoOp                        |                    |             |
| `!`       | Apply                       | any                | any         |
| `~#`      | InputByte                   |                    | integer     |
| `~$`      | InputLine                   |                    | string      |
| `$~`      | Output                      | string             |             |
| `?`       | IfElse                      | boolean true false | any         |
| `?!`      | IfElseApply                 | boolean true false | any         |
| `?"`      | TypeCheckScalar             | any                | boolean     |
| `?'`      | TypeCheckList               | any                | boolean     |
| `` ?` ``  | TypeCheckMarker             | any                | boolean     |
| `?.`      | DebugSourceLocation         | any                | line column |
| `?#`      | DebugStepCounter            |                    | count       |
| `` ` ``   | Marker                      |                    | marker      |
| `{`       | Marker                      |                    | marker      |
| `}`       | ListPack                    | marker ...         | list        |
| `^`       | ListUnpack                  | list               | ...         |
| `(`       | DictionaryGet               | key                | any         |
| `)`       | DictionarySet               | any key            |             |
| `'(`      | SeqHead                     | sequence count     | sequence    |
| `')`      | SeqTail                     | sequence count     | sequence    |
| `'[`      | SeqSub                      | sequence count     | sequence    |
| `']`      | SeqChop                     | sequence count     | sequence    |
| `'^`      | SeqReverse                  | sequence           | sequence    |
| `':`      | SeqElement                  | sequence integer   | scalar      |
| `'#`      | SeqSize                     | sequence           | count       |
| `'+`      | SeqAppend                   | sequence tail      | sequence    |
| `@(`      | StackDup                    | any                | any any     |
| `@)`      | StackPop                    | any                |             |
| `@<`      | StackCopy                   | ... count          | ...         |
| `@>`      | StackDrop                   | ... count          |             |
| `@^`      | StackSwap                   | any1 any2          | any2 any1   |
| `,`       | StackGet                    | offset             | any         |
| `.`       | StackSet                    | any offset         |             |
| `[`       | StackPeek                   | offset             | any         |
| `]`       | StackPoke                   | any offset         |             |
| `@#`      | StackSize                   |                    | count       |
| `@##`     | StackFullSize               |                    | count       |
| `@&`      | StackRoll                   | ... count offset   | ...         |
| `$<`      | StringLessThan              | string string      | boolean     |
| `$<=`     | StringLessThanOrEqualTo     | string string      | boolean     |
| `$>`      | StringGreaterThan           | string string      | boolean     |
| `$>=`     | StringGreaterThanOrEqualTo  | string string      | boolean     |
| `$=`      | StringEqualTo               | string string      | boolean     |
| `$!=`     | StringNotEqualTo            | string string      | boolean     |
| `+`       | NumberAdd                   | number number      | number      |
| `-`       | NumberSub                   | number number      | number      |
| `*`       | NumberMul                   | number number      | number      |
| `/`       | NumberDiv                   | number number      | number      |
| `:/`      | NumberIDiv                  | number number      | integer     |
| `%`       | NumberMod                   | number number      | number      |
| `:<`      | NumberBitwiseLeftShift      | integer integer    | integer     |
| `:>`      | NumberBitwiseRightShift     | integer integer    | integer     |
| `:&`      | NumberBitwiseAnd            | integer integer    | integer     |
| `:\|`     | NumberBitwiseOr             | integer integer    | integer     |
| `:^`      | NumberBitwiseXor            | integer integer    | integer     |
| `<`       | NumberLessThan              | number number      | boolean     |
| `<=`      | NumberLessThanOrEqualTo     | number number      | boolean     |
| `>`       | NumberGreaterThan           | number number      | boolean     |
| `>=`      | NumberGreaterThanOrEqualTo  | number number      | boolean     |
| `=`       | NumberEqualTo               | number number      | boolean     |
| `!=`      | NumberNotEqualTo            | number number      | boolean     |
| `"`       | NumberToBigEndianBytes      | integer            | string      |
| `";`      | NumberToLittleEndianBytes   | integer            | string      |
| `#`       | NumberFromBigEndianBytes    | string             | integer     |
| `#;`      | NumberFromLittleEndianBytes | string             | integer     |
| `/~`      | NumberFastLimitPrecision    | number             | number      |
| `` /~~ `` | NumberLimitPrecision        | number integer     | number      |

More details on each function are documented in the sections below.  In each section, the "sample input" columns refer to what the stack looks like before the function is applied (from bottom to top, with function at the end), and the "sample output" columns refer to what the stack looks like after the function is applied.

### Placeholder: NoOp <a name="noop"></a>

| Function | Sample input | Sample output |
|----------|--------------|---------------|
| NoOp     | `;`          |               |

NoOp does nothing.  It's most commonly used with [conditional expressions](#conditionals).

It might be tempting to redefine whitespace as NoOp so that whitespaces can be used for indentation, but it will not work as well as you might expect, because an even number of whitespaces will always get parsed as nouns due to [longest match rule](#syntax-details):

```
;;  ))) Alias " " to ";".
   Sure, 3 leading spaces would work.
      But 6 leading spaces wouldn't, because that's a noun of 3 spaces.
```

Rather than trying to indent code with number of spaces that are powers of 3 or other diabolical styles, the Stutter recommended style is to just not indent anything.[^7]

### Noun to verb conversion: Apply <a name="apply"></a>

| Function | Sample input  | Sample output  |
|----------|---------------|----------------|
| Apply    | `; !`         |                |
| Apply    | `fun !`       | `fun-result`   |
| Apply    | `{ } !`       | `{ }`          |
| Apply    | `{ value } !` | `{value}`      |
| Apply    | `{ fun ! } !` | `{fun-result}` |

Apply takes the top of stack and applies it as a verb.

+ If top of stack is a scalar, it's recursively looked up in the dictionary, and the resulting value is applied.
  - If the recursive lookup encounters a loop, the original value is pushed to the stack.
  - If there is no definition associated with the scalar, the value is pushed to the stack.
+ If top of stack is a list, the contents will be added to the instruction queue, with any elements that recursively resolves to Apply function added as verbs, and everything else added as nouns.
+ If top of stack is a marker, a marker is pushed back to the stack.
+ Does nothing if stack is empty.

Using Apply inside lists is how functions are defined in Stutter -- we need something that is parsed as nouns so that their evaluation is deferred while list is being defined, but we also need to be able to insert verbs inside lists so that lists aren't just passively holding values.  Apply fills this gap, by having Apply nouns inside lists automatically translate to Apply verbs when the list is being applied.

Outside of lists, it's possible to avoid using Apply since repeating the some token three times will make it a verb, but Apply might produce shorter code since a `TokenToken!!!` sequence might be shorter than `TokenTokenToken`.

Apply might be required for tokens that can't parse as verbs otherwise.  For example `666666` would be parsed as a noun of `666` and not a verb of `66`.  To get a verb of `66`, you will need `6666!!!` (see [syntax details](#syntax-details)).

### Input+output functions: InputByte, InputLine, Output <a name="io"></a>

| Function  | Sample input | Sample output          |
|-----------|--------------|------------------------|
| InputByte | `~#`         | `10`                   |
| InputByte | `~#`         | (marker)               |
| InputLine | `~$`         | `line-without-newline` |
| InputLine | `~$`         | (marker)               |
| Output    | `bytes $~`   |                        |

InputByte reads a single byte from stdin, and push the numeric byte value onto the stack.  If end of file is reached, a marker will be pushed onto the stack instead (see [type check functions](#type-checks)).

InputLine reads a single line from stdin, and push the line contents as a scalar onto the stack without the trailing newline.  If end of file is reached, a marker will be pushed onto the stack instead.

Output takes the top of stack and write it to stdout.

+ If top of stack is a scalar, it's written as is to stdout.
+ If top of stack is a list, it's converted to a scalar first by recursively joining all elements together with no separators, and written to stdout.
+ If top of stack is a marker, empty string is written to stdout.

### Conditionals: IfElse, IfElseApply <a name="conditionals"></a>

| Function    | Sample input            | Sample output |
|-------------|-------------------------|---------------|
| IfElse      | `1 true false ?`        | `true`        |
| IfElse      | `0 true false ?`        | `false`       |
| IfElse      | `0/3 true false ?`      | `false`       |
| IfElse      | `{} true false ?`       | `true`        |
| IfElse      | `NaN true false ?`      | `true`        |
| IfElse      | (marker) `true false ?` | `true`        |
| IfElse      | `1 2 ?`                 | `1 2`         |
| IfElseApply | `1 fun1 fun2 ?!`        | `fun1-result` |
| IfElseApply | `0 fun1 fun2 ?!`        | `fun2-result` |

Given 3 values from bottom to top, IfElse evaluates the first value numerically as the condition.  If the condition evaluates to zero, the third value is what's left on the stack, otherwise the second value is what's left on the stack.  IfElse does nothing if the whole stack contains fewer than 3 values.

IfElseApply works just like IfElse, except the selected value is applied immediately, so `condition true false ?!` works like `condition true false ? !`.  This is useful inside lists, since a common pattern for defining functions look like this:

```
{{{
ConditionCondition
Fun1Fun1
Fun2Fun2
??!!
!!
}}}
```

The repeated `!!` will cause trouble for the parser if everything is placed on the same line without something to separate the `!!` tokens.  By using IfElseApply, we can swap two characters and it would be fine.

```
{{{
ConditionCondition
Fun1Fun1
Fun2Fun2
?!?!
!!
}}}
```

The order of arguments for IfElse function took much consideration, and current order of "{condition} {true} {false}" is the one that proved to be most convenient, compared to other orders such as

+ {true} {false} {condition} = inconvenient because condition expression need to go around the true and false branches to get at function arguments that are further down the stack.  Since true and false branches are usually fixed, it's more convenient to evaluate the condition first, and push the true and false branches later.[^8]

+ {condition} {false} {true} = trollish because the true and false branches are opposite of what people expect from most programming languages.

+ {false} {condition} {true} = clearly a language designed by a psychopath.

Other orders might be perfectly reasonable for an esoteric language, but Stutter is generally designed with practicality in mind, hence the current order.  (The repeated syntax might seem like a joke, but even that is meant to be a practical way of mixing raw data with source code).

### Type checks: TypeCheckScalar, TypeCheckList, TypeCheckMarker <a name="type-checks"></a>

| Function        | Sample input      | Sample output |
|-----------------|-------------------|---------------|
| TypeCheckScalar | `?"`              | `0`           |
| TypeCheckScalar | `1 ?"`            | `1`           |
| TypeCheckScalar | `{} ?"`           | `0`           |
| TypeCheckScalar | (marker) `?"`     | `0`           |
| TypeCheckList   | `?'`              | `0`           |
| TypeCheckList   | `1 ?'`            | `0`           |
| TypeCheckList   | `{} ?'`           | `1`           |
| TypeCheckList   | (marker) `?'`     | `0`           |
| TypeCheckMarker | `` ?` ``          | `1`           |
| TypeCheckMarker | `` 1 ?` ``        | `0`           |
| TypeCheckMarker | `` {} ?` ``       | `0`           |
| TypeCheckMarker | (marker) `` ?` `` | `1`           |

TypeCheckScalar checks if top of stack is a scalar, and push a 1 if it is, or 0 otherwise.

TypeCheckList checks if top of stack is a list, and push a 1 if it is, or 0 otherwise.

TypeCheckMarker checks if top of stack is a marker, and push a 1 if it is, or 0 otherwise.  Attempting to access elements outside of stack boundaries always return a marker, so using TypeCheckMarker on an empty stack returns 1.  TypeCheckMarker is most commonly used to determine if input has reached end of file (see [input+output functions](#io)).

### Debug functions: DebugSourceLocation, DebugStepCounter <a name="debug-functions"></a>

| Function            | Sample input      | Sample output |
|---------------------|-------------------|---------------|
| DebugSourceLocation | `code ?.`         | `12 34`       |
| DebugSourceLocation | `{ } ?.`          | `0 0`         |
| DebugStepCounter    | `?#`              | `1234`        |

DebugSourceLocation takes the value at top of stack, and return the line and column location of where the value was originally defined in the source code.  If the value was duplicated or copied, the copies will also retain the same source location.  If the value was computed, `0 0` will be pushed onto the stack.

DebugStepCounter returns the number of steps that has been executed so far (see `--steps` and `--trace` options in [running the interpreter](#running-the-interpreter)).

### List functions: Marker, ListPack, ListUnpack <a name="list-functions"></a>

| Function   | Sample input      | Sample output |
|------------|-------------------|---------------|
| Marker     | `{`               | (marker)      |
| Marker     | `` ` ``           | (marker)      |
| ListPack   | `{ a b c }`       | `{a,b,c}`     |
| ListPack   | `a b c }`         | `{a,b,c}`     |
| ListPack   | `{ }`             | `{}`          |
| ListUnpack | `{a,b,c} ^`       | `a b c`       |
| ListUnpack | `scalar ^`        | `scalar`      |
| ListUnpack | (marker) `^`      | (marker)      |

Marker pushes a marker onto the stack.  Markers are useful for creating lists and creating stack frames for local variables (see [stack functions](#stack-functions)).  For list creation, `{` pairs well with `}`, so that was adopted as the natural syntax.  For stack frames, inserting an unmatched `{` seemed out of place, so `` ` `` was adopted as an alternative marker syntax.  You could create lists with `` ` a b c }`` if you really wanted to, though.

ListPack removes stack values up to the nearest marker, and return a list containing those values, without the marker.  Values can contain other lists.  If there are no markers on the stack, all of the stack contents will be packed into a list.

ListUnpack takes the list value at top of stack and push its values back to the stack.  ListUnpack does nothing if value at top of stack is not a list.

Since lists are defined with `{` and `}` pairs, and those tokens need to be repeated 3 times to make them verbs, it's recommended that the `{{{` and `}}}` be placed on separate lines:

```
{{{
list definition here
}}}NameName)))
```

One advantage for using this style is that the code would conform to the syntax expected by [VIM fold markers](https://vimhelp.org/fold.txt.html#fold-marker), so Stutter lists will be neatly folded away when using VIM with `set fdm=marker`.

### Dictionary functions: DictionaryGet, DictionarySet <a name="dictionary-functions"></a>

| Function      | Sample input              | Sample output   |
|---------------|---------------------------|-----------------|
| DictionaryGet | `key (`                   | `value`         |
| DictionaryGet | `undefined-key (`         | `undefined-key` |
| DictionaryGet | (marker) `(`              | (marker)        |
| DictionarySet | `value key )`             |                 |
| DictionarySet | `delete-key delete-key )` |                 |
| DictionarySet | (marker) `)`              | (marker)        |

DictionaryGet looks up key in the dictionary, and returns the corresponding value.

+ If key is a list, it's converted into a scalar by recursively joining all elements together with no separators.
+ If key is not found in the dictionary, the key itself is pushed onto the stack, so dictionary lookups never fail.
+ If key is a list, and there is no value associated with the scalar conversion of the list, the result will be the scalar representation of the list.
+ If top of stack is a marker, DictionaryGet does nothing.

DictionarySet overwrites a dictionary entry with the corresponding value.  The top of stack is the dictionary key (subject to the same scalar conversion as DictionaryGet).

+ If key is a marker, DictionarySet does nothing.
+ If key is a builtin function, this will override the builtin function.
+ If value is the same as key, the dictionary entry is removed.  For user defined keys, it doesn't make much difference that this (key,value) pair wasn't added, but if the key was a builtin function, deleting this (key,value) pair restores the original builtin function.

Because attempting to add (key,key) results in the dictionary entry being removed, you can't get an infinite lookup loop that way.  You can create a mutual loop by adding (key1,key2) and (key2,key1), but applying that will not result in an infinite loop since Stutter will detect that type of lookup loop.  To get a real infinite loop, you need at least a list.

Since [Apply](#apply) will perform recursive dictionary lookup first, it might be possible to avoid DictionaryGet and just use Apply instead.  One caveat here is that you need to be sure that you really wanted to apply a recursive lookup.  For example, this program updates `i` one at a time, and leaves `3` on the stack at the end:

```
😏😏22)))
00ii)))
ii((( 11+++ ii )))
ii((( 11+++ ii )))
ii((( 11+++ ii )))
ii((( Final stack = 3
```

This one leaves `NaN` on the stack, because `2` was redefined, and the third `ii!!!` resolves to `😏` instead of `2`, which causes `+` to produce `NaN`:

```
😏😏22)))
00ii)))
ii!!! 11+++ ii )))
ii!!! 11+++ ii )))
ii!!! 11+++ ii )))
ii!!! Final stack = NaN
```

### Sequence functions: SeqHead, SeqTail, SeqSub, SeqChop, SeqReverse, SeqElement, SeqSize, SeqAppend <a name="sequence-functions"></a>

| Function   | Sample input         | Sample output   |
|------------|----------------------|-----------------|
| SeqHead    | `{a,b,c} 1 '(`       | `{a}`           |
| SeqHead    | `abc 1 '(`           | `a`             |
| SeqHead    | (marker) `'(`        | (marker)        |
| SeqHead    | (marker) `1 '(`      | (marker) `1`    |
| SeqTail    | `{a,b,c} 1 ')`       | `{c}`           |
| SeqTail    | `abc 1 ')`           | `c`             |
| SeqSub     | `{a,b,c} 1 '[`       | `{b,c}`         |
| SeqSub     | `abc 1 '[`           | `bc`            |
| SeqChop    | `{a,b,c} 1 ']`       | `{a,b}`         |
| SeqChop    | `abc 1 ']`           | `ab`            |
| SeqReverse | `{a,b,c} 1 '^`       | `{c,b,a}`       |
| SeqReverse | `abc 1 '^`           | `cba`           |
| SeqElement | `{a,b,c} 0 ':`       | `a`             |
| SeqElement | `abc 0 ':`           | `a`             |
| SeqElement | `{a,b,c} 1 ':`       | `b`             |
| SeqElement | `abc 1 ':`           | `b`             |
| SeqElement | `{a,b,c} -1 ':`      | `c`             |
| SeqElement | `abc -1 ':`          | `c`             |
| SeqElement | `{} 0 ':`            | (marker)        |
| SeqElement | (empty) `0 ':`       | (empty)         |
| SeqSize    | `{a,b,c} '#`         | `3`             |
| SeqSize    | `abc '#`             | `3`             |
| SeqSize    | (marker) `'#`        | (marker)        |
| SeqAppend  | `{a,b,c} d '+`       | `{a,b,c,d}`     |
| SeqAppend  | `{a,b,c} {d,e} '+`   | `{a,b,c,d,e}`   |
| SeqAppend  | `{a,b,c} {{d,e}} '+` | `{a,b,c,{d,e}}` |
| SeqAppend  | `abc d '+`           | `abcd`          |
| SeqAppend  | `abc {d,e} '+`       | `abcde`         |

Sequence function work on lists or scalars, operating on individual list values or individual bytes within the string.  All of the sequence functions do nothing if top of stack is a marker.

SeqHead keeps the first few elements or the first few bytes in a sequence.

SeqTail keeps the last few elements or the last few bytes in a sequence.

SeqSub drops the first few elements or the first few bytes in a sequence.

SeqChop drops the last few elements or the last few bytes in a sequence.

SeqReverse reverses all elements or bytes in a sequence.  Note that using SeqReverse on scalars containing multibyte characters will result in corrupted characters.

SeqElement returns a list element or a string byte.  Negative indices references elements from the back, so index -1 is the last element.  Attempting to fetch an element out of bounds will result in marker or empty string getting returned, depending on input type.  Note that there is no corresponding function to modify an element in-place, you must rebuild the string or list.  Because ListPack and all sequence functions don't read past markers, there are no functions to add a marker to a list, which is why lists can never contain markers.

SeqSize returns the number of elements in a list, or number of bytes in a string.

SeqAppend appends one sequence to another:

+ If first sequence is a list and second sequence is a scalar, the scalar is appended to the first sequence.

+ If first sequence is a list and second sequence is another list, the list elements are appended to the first sequence.  To append another list as element, you will need to append a nested list.

+ If first sequence is a scalar, the second sequence is converted to a scalar and appended to the first.  Thus, an easy way to force a list into a scalar is to append a list to an empty string.

+ If the resulting sequence is longer than 2147483647 bytes or 2147483647 elements, the behavior is undefined.  SeqAppend itself may succeed but other functions such as SeqSize may fail in unpredictable ways.

### Stack functions: StackDup, StackPop, StackCopy, StackDrop, StackSwap, StackGet, StackSet, StackPeek, StackPoke, StackSize, StackFullSize, StackRoll <a name="stack-functions"></a>

| Function      | Sample input                | Sample output                 |
|---------------|-----------------------------|-------------------------------|
| StackDup      | `value @(`                  | `value value`                 |
| StackDup      | `@(`                        | (marker)                      |
| StackPop      | `value @)`                  |                               |
| StackPop      | (marker) `@)`               |                               |
| StackCopy     | `a b c 2 @<`                | `a b c b c`                   |
| StackCopy     | `a b c inf @<`              | `a b c a b c`                 |
| StackCopy     | `a b c 0 @<`                | `a b c`                       |
| StackCopy     | (marker) `@<`               | (marker)                      |
| StackDrop     | `a b c 2 @>`                | `a`                           |
| StackDrop     | `a b c 0 @>`                | `a b c`                       |
| StackDrop     | (marker) `@>`               | (marker)                      |
| StackSwap     | `a b @^`                    | b a                           |
| StackSwap     | `a` (marker) `@^`           | (marker) `a`                  |
| StackGet      | `a b` (marker) `c d 1 ,`    | `a b` (marker) `c d c`        |
| StackGet      | `a b` (marker) `c d 2 ,`    | `a b` (marker) `c d` (marker) |
| StackSet      | `a b` (marker) `c d x 2 .`  | `a b x c d`                   |
| StackPeek     | `a b` (marker) `c d 1 [`    | `a b` (marker) `c d b`        |
| StackPeek     | `a b` (marker) `c d -1 [`   | `a b` (marker) `c d c`        |
| StackPoke     | `a b` (marker) `c d x 1 ]`  | `a x` (marker) `c d`          |
| StackPoke     | `a b` (marker) `c d x -1 ]` | `a b` (marker) `x d`          |
| StackPoke     | `a b` (marker) `c d x 0 ]`  | `a b x c d`                   |
| StackSize     | `a b` (marker) `c d @#`     | `a b` (marker) `c d 2`        |
| StackFullSize | `a b` (marker) `c d @##`    | `a b` (marker) `c d 5`        |
| StackRoll     | `x a b c 3 1 @&`            | `x c a b`                     |
| StackRoll     | `x a b c 3 -1 @&`           | `x b c a`                     |
| StackRoll     | `x a b c inf 1 @&`          | `c x a b`                     |
| StackRoll     | `x a b c inf -1 @&`         | `a b c x`                     |

StackDup duplicates the top of stack.  If stack was empty, a marker is pushed on to the stack.

StackPop removes the top of stack.

StackCopy interprets the top of stack as an integer, and copies that many values back to the stack.  If the top of stack is not a scalar, StackCopy does nothing while leaving the top of stack in place.  If the top of stack is a scalar but translates to NaN or some non-positive value, the top of stack is popped and nothing is copied.

StackDrop interprets the top of stack as an integer, and removes that many values off of the stack.  Same caveat as StackCopy regarding non-scalar and non-positive counts.

StackSwap swaps the top two elements on the stack.  It does nothing if stack size is less than 2.

StackGet interprets the top of stack as an integer offset, and copies a stack value relative that offset.  The offset is 0-based relative to the size of stack after the offset argument have been popped off, so 0 refers to the value just below the offset.  Positive offsets refer to values further down the stack.  Attempting to read out of bounds causes a marker to be pushed onto the stack.

StackSet takes a value and an integer offset, and replaces the corresponding stack value.  The offset is 0-based relative to size of stack after the replacement value and offset have been popped off.  Nothing happens if an out of bounds write is attempted.

StackPeek works just like StackGet, except the offset is relative to the topmost marker.  Zero offset refers to the marker itself, positive offsets refer to values below the marker, and negative offsets refer to values above the marker.

StackPoke works just like StackSet, except the offset is relative to the topmost marker.  StackPeek and StackPoke are meant to be used to support function-local variables.

StackSize return number of values on the stack, up to the topmost marker.

StackFullSize returns the total number of values on the stack, markers and all.

StackRoll takes a count and an offset, and rotates "count" values by "offset" number of values.  Positive offset rotates the value upwards, negative offset rotates the values downwards.  The whole stack is rotated if count exceeds stack size.  Nothing happens if absolute value of offset exceeds count.

### String comparisons: StringLessThan, StringLessThanOrEqualTo, StringGreaterThan, StringGreaterThanOrEqualTo, StringEqualTo, StringNotEqualTo <a name="string-comparisons"></a>

| Function                   | Sample input    | Sample output |
|----------------------------|-----------------|---------------|
| StringLessThan             | `a a $<`        | `0`           |
| StringLessThan             | `a aa $<`       | `1`           |
| StringLessThan             | `a b $<`        | `1`           |
| StringLessThan             | `{1,2} 22 $<`   | `1`           |
| StringLessThan             | (marker) `$<`   | (marker)      |
| StringLessThan             | (marker) `b $<` | (marker) `b`  |
| StringLessThanOrEqualTo    | `a a $<=`       | `1`           |
| StringLessThanOrEqualTo    | `a b $<=`       | `1`           |
| StringGreaterThan          | `a a $>`        | `0`           |
| StringGreaterThan          | `a b $>`        | `0`           |
| StringGreaterThanOrEqualTo | `a a $>=`       | `1`           |
| StringGreaterThanOrEqualTo | `a b $>=`       | `0`           |
| StringEqualTo              | `a a $=`        | `1`           |
| StringEqualTo              | `a b $=`        | `0`           |
| StringEqualTo              | `NaN NaN $=`    | `1`           |
| StringNotEqualTo           | `a a $!=`       | `0`           |
| StringNotEqualTo           | `a b $!=`       | `1`           |
| StringEqualTo              | `NaN NaN $!=`   | `0`           |

String comparison functions compares two values on the stack.  If the comparison holds, 1 is pushed onto the stack, otherwise 0 is pushed onto the stack.

If the input values are lists, they are converted to scalars by recursively joining all elements together with no separators.

If either of top two values contain a marker, the comparison function does nothing, leaving the stack values intact.

This section lists just the string comparison functions.  There are no string-specific functions like string concatenation, since those are covered by generalized [sequence functions](#sequence-functions).

### Numeric functions: NumberAdd, NumberSub, NumberMul, NumberDiv, NumberIDiv, NumberMod, NumberBitwiseLeftShift, NumberBitwiseRightShift, NumberBitwiseAnd, NumberBitwiseOr, NumberBitwiseXor, NumberLessThan, NumberLessThanOrEqualTo, NumberGreaterThan, NumberGreaterThanOrEqualTo, NumberEqualTo, NumberNotEqualTo <a name="numeric-functions"></a>

| Function                   | Sample input    | Sample output |
|----------------------------|-----------------|---------------|
| NumberAdd                  | `1 2 +`         | `3`           |
| NumberAdd                  | `1/2 1/3 +`     | `5/6`         |
| NumberAdd                  | `0.1 0.2 +`     | `3/10`        |
| NumberAdd                  | `1 {} +`        | `NaN`         |
| NumberAdd                  | `text 2 +`      | `NaN`         |
| NumberAdd                  | `3 NaN +`       | `NaN`         |
| NumberAdd                  | (marker) `+`    | (marker)      |
| NumberAdd                  | (marker) `1 +`  | (marker) `1`  |
| NumberSub                  | `1 2 -`         | `-1`          |
| NumberSub                  | `1/2 1/3 -`     | `1/6`         |
| NumberMul                  | `2 3 *`         | `6`           |
| NumberDiv                  | `2 3 /`         | `2/3`         |
| NumberDiv                  | `1 0 /`         | `Infinity`    |
| NumberDiv                  | `-1 0 /`        | `-Infinity`   |
| NumberDiv                  | `0 0 /`         | `NaN`         |
| NumberIDiv                 | `3 2 :/`        | `1`           |
| NumberIDiv                 | `45 2/3 :/`     | `67`          |
| NumberIDiv                 | `45 -2/3 :/`    | `-67`         |
| NumberIDiv                 | `1 0 :/`        | `Infinity`    |
| NumberIDiv                 | `5 -2 :/`       | `-2`          |
| NumberIDiv                 | `-5 2 :/`       | `-2`          |
| NumberMod                  | `3 2 %`         | `1`           |
| NumberMod                  | `45 2/3 %`      | `1/3`         |
| NumberMod                  | `5 -2 %`        | `1`           |
| NumberMod                  | `-5 2 %`        | `-1`          |
| NumberBitwiseLeftShift     | `4 2 :<`        | `16`          |
| NumberBitwiseLeftShift     | `4 -2 :<`       | `1`           |
| NumberBitwiseLeftShift     | `1 1e9 :<`      | `Infinity`    |
| NumberBitwiseRightShift    | `4 2 :>`        | `1`           |
| NumberBitwiseRightShift    | `4 -2 :>`       | `16`          |
| NumberBitwiseRightShift    | `4 inf :>`      | `0`           |
| NumberBitwiseAnd           | `0xfc 0xcf :&`  | `204`         |
| NumberBitwiseAnd           | `-1 7 :&`       | `7`           |
| NumberBitwiseOr            | `0xfc 0xcf :\|` | `255`         |
| NumberBitwiseOr            | `-2 9/5 :\|`    | `-1`          |
| NumberBitwiseXor           | `0xfc 0xcf :^`  | `51`          |
| NumberBitwiseXor           | `inf inf :^`    | `NaN`         |
| NumberLessThan             | `1 2 <`         | `0`           |
| NumberLessThan             | `1 1/2 <`       | `1`           |
| NumberLessThan             | `1 NaN <`       | `0`           |
| NumberLessThanOrEqualTo    | `0.2 1/5 <=`    | `1`           |
| NumberGreaterThan          | `0.2 1/5 >`     | `0`           |
| NumberGreaterThanOrEqualTo | `0.2 1/5 >=`    | `1`           |
| NumberEqualTo              | `0b10000 010 =` | `1`           |
| NumberEqualTo              | `inf inf =`     | `1`           |
| NumberEqualTo              | `NaN NaN =`     | `0`           |
| NumberNotEqualTo           | `1e-2 0.01 !=`  | `0`           |
| NumberNotEqualTo           | `NaN NaN !=`    | `1`           |

Most numeric functions take two arguments and push the result onto the stack.  The function names look more or less like most other languages.  The one that might look slightly different is NumberIDiv, which does integer division (truncating toward zero).

If either of the two operands is a marker, the functions do nothing and arguments are left untouched.  If the operands were not numeric, they are converted to numbers first.  Lists always convert to NaN (not-a-number).

Numeric functions never fail.  Instead, the failing result would be encoded as some special kind of value.  For example, dividing positive number by zero produces infinity, and dividing zero by zero produces NaN.  These special values propagate transparently through subsequent numeric functions.  NaN never compares equal to anything, and normal operations involving NaN will produce NaN.

For bitwise functions (e.g. NumberBitwiseOr), the operands are converted to integers by truncating toward zero.  One special caveat about NumberBitwiseLeftShift is that a sufficiently large exponent will result in infinity.[^9]

Numeric operations in Stutter produce exact results by default, because everything is stored as rationals.  Repeated operations could slow things down and eat up all memory due to accumulated precision.  If you don't need the extra precision (maybe you want lossy floating point numbers), see [functions to reduce precision](#reduce-precision).

### Byte conversion functions: NumberToBigEndianBytes, NumberToLittleEndianBytes, NumberFromBigEndianBytes, NumberFromLittleEndianBytes <a name="byte-conversion"></a>

| Function                    | Sample input    | Sample output |
|-----------------------------|-----------------|---------------|
| NumberToBigEndianBytes      | `0x41424344 "`  | `ABCD`        |
| NumberToLittleEndianBytes   | `0x41424344 ";` | `DCBA`        |
| NumberToLittleEndianBytes   | `{} ";`         | `` ``         |
| NumberToLittleEndianBytes   | (marker) `";`   | (marker)      |
| NumberFromBigEndianBytes    | `!~ #`          | `8574`        |
| NumberFromLittleEndianBytes | `!~ #;`         | `32289`       |

NumberToBigEndianBytes converts a number to string, where the least significant 8 bits would end up as the last byte of the string.  A common use case for this is to generate newlines, such as the `1010"""` seen in the [examples](#examples).  If the operand converts to NaN (e.g. it's a list), empty string is returned.  If the operand is a marker, the function does nothing and the marker is left untouched

NumberToLittleEndianBytes works just like NumberToBigEndianBytes, except the least significant 8 bits would end up as the first byte of the string.  This is useful if you need to encode byte sequences with leading NUL bytes.  You don't really need to use this of course, since you can just embed the binary data in Stutter, NUL or not.  These conversion functions mainly exist for the newlines, although there might be some readability benefits in them as well.

NumberFromBigEndianBytes converts a string to a number, encoding the last byte in the least significant 8 bits.  If the input is a list, it's converted to a scalar first by recursively joining all elements together with no separators.  If the input is an empty string, it's converted to NaN.  If the input is a marker, the function does nothing and the marker is left untouched.

NumberFromLittleEndianBytes works just like NumberFromBigEndianBytes, except the first byte is encoded in the least significant 8 bits.

### Functions to reduce precision: NumberFastLimitPrecision, NumberLimitPrecision <a name="reduce-precision"></a>

| Function                 | Sample input              | Sample output    |
|--------------------------|---------------------------|------------------|
| NumberFastLimitPrecision | `1/2 /~`                  | `1/2`            |
| NumberFastLimitPrecision | `1e9999 /~`               | `Infinity`       |
| NumberFastLimitPrecision | `1e-9999 /~`              | `0`              |
| NumberFastLimitPrecision | `Infinity /~`             | `Infinity`       |
| NumberFastLimitPrecision | `{1} /~`                  | `{1}`            |
| NumberFastLimitPrecision | (marker) `/~`             | (marker)         |
| NumberLimitPrecision     | ``142857/1000000 32 /~~`` | `142857/1000000` |
| NumberLimitPrecision     | ``142857/1000000 16 /~~`` | `1/7`            |
| NumberLimitPrecision     | ``42 -1 /~~``             | `42`             |
| NumberLimitPrecision     | ``42 {} /~~``             | `42`             |
| NumberLimitPrecision     | ``42 2 /~~``              | `Infinity`       |
| NumberLimitPrecision     | ``{1} 16 /~~ ``           | `{1}`            |
| NumberLimitPrecision     | (marker) `` /~~ ``        | (marker)         |

NumberFastLimitPrecision checks the number of bits needed to store the numerator and denominator.  If neither the numerator nor denominator costs excessive bits, the number is left untouched.  Otherwise, precision is reduced by converting the number to IEEE 754 double precision floating point, and back to rational.  The end result might still costs a lot of bits, but usually the numerator or denominator will have fewer than ~53 bits after the operation.  This function prioritizes speed over accuracy.

NumberLimitPrecision takes a number and the expected number of bits.  If neither the numerator nor denominator costs more than the expected number of bits, the number is left untouched.  If the number of bits is not a number, or if it's less than 2, the number is left untouched.  Otherwise, this function returns the nearest rational number that will fit in the specified number bits.  If the integer part will not fit, infinity is returned.  This function prioritizes accuracy over speed.

## Details

### Syntax details

Stutter syntax is based on repetition, where the interpter takes the longest repeated string to be the next token:

+ A string repeated twice is called a "noun", e.g. `22` is a noun of `2`.
+ A string repeated three times is called a "verb", e.g. `333` is a verb of `3`.
+ A string repeated four times is not given any special treatment, because it's interpreted as a double string repeated twice, e.g. `4444` is a noun of `44`.
+ Non-repeating strings are silently ignored.
+ Longer matches are preferred over shorter ones, e.g. `666666` is a noun of `666` as opposed to a verb of `66`.
+ The first longest match is always preferred, even if a shorter match would cover a longer string, e.g. `aaabab` is a verb of `a` followed by a comment of `bab`, and not a noun of `a` followed by another noun of `ab`.

A string can contain any sequence of bytes except newlines.  This is because Stutter parses and executes programs line-by-line, so it never sees any newlines, and repetition matching will never match across newlines.  This is useful if you need to break up a match, for example `44 (newline) 44` will produce two consecutive nouns of `4`.

By using a repetition-based syntax, we are able to accept random bytes that often cause trouble in other languages, handle those random bytes with simple yet consistent rules, without any complex grammar that burdened other languages.

### Execution details

Stutter runtime has three components:

+ **Instruction stream**: an ordered list of nouns and verbs.
+ **Stack**: an ordered list of values.
+ **Dictionary**: mapping from arbitrary bytes to arbitrary values.

Execution follows these steps:

1. If instruction stream is empty, it's populated with tokens from input program.
2. Any noun from instruction stream are pushed onto the stack.
3. The dictionary is consulted to translate verbs:
   + Verbs that recursively translates to a builtin are executed following the builtin implementation, consuming tokens from the stack as arguments and pushing results back onto the stack.
   + Verbs that recursively translates to a list causes the list content to be prepended to the instruction stream.  Any list element that recursively translates to `!` will be added as verbs, everything else will be added as nouns.[^10]
   + Verbs that don't translate to anything will be interpreted as nouns, and be pushed onto the stack.  This include verbs that translates to some kind of definition loop.
4. Steps 1-3 are repeated until instruction stream is empty and all inputs are parsed.
5. Anything remaining on the stack are printed to stdout, from bottom to top.

### Type details

Stutter values are categorized in three types:

+ **Scalar**: an arbitrary sequence of bytes, including empty string.  Builtins that handle lists will also handle strings as a list of bytes.
+ **List**: a collection of values, including other lists.  When interpreted as a scalar, the list is converted by recursively converting all contained values into scalars, then joining them together into a single string without separators.
+ **Marker**: a special value that is neither a scalar nor a list.  When interpreted as a scalar, markers translates to empty string.

The types arise from how the values are created: Nouns from input program start out as scalars, and there are builtins for building lists and adding markers.  If a builtin can't deal with the value type it's given, it will usually do an automatic type conversion described above for scalar/list mismatch, or silently do nothing if it's an unexpected marker.

Scalars can be interpreted as text or number depending on context.  For numbers, Stutter supports three types of numeric values:

+ **Rationals**, e.g. `1/3`.  Integers are just special cases of rationals with denominators of `1`.  Floating point numbers are shorthands for writing rationals whose denominator is a power of 10, so `0.3e-2` will be represented internally as `3/1000`.[^11]  If a function expects integers and got a rational, the rational will be interpreted as integer by truncating toward zero.
+ **Infinities**, either `Infinity` or `-Infinity`.  `1/0` will evaluate to `Infinity` as opposed to any kind of error.
+ **Not-a-number**, also known as `NaN`.  Numeric errors such as `0/0` will evaluate to `NaN`, and further numeric operations involving `NaN` will typically result in `NaN`.  Trying to convert strings or lists that don't look like rationals or infinities will also be represented as `NaN`.

Hexadecimal/octal/binary literals will work if you give it the right prefix (`0x`, `0`, and `0b`).  Spaces and `+` are silently ignored so that you can write literals such as `+867 5309`, with the digits grouped together to make them easier to read.

Rational numbers can become slow after repeated operations due to excessive accumulated precision.  If you don't need exact precision, you can use [functions to reduce precision](#reduce-precision).

Numbers can contain ANSI escape codes, so you could have a string like `\x1b[31m42\x1b[0m` where `\x1b` are replaced by the ESC character, and Stutter will silently ignore the ANSI escape codes when the value is used in a numeric context.  This allows the source code to contain colored numbers.

### Interpreter details

#### Building the interpreter

All the source code for the interpreter can be found under `source` directory.  Building requires a C++ compiler supporting C++17, and requires linking with [GMP](https://gmplib.org/).  Stutter interpreter has been verified to work with these compilers:

+ GCC 14.4.0 with MingW.
+ Clang 22.1.8 on Cygwin.
+ GCC 10.2.1 on Linux (need to add `CFLAGS += -std=c++17` in Makefile).
+ Clang 11.0.1-2 on Linux (need to add `CFLAGS += -std=c++17` in Makefile).

All these were tested with GMP 6.3.0.  If you are building GMP from source, be sure to enable C++ with `./configure --enable-cxx`.

#### Running the interpreter

Stutter will run programs that are specified in command line arguments, or run program from stdin if no arguments are given.  Code is evaluated after each line of input is read, so it's possible to drive the interpreter with streaming input.

Stutter interpreter some optional flags:

`--stutter`: Select the "Stutter" dialect of the language, which is the language described in the rest of this document.  This is already the default, but an extra flag is provided to force the Stutter dialect, in case if user has some alias defined to select the Fluent dialect by default.

<a name="fluent"></a>
`-f` or `--fluent`: Select the "Fluent" dialect of the language.  This is an alternative language that shares the same builtins and execution model as Stutter, but uses a more conventional syntax:

+ Line-based parser.  Newlines are never matched in tokens (same as Stutter).
+ Tokens are separated by whitespaces, except text that are enclosed in single or double quotes.
+ Backslash causes next character to be interpreted literally, except newlines.
+ Nonempty tokens with trailing `!` (but not trailing `\!`) are interpreted as verbs, other tokens are interpreted as nouns.
+ Lines beginning with `#` (plus leading spaces) are silently ignored.  `#` in other places are handled like regular tokens.

`-r` or `--run`: Set operation mode to run input programs.  This is the default operation mode.  Programs are interpreted line by line, and stack is flushed to stdout on exit.

`-i` or `--run-block`: Similar to `--run`, but stack is flushed on seeing two consecutive newlines from input, with an extra newline appended to output.  This is intended for interactive use.

`-l` or `--run-line`: Similar to `--run`, but stack is flushed after every newline from input, with an extra newline appended to output.  This is intended for interactive use.

`-t` or `--trace`: Similar to `--run`, but output extra debugging information before and after executing each instruction.  Also, write leftover stack with stack indices at the end of program.  Trace lines look like this:

```
6  9:1:[5]
7  10:1:[-2]
8* 11:1:[%]->NumberMod, stack[2]=[5], stack[3]=[-2] -> stack[2]=[1]
```

The first number is a step counter, followed by an optional `*` if the token is a verb.  Next two numbers are `:line:column:`, followed by token that is being processed, and some extra details if the token is a verb.

`-n {number}` or `--steps {number}`: For `--run` and `--trace`, stop running after reaching this many steps.  Default is unlimited.  This is meant as a safeguard against runaway programs, but you can always just send SIGINT to interrupt the program, hence the unlimited default.

`-m {number}` or `--values {number}`: Stop running if program has more than this many live values.  Default is 640K.  This is meant as a safeguard against programs that eat up too much memory.  Note that Stutter values are copy-on-write, and individual values can still cost a lot of memory if they are used for holding long strings or numbers, so this limit is not foolproof.  On systems that support resource limits (such as `ulimit` in Bash), you should use that instead.

`-ps` or `--print-stutter`: Output Stutter program that is functionally equivalent to the input program.

`-pf` or `--print-fluent`: Output Fluent program that is functionally equivalent to the input program.

`-ppf` or `--pretty-print-fluent`: Same as `--print-fluent`, but also add extra indentations and newlines to improve readability.

`-s` or `--strip`: Strip text that aren't parsed as tokens from input, and write updated program to stdout.  This is identical to specifying `--stutter --print-stutter` or `--fluent --print-fluent`.

`-w {number}` or `--width {number}`: For `--print-stutter`, `--print-fluent`, `--pretty-print-fluent`, and `--strip`, try to limit of output bytes per line to this number.  Default is 80.  Note that this limits output bytes and not display width.

`-c` or `--color`: Print original program to stdout, with ANSI escape codes inserted to show parser state.  This doesn't quite work if the original source code already contain ANSI escape codes or other binary data, since original text will be copied as-is and may interfere with the newly inserted ANSI codes.

`-h` or `--help`: Output command line help and exit.

`-v` or `--version`: Output version information and exit.

#### Implementation highlights

Interpreter is roughly organized as follows:

```
main
|
+-- runner
    |
    +-- handler
    |   |
    |   +-- parser
    |       |
    |       +-- rolling_sum
    |
    +-- eval
    |   |
    |   +-- builtins
    |   |
    |   +-- values
    |       |
    |       +-- number
    |
    +-- printer
```

Some of the more interesting bits are:

+ `parser.cc`, `rolling_sum.cc`: Hand-optimized parser to speedup Stutter's replication matches.
+ `value.cc`: Reference-counted values with singletons to speedup markers and empty strings.
+ `approx.cc`: Approximating exact rationals with reduced precision rationals using Stern-Brocot tree.  This was added just so that Mandelbrot set would work.
+ `number.cc`: Really baroque parser to convert decimal floating numbers into rationals, just so that we get `0.1 + 0.2 = 3/10` as opposed to `0.30000000000000004`.
+ `eval.cc`: Copy-on-write versus modify-in-place optimizations for lists depending on whether list values are unique.
+ `gmpxx_wrapper.h`: Hack to make GMP link statically with MingW.

Everything is completely written by one human, including all code, tests, documentation, and example programs.  It was about two months worth of work.

<!-- Footnotes -->

[^1]: Stutter doesn't see newlines because it reads input one line at a time.  The downside is that it can't claim to be using a purely replication-based parser, and users need to do a bit of extra work to get newlines.  But it also comes with many advantages:

    + Newlines providing guaranteed tokenization boundaries allows programs to be streamed, i.e. execute a partially loaded program, or implement read-evaluate-print-loops.  Without guaranteed boundaries, we will need to load the whole program first to ensure the entire file is not replicated.
    + Users can also make use of these guaranteed boundaries to simplify certain implementations.  For example, it's possible to support something like libraries that are simple concatenation of newline separated code.
    + Because newlines are invisible, Stutter programs are oblivious of differences in end-of-line sequences.  Most other languages don't care about end-of-line differences either, but it's worth mentioning for Stutter since Stutter is otherwise very generous in accepting arbitrary bytes.

[^2]: Stutter is a stack-based language with some inspirations from PostScript.  But whereas PostScript operators execute immediately by default, and literals are denoted with `/` prefix, Stutter has a much simpler syntax to differentiate between lazy and eager evaluation of tokens.  This allows Stutter to easily define procedures with values optionally computed at runtime.

    For example, it's possible to defined a curried function in Stutter like this:

    ```
    {{{ArgArg((( InnerFuncInnerFunc!!}}}CurriedFuncCurriedFunc)))
    ```

    Applying `CurriedFunc` would be equivalent to applying `InnerFunc`, with `Arg` already resolved.

[^3]: Programs don't need to wait for all output to be flushed at the end, since Stutter does provide an output function for printing output immediately:

    ```
    大事なことなので2回言いました。大事なことなので2回言いました。$~$~$~
    1010"""$~$~$~
    ```

    Given a function for doing eager output, having lazy output feature seems unnecessary, but this feature means Stutter is more likely to print something when given random input.[^12]

[^4]: Because Stutter matches all repetition, comments containing duplicate letters may cause unexpected values to be pushed to the stack.  This includes some less obvious repetitions such as "is+space" in `this is a comment`.  The easiest way to catch unexpected repetition would be to run Stutter in syntax color mode (see `--color` option under [running the interpreter](#running-the-interpreter)).

    You don't necessarily need fake accents to write inline comments, a more reliable way to write comments is to put them inside a list, and then throw the list away:

    ```
    {{{
    Long comment here
    }}}@)@)@)
    ```

    That said, I recommend rewriting comments to avoid repetitions, possibly with fake accents.  This allows the parser to discard the comments early, which makes the code more efficient.  Also, I personally like these fake accents because them add a bit of human touch to the style.  The New Yorker also does something similar with repeated vowels:

    https://web.archive.org/web/20141007060202/https://www.newyorker.com/culture/culture-desk/the-curse-of-the-diaeresis

[^5]: Conversion to integers always truncate toward zero.  I think this is the more sensible way to do things because `-(3/2) == (-3/2)`, and most programming languages (including C++) also use this convention.  Any argument about maintaining identity with modulus are not worth the surprise of diverging from most programming languages.

[^6]: All the builtin functions are referenced with symbols, e.g. `!` instead of something like `apply`.  Besides making the function name shorter, it also makes all the alpha characters available.  Since Stutter can accept arbitrary character sets, there is no need to bias the builtin functions toward Latin-based languages.

[^7]: In contrast to languages like Python where syntactically significant whitespace demands indented code, Stutter's syntactically significant repetition demands unindented code.  If you really want special treatment for whitespaces, use [Fluent](#fluent) instead.

[^8]: What really happened was that I implemented "{true} {false} {condition}" first, and found that I had to do a StackRoll to get the expressions in the right order 90% of the time.  I eliminated most of the StackRoll calls once I changed the order of IfElse arguments.

    The fact that "{condition} {true} {false}" matches the order found in most programming languages was also rather nice.

[^9]: Sufficiently large here means exactly 136279841, which means you can use Stutter to compute the 52nd Mersenne prime by left shifting `1` by `136279841` and subtract `1` from that.  If there are more primes after that, you can still get those by doing some multiplications.  The motivation for setting an upper bound is to avoid accidentally eating up all memory via left shifts, and the relatively generous limit of 136279841 is for the 52nd Mersenne prime.

[^10]: The sequence of when list elements are converted into verbs is unspecified.  Current implementation does it just in time as each list element is processed, while current wording may sound like all verbs are converted ahead of time when the list as a whole is applied.  The difference is observable with a program that changes the apply function in a list that is currently being executed:

    ```
    {{{
    {{{!!}}}^^!!aa))!!
    1122++aa
    }}}!!!
    ```

    The above evaluates to `3` in current implementation.  That said, we don't want to commit to it because a future optimization might prefer to convert all verbs ahead of time.  So for compatibility, either don't touch the apply function, or add all the aliases to apply function at the beginning of the program, outside of any lists that might reference those aliases.

[^11]: Scientific notation up to `1e41024320` will be parsed as finite numbers.  Any exponent larger than 41024320 will cause the number to be parsed as infinity.  Similar to the previous footnote, the specific limit of 41024320 is due to the 52nd Mersenne prime.

[^12]: Having automatic output does add the problem where users need to cleanup the stack if they want to ensure that there are no unexpected output left at the end.  This is usually accomplished by dropping everything from the stack at the end of the program with something like `infinf@>@>@>`.

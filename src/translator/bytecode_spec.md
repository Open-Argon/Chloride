<!--
SPDX-FileCopyrightText: 2026 William Bell

SPDX-License-Identifier: CC-BY-SA-4.0
-->

# Bytecode Specification

all opcodes are uint8_t, and all operands are uint64_t unless marked with an asterisk (*), where it is marked as uint8_t

## OP_LOAD_STRING

loads and initialises a string from the constant buffer into the provided register.

this operation 4 operands.

1. the register to write to. (*)
1. the length of the data in the constant buffer.
1. the offset in the constant buffer.
1. the hash of the data.

## OP_DECLARE

initilises a variable on the current scope with a given value. errors if the variable is already initilises on the current scope.

this operation takes 4 operands.

1. the length of the variable name.
1. the offset in the constant buffer of the variable name.
1. the fixed hash of the variable name.
1. the register of the given value (*)

## OP_ASSIGN

assigns to a variable in the stack. if the variable doesnt exist on the stack, it is automatically declared on the current scope.

this operation takes 4 operands.

1. the length of the variable name.
1. the offset in the constant buffer of the variable name.
1. the fixed hash of the variable name.
1. the register of the given value (*)

## OP_MAKE_RANGE_INCLUSIVE

makes the range iterator object stored in register 0 inclusive

## OP_LOAD_NULL

sets a given register to null.

this operation takes 1 operand.

1. the register to set to null. (*)

## OP_LOAD_FUNCTION

initilises a function to a given register.

1. the offset of the name of the function.
1. the length of the name of the function.
1. the offset of the bytecode of the function.
1. the length of the bytecode of the function.
1. the number of parameters.
1. the number of default parameters.

# OP_SET_FUNCTION_PARAMETER

set the name of a parameter of the function stored in register 0.

1. the parameter index.
1. the offset of the name of the parameter.
1. the length of the name of the parameter.
1. the hash of the name of the parameter.

# OP_SET_FUNCTION_POSITIONAL_PARAMETER

set the name of a positional parameter of the function stored in register 0.

1. the offset of the name of the parameter.
1. the length of the name of the parameter.
1. the hash of the name of the parameter.

# OP_SET_FUNCTION_KEY_WORD_PARAMETER

set the name of a key word parameter of the function stored in register 0.

1. the offset of the name of the parameter.
1. the length of the name of the parameter.
1. the hash of the name of the parameter.

# OP_SET_FUNCTION_DEFAULT_PARAMETER

set the name and default value (stored in register 0) of a default parameter of the function stored in a defined register.

1. the register storing the function. (*)
1. the parameter index.
1. the offset of the name of the parameter.
1. the length of the name of the parameter.
1. the hash of the name of the parameter.

## OP_IDENTIFIER

loads a variable into register 0.

1. the length of the identifer.
1. the offset of the identifier.
1. the fixed hash of the variable name.

## OP_DELETE_IDENTIFIER

deletes a given variable.

1. the length of the identifer.
1. the offset of the identifier.
1. the fixed hash of the variable name.

## OP_BOOL

converts a value in register 0 into true or false depending on the result from \_\_bool\_\_ (using asBool if the object is a primitive)

## OP_FOR_LOOP_JUMP

calls the \_\_next\_\_ method stored in the register passed in, storing the result of \_\_next\_\_ in register 0.

1. the register storing the iterator object. (*)
1. the register storing the \_\_next\_\_ method. (*)

## OP_JUMP_IF_FALSE

jumps when a the value in the given register is false.

1. the register to read. (*)
1. the index to jump to.

## OP_JUMP

jumps unconditionally to an index.

1. the index to jump to.

## OP_NEW_SCOPE

creates a new stack

## OP_EMPTY_SCOPE

empties the current scope so the same memory can be reused.

## OP_POP_SCOPE

pops the top scope off the current

## OP_INIT_CALL

initialises a call instance struct and arguments buffer.

1. the number of objects for the arguments buffer

## OP_SET_KEY_WORD_ARG

1. the length of the identifer.
1. the offset of the identifier.
1. the fixed hash of the variable name.

## OP_INSERT_ARG

1. index of the argument in the arguments buffer to write the object from register 0 into.

## OP_UNPACK_ARGS

takes the object in register 0 and iterates over its iterator object, appending each item as positional arguments

## OP_UNPACK_ITERATOR

calls the \_\_next\_\_ method stored in the register passed in, appending the result of \_\_next\_\_ as positional arguments.

1. the register storing the \_\_next\_\_ method. (*)

## OP_UNPACK_KEY_WORD_ARGS

takes the object in register 0 and iterates over its iterator object, appending each item as key word arguments (index 0 as key and index 1 as value). the key must be a string object, otherwise an error is throw.

## OP_CALL

call the function at the head of the call instance stack, then pops it off the stack.

## OP_SOURCE_LOCATION

sets the source location onto the runtime

1. the line
1. the column
1. the length

## OP_LOAD_TEMPLATE_METHOD

loads the \_\_template\_\_ method from the objects class in register 0 and put it into register 0

## OP_LOAD_ITER_METHOD

loads the \_\_iter\_\_ method from the objects class in register 0 and put it into register 0

## OP_LOAD_NEXT_METHOD

loads the \_\_next\_\_ method from the objects class in register 0 and put it into register 0

## OP_LOAD_GETATTRIBUTE_METHOD

loads the \_\_getattribute\_\_ method from the objects class in register 0 and put it into register 0

## OP_LOAD_BOOL

loads a boolean into register 0

1. byte representing true or false (1 or 0) *

## OP_DESTRUCTURE_ERROR

throws a destructure error

1. expected size
1. received size

## OP_LOAD_NUMBER

loads a mpq_t / int64 number into memory

1. the register to write to. (*)
1. is int64 (*)
1. the size of the numerator in the constant buffer.
1. the offset in the constant buffer of the numerator.
1. is integer. (*)
1. the size of the denominator in the constant buffer.
1. the offset in the constant buffer of the denominator.

## OP_COPY_TO_REGISTER

copies the value from one register to another

1. the register to copy from (*)
1. the register to write to (*)

## OP_ADDITION

performs addition between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_SUBTRACTION

performs subtraction between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_MULTIPLICATION

performs multiplication between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_EXPONENTIATION

performs exponentiation between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_DIVISION

performs division between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_FLOOR_DIVISION

performs floor division between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_MODULO

performs modulo between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_EQUAL

performs equality between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_NOT_EQUAL

performs not equality between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_LESS_THAN

performs a less than operation between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_GREATER_THAN

performs a greater than operation between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_LESS_THAN_EQUAL

performs a less than or equal operation between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_IN

calls \_\_contains\_\_ of the value in register B between register A and register B, storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_NOT_IN

calls \_\_contains\_\_ of the value in register B between register A and register B, inverting and storing the result in register C

1. the register A (*)
1. the register B (*)
1. the register C (*)

## OP_NOT

inverts the boolean value in register 0.

## OP_LOAD_BASE_CLASS

loads the base class into register 0.

## OP_LOAD_CREATE_ARRAY

loads the create array function into register 0.

## OP_LOAD_CREATE_TUPLE

loads the create tuple function into register 0.

## OP_LOAD_TEMPLATE

loads the render template function into register 0.

## OP_LOAD_RANGE_CLASS

loads the range class into register 0.

## OP_LOAD_DICTIONARY_CLASS

loads the dictionary class into register 0.

## OP_CREATE_CLASS

creates a class object with the base being the object in register 0, and storing the result in register 0. it uses register A as the object storing the name of the class.

1. the register A (*)

## OP_NEGATION

calls the \_\_negation\_\_ method on the value in register 0 and storing it in register 0.

## OP_LOAD_SETATTR_METHOD

loads the \_\_setattr\_\_ method from the objects class in register 0 and put it into register 0

## OP_LOAD_DELATTR_METHOD

loads the \_\_delattr\_\_ method from the objects class in register 0 and put it into register 0

## OP_CREATE_DICTIONARY

create a dictionary object into register 0.

## OP_LOAD_GETITEM_METHOD

loads the \_\_getitem\_\_ method from the objects class in register 0 and put it into register 0

## OP_LOAD_SETITEM_METHOD

loads the \_\_setitem\_\_ method from the objects class in register 0 and put it into register 0

## OP_LOAD_DELITEM_METHOD

loads the \_\_delitem\_\_ method from the objects class in register 0 and put it into register 0

## OP_IMPORT

imports the argon file from the string stored in register 0, storing the result as a dictionary object in register 0

## OP_EXPOSE_ALL

exposes all values in the dictionary stored in register 0 to the current scope, overwriting values already stored in the current scope (similar to OP_ASSIGN)

## OP_EXPOSE

exposes the value in the dictionary stored in register 0 to the current scope, and storing the result in register 0.

1. the length of the variable name.
1. the offset in the constant buffer of the variable name.
1. the fixed hash of the variable name.

## OP_THROW

throws the error stored in register 0

## OP_QUIET_THROW

throws the error quietly (doesnt store the current source location) stored in register 0

## OP_EXCEPTION_CATCHER_PUSH

pushes an exception catcher onto the exception catcher stack. when an exception occurs the error object is extracted, placed in register 0, it jumps to the position set to jump to, and pops the exception catcher off the exception catcher stack.

1. the position to jump to when an exception is thrown.

## OP_EXCEPTION_CATCHER_POP

pops an exception catcher off the exception catcher stack.

## OP_LOAD_IS_INSTANCE_FUNCTION

loads the is_instance function into register 0

## OP_LOAD_EXCEPTION_CLASS

loads the Exception class into register 0

## OP_LOAD_STOPITERATION_CLASS

loads the StopIteration class into register 0

## OP_LOAD_SLICE_CLASS

loads the slice class into register 0

## OP_LOAD_WITH_EXIT_FUNCTION

loads the with exit function into register 0. called as exit(object, error) at the end of a with block, error being the exception that ended the block or null: with an exception it calls object.error(error) if the object has an error method, then object.close() if it has a close method.

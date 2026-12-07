/*
 * SPDX-FileCopyrightText: 2025, 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TRANSLATOR_H
#define TRANSLATOR_H

#include "../dynamic_array/darray.h"
#include "../parser/parser.h"
#include <stddef.h>
#include <stdint.h>

typedef enum {
  OP_LOAD_STRING = 1,
  OP_DECLARE,
  OP_LOAD_NULL,
  OP_LOAD_FUNCTION,
  OP_SET_FUNCTION_PARAMETER,
  OP_SET_FUNCTION_POSITIONAL_PARAMETER,
  OP_SET_FUNCTION_KEY_WORD_PARAMETER,
  OP_SET_FUNCTION_DEFAULT_PARAMETER,
  OP_IDENTIFIER,
  OP_DELETE_IDENTIFIER,
  OP_BOOL,
  OP_JUMP_IF_FALSE,
  OP_JUMP,
  OP_NEW_SCOPE,
  OP_EMPTY_SCOPE,
  OP_POP_SCOPE,
  OP_INIT_CALL,
  OP_INSERT_ARG,
  OP_SET_KEY_WORD_ARG,
  OP_CALL,
  OP_SOURCE_LOCATION,
  OP_LOAD_BOOL,
  OP_LOAD_NUMBER,
  OP_ASSIGN,
  OP_COPY_TO_REGISTER,
  OP_ADDITION,
  OP_SUBTRACTION,
  OP_LOAD_GETATTRIBUTE_METHOD,
  OP_MULTIPLICATION,
  OP_EXPONENTIATION,
  OP_DIVISION,
  OP_FLOOR_DIVISION,
  OP_MODULO,
  OP_EQUAL,
  OP_NOT_EQUAL,
  OP_LESS_THAN,
  OP_LESS_THAN_EQUAL,
  OP_GREATER_THAN,
  OP_GREATER_THAN_EQUAL,
  OP_NOT,
  OP_IN,
  OP_NOT_IN,
  OP_NEGATION,
  OP_LOAD_SETATTR_METHOD,
  OP_LOAD_DELATTR_METHOD,
  OP_CREATE_DICTIONARY,
  OP_LOAD_GETITEM_METHOD,
  OP_LOAD_SETITEM_METHOD,
  OP_LOAD_DELITEM_METHOD,
  OP_CREATE_CLASS,
  OP_LOAD_BASE_CLASS,
  OP_IMPORT,
  OP_EXPOSE_ALL,
  OP_EXPOSE,
  OP_LOAD_CREATE_ARRAY,
  OP_LOAD_ITER_METHOD,
  OP_LOAD_NEXT_METHOD,
  OP_LOAD_RANGE_CLASS,
  OP_FOR_LOOP_JUMP,
  OP_LOAD_TEMPLATE_METHOD,
  OP_LOAD_CREATE_TUPLE,
  OP_LOAD_TEMPLATE,
  OP_MAKE_RANGE_INCLUSIVE,
  OP_THROW,
  OP_EXCEPTION_CATCHER_PUSH,
  OP_EXCEPTION_CATCHER_POP,
  OP_LOAD_IS_INSTANCE_FUNCTION,
  OP_LOAD_EXCEPTION_CLASS,
  OP_LOAD_STOPITERATION_CLASS,
  OP_LOAD_SLICE_CLASS,
  OP_QUIET_THROW,
  OP_UNPACK_KEY_WORD_ARGS,
  OP_UNPACK_ARGS,
  OP_DESTRUCTURE_ERROR,
  OP_UNPACK_ITERATOR,
  OP_LOAD_DICTIONARY_CLASS,
  OP_LOAD_WITH_EXIT_FUNCTION
} OperationType;

void arena_resize(ConstantArena *arena, size_t new_size);

size_t arena_push(ConstantArena *arena, const void *data, size_t length);

size_t push_instruction_byte(Translated *translator, uint8_t byte);

void set_instruction_byte(Translated *translator, size_t index, uint8_t byte);

size_t push_instruction_code(Translated *translator, uint64_t code);

void set_instruction_code(Translated *translator, size_t index, uint64_t code);

void set_registers(Translated *translator, uint8_t count);

Translated init_translator(char *path);

size_t translate_parsed(Translated *translated, ParsedValue *parsedValue,
                        ArErr *err);

ArErr translate(Translated *translated, DArray *ast);

// Calls a with block's exit function: exit(object, error), where error is the
// value in error_register, or null when error_register is -1.
void translate_with_exit(Translated *translated, struct with_block *block,
                         int error_register);

// Pops scopes and exception catchers down to the given depths, ready to jump
// out of them, calling the exit function of every with block left on the way.
// keep_result keeps register 0 (a return value). Returns the position of the
// first instruction written, or of the next one if none was.
size_t translate_jump_unwind(Translated *translated, uint64_t scope_depth,
                             uint64_t exception_handler_depth,
                             bool keep_result);

#endif
/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "with.h"
#include "../../hash_data/hash_data.h"
#include "../translator.h"
#include <string.h>

// with (value as name) body
//
//     value                      -> object register
//     EXCEPTION_CATCHER_PUSH handler
//     NEW_SCOPE
//     [DECLARE name]
//     body
//     POP_SCOPE
//     EXCEPTION_CATCHER_POP
//     exit(object, null)
//     JUMP done
//   handler:
//     exception                  -> spare register
//     exit(object, exception)    calls object.error(exception), then close()
//     QUIET_THROW exception      the same exception, as if not caught
//   done:
//
// A return, break or continue in the body leaves through
// translate_jump_unwind, which calls exit(object, null) on the way.
size_t translate_parsed_with(Translated *translated, ParsedWith *parsedWith,
                             ArErr *err) {
  struct with_block block;
  block.parent = translated->with_block;
  block.object_register = translated->registerAssignment++;
  block.spare_register = translated->registerAssignment++;
  block.line = parsedWith->line;
  block.column = parsedWith->column;
  block.length = parsedWith->length;
  set_registers(translated, translated->registerAssignment);

  size_t first = translate_parsed(translated, parsedWith->value, err);
  if (is_error(err)) {
    translated->registerAssignment -= 2;
    return first;
  }
  push_instruction_byte(translated, OP_COPY_TO_REGISTER);
  push_instruction_byte(translated, 0);
  push_instruction_byte(translated, block.object_register);

  block.exception_handler_depth = translated->exception_handler_depth;
  block.scope_depth = translated->scope_depth;

  translated->exception_handler_depth++;
  push_instruction_byte(translated, OP_EXCEPTION_CATCHER_PUSH);
  size_t handler_pos = push_instruction_code(translated, 0);
  translated->scope_depth++;
  push_instruction_byte(translated, OP_NEW_SCOPE);

  if (parsedWith->name) {
    push_instruction_byte(translated, OP_COPY_TO_REGISTER);
    push_instruction_byte(translated, block.object_register);
    push_instruction_byte(translated, 0);
    size_t length = strlen(parsedWith->name);
    size_t identifier_pos =
        arena_push(&translated->constants, parsedWith->name, length);
    push_instruction_byte(translated, OP_DECLARE);
    push_instruction_code(translated, length);
    push_instruction_code(translated, identifier_pos);
    push_instruction_code(
        translated,
        siphash64_bytes(parsedWith->name, length, siphash_key_fixed));
    push_instruction_byte(translated, 0);
  }

  translated->with_block = &block;
  translate_parsed(translated, parsedWith->body, err);
  translated->with_block = block.parent;
  if (is_error(err)) {
    translated->registerAssignment -= 2;
    return first;
  }

  translated->scope_depth--;
  push_instruction_byte(translated, OP_POP_SCOPE);
  translated->exception_handler_depth--;
  push_instruction_byte(translated, OP_EXCEPTION_CATCHER_POP);
  translate_with_exit(translated, &block, -1);
  push_instruction_byte(translated, OP_JUMP);
  size_t done_pos = push_instruction_code(translated, 0);

  // the runtime pops the catcher and returns to the scope from before it
  set_instruction_code(translated, handler_pos,
                       push_instruction_byte(translated, OP_COPY_TO_REGISTER));
  push_instruction_byte(translated, 0);
  push_instruction_byte(translated, block.spare_register);
  translate_with_exit(translated, &block, block.spare_register);
  push_instruction_byte(translated, OP_COPY_TO_REGISTER);
  push_instruction_byte(translated, block.spare_register);
  push_instruction_byte(translated, 0);
  push_instruction_byte(translated, OP_QUIET_THROW);

  set_instruction_code(translated, done_pos, translated->bytecode.size);

  translated->registerAssignment -= 2;
  return first;
}

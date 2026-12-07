/*
 * SPDX-FileCopyrightText: 2026 William Bell
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TRANSLATE_WITH_H
#define TRANSLATE_WITH_H
#include "../../parser/with/with.h"

size_t translate_parsed_with(Translated *translated, ParsedWith *parsedWith,
                             ArErr *err);

#endif // TRANSLATE_WITH_H

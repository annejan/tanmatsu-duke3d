// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Included before the sources of the game's sound mixer (audiolib/), after
// duke_prefix.h (see CMakeLists.txt).

#pragma once

// The mixer and the reverb calculate every sample in double precision. The
// P4's FPU is single precision, so that is all done in software, and it does
// not keep up. Single precision is more than the 16 bit output needs.
//
// The C library's headers come first: they have "long double" in them.
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <SDL.h>

#define double float

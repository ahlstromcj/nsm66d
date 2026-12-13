#if ! defined NSM66D_JACKPATCH66_HPP
#define NSM66D_JACKPATCH66_HPP

/*
 * Copyright (C) 2008-2020 Jonathan Moore Liles (as "Non-Session-Manager")
 * Copyright (C) 2020- Nils Hilbricht
 *
 * This file is part of New-Session-Manager
 *
 * New-Session-Manager is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * New-Session-Manager is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with New-Session-Manager. If not, see <https://www.gnu.org/licenses/>
 */

/**
 * \file          jackpatch66.hpp
 *
 *    This module refactors the jackpatch application to replace C code with
 *    C++ code.
 *
 * \library       jackpatch66 application
 * \author        Chris Ahlstrom and other authors; see documentation
 * \date          2025-02-25
 * \updates       2026-12-13
 * \version       $Revision$
 * \license       GNU GPL v2 or above
 *
 *   To do.
 */

#include "nsmd/nsmpatch.hpp"           /* small structs for patch apps     */

#define JACKPATCH66_JACK_SUPPORT
#define JACKPATCH66_LIBLO_SUPPORT

#define JACKPATCH66_APP_TITLE "jackpatch66"
#define JACKPATCH66_CLIENT_NAME "jp66"

#if ! defined JACKPATCH66_VERSION
#define JACKPATCH66_VERSION "1.0.0"
#endif

#if defined JACKPATCH66_JACK_SUPPORT
#include <jack/jack.h>
#else
#error Support for JACK required for this class, install jack2
#endif

#if defined JACKPATCH66_LIBLO_SUPPORT
#include <lo/lo.h>                      /* library for the OSC protocol     */
#else
#error Support for liblo required for this class, install liblo-dev
#endif

#include <jack/ringbuffer.h>

#define JACK_RINGBUFFER_SIZE    (1024 * 8)
#define OSC_NAME(name)          osc_ ## name

#endif          // defined NSM66D_JACKPATCH66_HPP

/*
 * jackpatch66.hpp
 *
 * vim: sw=4 ts=4 wm=4 et ft=cpp
 */

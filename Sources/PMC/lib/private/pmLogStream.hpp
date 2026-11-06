/*
 * Copyright (c) 2024, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause
 * Clear License was not distributed with this source code in the LICENSE file,
 * you can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If
 * the Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */

#pragma once

#include <filesystem>
#include <fstream>
#include <ostream>
#include <type_traits>

#define PMC_VERBOSE_ENABLED 0

namespace pmc {

//===========================================================================
// A null stream that does so little it can be compiled away

class NullLogStream {
public:
  constexpr explicit NullLogStream(std::streambuf*) noexcept {}

  constexpr std::nullptr_t rdbuf() const noexcept { return {}; }
  constexpr std::nullptr_t rdbuf(std::streambuf*) const noexcept { return {}; }

  constexpr NullLogStream& flush() noexcept { return *this; }

protected:
  NullLogStream(const NullLogStream&) = delete;
  NullLogStream& operator=(const NullLogStream&) = delete;
};

//===========================================================================
// A null stream that does so little it can be compiled away

class NullLogFileStream : public NullLogStream {
public:
  constexpr NullLogFileStream() noexcept : NullLogStream {nullptr} {}

  template<typename T>
  explicit constexpr NullLogFileStream(
    const T&, std::ios_base::openmode = std::ios_base::out) noexcept
    : NullLogStream(nullptr)
  {}

  constexpr NullLogFileStream(NullLogFileStream&&) noexcept
    : NullLogStream {nullptr}
  {}

  constexpr NullLogFileStream(const NullLogFileStream&) = delete;

  constexpr NullLogFileStream& operator=(NullLogFileStream&&) noexcept
  {
    return *this;
  }

  constexpr bool
  is_open() const noexcept { return false; }

  template<typename T>
  constexpr void
  open(const T&, std::ios_base::openmode = std::ios_base::out) const noexcept
  {}

  constexpr void close() const noexcept {}
};

//---------------------------------------------------------------------------

template<typename T>
[[gnu::always_inline, gnu::artificial]] inline constexpr NullLogStream&
operator<<(NullLogStream& os, const T&) noexcept
{
  return os;
}

//============================================================================

template<typename Arg, typename... Args>
std::filesystem::path
toLogFileName(Arg&& first, Args&&... args)
{
#if PMC_VERBOSE_ENABLED
  std::filesystem::path path {first};
  (
    [&] {
      path.concat("_");
      if constexpr (std::is_convertible_v<Args, const char*>)
        path.concat(args);
      else
        path.concat(std::to_string(args));
    }(),
    ...);
  path.concat(".txt");
  return path;
#else
  return {};
#endif
}

//===========================================================================

#if PMC_VERBOSE_ENABLED
using LogStream = std::ostream;
using LogFileStream = std::ofstream;
#else
using LogStream = NullLogStream;
using LogFileStream = NullLogFileStream;
#endif

//============================================================================

}  // namespace pmc

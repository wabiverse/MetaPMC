/*
 * Copyright (c) 2026, Alliance for Open Media. All rights reserved
 *
 * This source code is subject to the terms of the BSD 3-Clause Clear License
 * and the Alliance for Open Media Patent License 1.0. If the BSD 3-Clause Clear
 * License was not distributed with this source code in the LICENSE file, you
 * can obtain it at aomedia.org/license/software-license/bsd-3-c-c/.  If the
 * Alliance for Open Media Patent License 1.0 was not distributed with this
 * source code in the PATENTS file, you can obtain it at
 * aomedia.org/license/patent-license/.
 */
#pragma once

// NB: These wrappers can be disabled by setting =DPMC_NO_CHECKEDWRAPPERS=1
#if !PMC_NO_CHECKEDWRAPPERS

#include <array>
#include <vector>

namespace pmc::std {

//=============================================================================

// Wraper around std::vector to enforce bounds checking on all array indexing
template <class T, class Allocator = ::std::allocator<T> >
struct vector : public ::std::vector<T, Allocator> {
  using BaseT = ::std::vector<T,Allocator>;
  using typename BaseT::allocator_type;
  using typename BaseT::value_type;
  using typename BaseT::reference;
  using typename BaseT::const_reference;
  using typename BaseT::size_type;
  using typename BaseT::difference_type;
  using typename BaseT::pointer;
  using typename BaseT::const_pointer;
  using typename BaseT::iterator;
  using typename BaseT::const_iterator;
  using typename BaseT::reverse_iterator;
  using typename BaseT::const_reverse_iterator;

  vector(::std::initializer_list<value_type> il) : BaseT(il) {}

  template<typename... Ts>
  vector(Ts&&... args) : BaseT(::std::forward<Ts>(args)...) {}

  reference operator[](size_type n) { return this->at(n); }
  const_reference operator[](size_type n) const { return this->at(n); }
};

//=============================================================================

template <class T, size_t N>
struct array : public ::std::array<T, N> {
  using BaseT = ::std::array<T, N>;
  using typename BaseT::value_type;
  using typename BaseT::reference;
  using typename BaseT::const_reference;
  using typename BaseT::size_type;
  using typename BaseT::difference_type;
  using typename BaseT::pointer;
  using typename BaseT::const_pointer;
  using typename BaseT::iterator;
  using typename BaseT::const_iterator;
  using typename BaseT::reverse_iterator;
  using typename BaseT::const_reverse_iterator;

  constexpr reference operator[](size_type n) { return this->at(n); }
  constexpr const_reference operator[](size_type n) const {return this->at(n);}
};

//=============================================================================

// Otherwise alias pmc::std to ::std
using namespace ::std;

//=============================================================================

}  // namespace pmc::std

#endif  // !PMC_NO_CHECKEDWRAPPERS

// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/UnwindCheck.h"
#include <boost/test/unit_test.hpp>
#include <stdexcept>

namespace {
/// A scope that draws when it ends, as the scopes of the graphics mod: counts how often it finished
class FinishingScope
{
public:
    explicit FinishingScope(unsigned& numFinished) : numFinished_(numFinished) {}
    ~FinishingScope()
    {
        if(!unwind_.isUnwinding())
            numFinished_++;
    }
    FinishingScope(const FinishingScope&) = delete;
    FinishingScope& operator=(const FinishingScope&) = delete;

private:
    unsigned& numFinished_;
    graphicsMod::UnwindCheck unwind_;
};

/// Opens a FinishingScope in its destructor
class ScopeInDestructor
{
public:
    explicit ScopeInDestructor(unsigned& numFinished) : numFinished_(numFinished) {}
    ~ScopeInDestructor() { const FinishingScope scope(numFinished_); }
    ScopeInDestructor(const ScopeInDestructor&) = delete;
    ScopeInDestructor& operator=(const ScopeInDestructor&) = delete;

private:
    unsigned& numFinished_;
};
} // namespace

BOOST_AUTO_TEST_SUITE(UnwindCheckTests)

BOOST_AUTO_TEST_CASE(ScopeFinishesWhenLeftNormally)
{
    unsigned numFinished = 0;
    {
        const FinishingScope scope(numFinished);
    }
    BOOST_TEST(numFinished == 1u);
}

BOOST_AUTO_TEST_CASE(ScopeLeftByExceptionDoesNotFinish)
{
    unsigned numFinished = 0;
    BOOST_CHECK_THROW(
      {
          const FinishingScope outer(numFinished);
          const FinishingScope inner(numFinished);
          throw std::runtime_error("fault in drawing");
      },
      std::runtime_error);
    BOOST_TEST(numFinished == 0u);
}

BOOST_AUTO_TEST_CASE(ScopeOpenedWhileUnwindingFinishes)
{
    // A destructor that runs during the unwinding draws with a scope of its own: that scope ends normally
    unsigned numFinished = 0;
    BOOST_CHECK_THROW(
      {
          const ScopeInDestructor object(numFinished);
          throw std::runtime_error("fault in drawing");
      },
      std::runtime_error);
    BOOST_TEST(numFinished == 1u);
}

BOOST_AUTO_TEST_CASE(ScopeOpenedInCatchBlockFinishes)
{
    unsigned numFinished = 0;
    try
    {
        throw std::runtime_error("fault in drawing");
    } catch(const std::runtime_error&)
    {
        const FinishingScope scope(numFinished);
    }
    BOOST_TEST(numFinished == 1u);
}

BOOST_AUTO_TEST_SUITE_END()

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cstdlib>

#include "domains/media/libs/audio/testing/page.h"

namespace audio::testing {
namespace {

TEST(PageTest, WhatItNamesExists) {
  EXPECT_THAT(Problems(std::getenv("PAGE")), ::testing::IsEmpty());
}

}  // namespace
}  // namespace audio::testing

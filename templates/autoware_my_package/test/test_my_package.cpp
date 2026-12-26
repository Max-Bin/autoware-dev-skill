// Copyright 2026 The Autoware Contributors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "my_package.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>

using autoware::my_package::MyPackage;

TEST(MyPackage, StopDistance)
{
  const MyPackage core({2.0});
  EXPECT_DOUBLE_EQ(core.calc_stop_distance(0.0).value(), 0.0);
  EXPECT_DOUBLE_EQ(core.calc_stop_distance(10.0).value(), 25.0);
}

TEST(MyPackage, RejectsInvalidInput)
{
  EXPECT_THROW(MyPackage({0.0}), std::invalid_argument);
  EXPECT_FALSE(
    MyPackage({2.0}).calc_stop_distance(std::numeric_limits<double>::quiet_NaN()).has_value());
}

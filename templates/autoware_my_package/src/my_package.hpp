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

#ifndef MY_PACKAGE_HPP_
#define MY_PACKAGE_HPP_

#include <optional>

namespace autoware::my_package
{

struct MyPackageParameters
{
  double max_deceleration;  // [m/s^2], positive
};

/// Algorithm only. No node, publisher, or clock in here, so tests need no ROS communication.
class MyPackage
{
public:
  /// @throws std::invalid_argument if max_deceleration is not positive
  explicit MyPackage(const MyPackageParameters & params);

  /// @return stop distance [m], or std::nullopt if the velocity is not finite
  [[nodiscard]] std::optional<double> calc_stop_distance(double velocity) const;

private:
  MyPackageParameters params_;
};

}  // namespace autoware::my_package

#endif  // MY_PACKAGE_HPP_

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

#include <cmath>
#include <optional>
#include <stdexcept>

namespace autoware::my_package
{

MyPackage::MyPackage(const MyPackageParameters & params) : params_(params)
{
  if (!(params_.max_deceleration > 0.0)) {
    throw std::invalid_argument("max_deceleration must be positive");
  }
}

std::optional<double> MyPackage::calc_stop_distance(const double velocity) const
{
  if (!std::isfinite(velocity)) {
    return std::nullopt;
  }
  return velocity * velocity / (2.0 * params_.max_deceleration);
}

}  // namespace autoware::my_package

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

#ifndef MY_PACKAGE_NODE_HPP_
#define MY_PACKAGE_NODE_HPP_

#include "my_package.hpp"

#include <autoware_utils_rclcpp/polling_subscriber.hpp>
#include <rclcpp/rclcpp.hpp>

#include <autoware_internal_debug_msgs/msg/float64_stamped.hpp>
#include <nav_msgs/msg/odometry.hpp>

#include <memory>

namespace autoware::my_package
{

class MyPackageNode : public rclcpp::Node
{
public:
  explicit MyPackageNode(const rclcpp::NodeOptions & node_options);

private:
  void on_timer();

  autoware_utils_rclcpp::InterProcessPollingSubscriber<nav_msgs::msg::Odometry> odometry_sub_{
    this, "~/input/odometry"};
  rclcpp::Publisher<autoware_internal_debug_msgs::msg::Float64Stamped>::SharedPtr
    stop_distance_pub_;
  std::unique_ptr<MyPackage> core_;
  rclcpp::TimerBase::SharedPtr timer_;
};

}  // namespace autoware::my_package

#endif  // MY_PACKAGE_NODE_HPP_

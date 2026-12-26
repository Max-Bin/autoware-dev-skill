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

#include "my_package_node.hpp"

#include <rclcpp/rclcpp.hpp>

#include <autoware_internal_debug_msgs/msg/float64_stamped.hpp>
#include <nav_msgs/msg/odometry.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <optional>

using autoware_internal_debug_msgs::msg::Float64Stamped;
using nav_msgs::msg::Odometry;

TEST(MyPackageNode, PublishesStopDistance)
{
  rclcpp::init(0, nullptr);
  {
    const auto options = rclcpp::NodeOptions{}
                           .append_parameter_override("max_deceleration", 2.0)
                           .append_parameter_override("update_rate", 50.0);
    const auto node = std::make_shared<autoware::my_package::MyPackageNode>(options);
    const auto test_node = std::make_shared<rclcpp::Node>("test_node");

    std::optional<double> received;
    const auto pub = test_node->create_publisher<Odometry>("/my_package/input/odometry", 1);
    const auto sub = test_node->create_subscription<Float64Stamped>(
      "/my_package/output/stop_distance", 1,
      [&received](const Float64Stamped::ConstSharedPtr msg) { received = msg->data; });

    Odometry odometry;
    odometry.twist.twist.linear.x = 10.0;

    rclcpp::executors::SingleThreadedExecutor executor;
    executor.add_node(node);
    executor.add_node(test_node);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!received && std::chrono::steady_clock::now() < deadline) {
      pub->publish(odometry);  // repeat: discovery may still be running
      executor.spin_some(std::chrono::milliseconds(20));
      rclcpp::sleep_for(std::chrono::milliseconds(10));
    }

    ASSERT_TRUE(received.has_value());
    EXPECT_DOUBLE_EQ(*received, 25.0);
  }
  rclcpp::shutdown();
}

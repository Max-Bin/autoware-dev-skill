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

#include <functional>
#include <memory>

namespace autoware::my_package
{

MyPackageNode::MyPackageNode(const rclcpp::NodeOptions & node_options)
: Node("my_package", node_options),
  stop_distance_pub_(
    create_publisher<autoware_internal_debug_msgs::msg::Float64Stamped>(
      "~/output/stop_distance", rclcpp::QoS{1}))
{
  // No default values: a parameter missing from the YAML file must fail at startup.
  MyPackageParameters params{};
  params.max_deceleration = declare_parameter<double>("max_deceleration");
  core_ = std::make_unique<MyPackage>(params);

  // rclcpp::create_timer follows use_sim_time. create_wall_timer does not.
  const auto period = rclcpp::Rate(declare_parameter<double>("update_rate")).period();
  timer_ =
    rclcpp::create_timer(this, get_clock(), period, std::bind(&MyPackageNode::on_timer, this));
}

void MyPackageNode::on_timer()
{
  const auto odometry = odometry_sub_.take_data();
  if (!odometry) {
    RCLCPP_INFO_THROTTLE(get_logger(), *get_clock(), 5000, "Waiting for odometry.");
    return;
  }

  const auto stop_distance = core_->calc_stop_distance(odometry->twist.twist.linear.x);
  if (!stop_distance) {
    RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 5000, "Velocity is not finite.");
    return;
  }

  autoware_internal_debug_msgs::msg::Float64Stamped output;
  output.stamp = odometry->header.stamp;
  output.data = *stop_distance;
  stop_distance_pub_->publish(output);
}

}  // namespace autoware::my_package

#include <rclcpp_components/register_node_macro.hpp>
RCLCPP_COMPONENTS_REGISTER_NODE(autoware::my_package::MyPackageNode)

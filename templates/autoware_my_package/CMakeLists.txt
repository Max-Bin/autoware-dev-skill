cmake_minimum_required(VERSION 3.14)
project(autoware_my_package)

find_package(autoware_cmake REQUIRED)
autoware_package()

ament_auto_add_library(${PROJECT_NAME} SHARED
  src/my_package.cpp
  src/my_package_node.cpp
)

rclcpp_components_register_node(${PROJECT_NAME}
  PLUGIN "autoware::my_package::MyPackageNode"
  EXECUTABLE ${PROJECT_NAME}_node
)

if(BUILD_TESTING)
  # Pure algorithm test: no ROS communication.
  ament_auto_add_gtest(test_${PROJECT_NAME}
    test/test_my_package.cpp
  )
  target_link_libraries(test_${PROJECT_NAME} ${PROJECT_NAME})
  target_include_directories(test_${PROJECT_NAME} PRIVATE src)

  # Node test: isolated so that parallel tests do not see each other's topics.
  ament_add_ros_isolated_gtest(test_${PROJECT_NAME}_node
    test/test_my_package_node.cpp
  )
  target_link_libraries(test_${PROJECT_NAME}_node ${PROJECT_NAME})
  target_include_directories(test_${PROJECT_NAME}_node PRIVATE src)
endif()

autoware_ament_auto_package(
  INSTALL_TO_SHARE
    config
    launch
)

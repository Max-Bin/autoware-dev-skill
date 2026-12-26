# Autoware Architecture Reference

Checked against Autoware 2.1.1 and the public `main` branches in December 2026 (`autoware_core` 1.10.x, `autoware_universe` 0.53.x). Names move between releases: when the workspace disagrees with this page, the workspace is right.

## Table of Contents
- [Repositories](#repositories)
- [Launch tree](#launch-tree)
- [Data flow](#data-flow)
- [Where the code lives](#where-the-code-lives)
- [Mode management and fail-safe](#mode-management-and-fail-safe)
- [AD API](#ad-api)
- [Component interface specs](#component-interface-specs)
- [Agnocast](#agnocast)

## Repositories

`autoware` is a meta-repository. It holds no node code, only `.repos` files, Ansible roles, and Dockerfiles. `vcs import` puts the real sources under `src/`.

| File in `autoware/repositories/` | Purpose |
|---|---|
| `autoware.repos` | Pinned versions of everything in a release |
| `autoware-nightly.repos` | Overlay that moves core, universe, and launch to `main` |
| `simulator.repos`, `tools.repos` | Optional: `scenario_simulator_v2`, `autoware_tools` |
| `extra-packages.repos` | Optional hardware drivers |
| `autoware-lyrical.repos` | On `main` only. Source builds of packages with no ROS 2 Lyrical binary yet |

Older releases keep `autoware.repos` at the repository root. Check which layout the workspace has before giving a command.

| Repository | Content |
|---|---|
| `autoware_core` | Stable base packages with a higher quality bar |
| `autoware_universe` | The wider set of nodes: ML perception, planners, system, simulators |
| `autoware_launch` | Launch files **and the parameters that are really used at runtime** |
| `autoware_msgs`, `autoware_adapi_msgs`, `autoware_internal_msgs` | Messages: component interfaces, AD API, internal and debug |
| `autoware_utils`, `autoware_cmake`, `autoware_lanelet2_extension` | Shared libraries and build macros |
| `autoware_cuda` | Shared CUDA and TensorRT libraries, such as `autoware_tensorrt_common`. They were in universe before |
| `agnocast` | Optional zero-copy middleware |
| `autoware_tools` | Debug, analysis, and evaluation tools |
| [Autoware Index](https://index.autoware.org/) | Registry of community packages. A package missing from universe may have moved here |

A package can move from universe to core. If a path is not where you expect, search by package name: `colcon list | grep <name>`.

## Launch tree

```
planning_simulator.launch.xml ─┐
logging_simulator.launch.xml  ─┼─> autoware.launch.xml
e2e_simulator.launch.xml      ─┘     └─> launch/components/component_<name>.launch.xml
                                          └─> autoware_universe_launch/autoware_<name>_launch
                                               ├─> node packages in core / universe
                                               └─> autoware_universe_launch/autoware_<name>_config  (parameters)
```

- To run a subset, set `launch_<component>:=false` on `autoware.launch.xml`. On `logging_simulator.launch.xml` the arguments are `sensing`, `localization`, `perception`, `planning`, `control`, and so on.
- `planning_module_preset` and `control_module_preset` select a YAML file in `config/preset/`. That file decides which modules start.
- The system component is an exception. In 2.1.1 its launch file is in `tier4_system_launch`, and its parameters are in `autoware_launch/config/system/`. On `main` both are in `autoware_system_launch`.
- `planning_setting` selects `rule_based` (default) or `diffusion_planner`.

## Data flow

```
Sensing ──> Perception ──> Planning ──> Control ──> command gate ──> Vehicle interface
   └──> Localization ──────────┴────────────┘
Map ──> Localization, Perception, Planning
```

| Stage | Main steps | Output |
|---|---|---|
| Sensing | Distortion correction, filtering, concatenation of LiDARs | Point clouds, images, IMU |
| Localization | `pose_initializer` gives the first pose. NDT matches the scan to the map. The EKF fuses NDT pose with gyro and wheel twist | `/localization/kinematic_state`, TF `map` → `base_link` |
| Perception | Detection, tracking, prediction. Ground segmentation gives the obstacle cloud. Traffic lights run separately | `/perception/object_recognition/objects`, `/perception/obstacle_segmentation/pointcloud` |
| Planning | Mission planner → behavior path → behavior velocity → motion velocity → velocity smoother | `/planning/trajectory` |
| Control | Lateral and longitudinal controller, then the command gate | `/control/command/control_cmd` |

## Where the code lives

| Area | `autoware_core` | `autoware_universe` |
|---|---|---|
| Localization | `autoware_ndt_scan_matcher`, `autoware_ekf_localizer`, `autoware_pose_initializer`, `autoware_gyro_odometer`, `autoware_stop_filter`, `autoware_twist2accel` | `autoware_localization_error_monitor`, `autoware_pose_estimator_arbiter`, `autoware_pose_instability_detector`, `yabloc` |
| Sensing | `autoware_crop_box_filter`, `autoware_downsample_filters`, `autoware_gnss_poser`, `autoware_vehicle_velocity_converter` | `autoware_pointcloud_preprocessor` and others |
| Perception | `autoware_ground_filter`, `autoware_euclidean_cluster_object_detector`, `autoware_perception_objects_converter` | ML detectors, `autoware_multi_object_tracker`, `autoware_map_based_prediction`, traffic light packages |
| Planning | `autoware_mission_planner`, `autoware_path_generator`, `autoware_route_handler`, `autoware_velocity_smoother`, stop line and obstacle stop modules | `behavior_path_planner/*`, `behavior_velocity_planner/*`, `motion_velocity_planner/*`, `planning_validator`, `autoware_diffusion_planner`, freespace planner |
| Control | `autoware_simple_pure_pursuit`, `autoware_command_gate` | `autoware_trajectory_follower_node`, `autoware_mpc_lateral_controller`, `autoware_pid_longitudinal_controller`, `autoware_control_validator`, `autoware_autonomous_emergency_braking` |
| System | – | `autoware_diagnostic_graph_aggregator`, `autoware_mrm_handler`, `autoware_component_state_monitor`, `autoware_topic_state_monitor`, `autoware_processing_time_checker` |
| API | `autoware_default_adapi`, `autoware_adapi_specs` | – |

The three planner frameworks are plugin hosts. Each `*_module` package is one scene module. Put new behavior in a module, not in the host.

| Framework | Changes | Module examples |
|---|---|---|
| `behavior_path_planner` | The path shape | lane change, static obstacle avoidance, start planner, goal planner |
| `behavior_velocity_planner` | Velocity, from map rules | crosswalk, intersection, traffic light, stop line |
| `motion_velocity_planner` | Velocity, from obstacles | obstacle stop, cruise, slow down, run out, out of lane |

## Mode management and fail-safe

1. Nodes publish `/diagnostics`.
2. `autoware_diagnostic_graph_aggregator` combines them into a graph, defined in `autoware_launch/config/system/diagnostics/*.yaml` (on `main`: `autoware_system_launch/config/diagnostics/`). The top units are the modes, such as `/autoware/modes/autonomous`.
3. If the autonomous unit is not OK, autonomous mode is not available. If the vehicle is already driving, the system starts a minimum risk maneuver (MRM).
4. Which node decides depends on the version. Check with `ros2 node list`:

| | Command gate | Mode and MRM decision |
|---|---|---|
| 2.1.1, default | `autoware_vehicle_cmd_gate` | `autoware_mrm_handler` |
| 2.1.1 with `use_control_command_gate:=true` | `autoware_control_command_gate` | `autoware_command_mode_decider`, `autoware_command_mode_switcher` |
| `main` | `autoware_control_command_gate` | `autoware_driving_mode_manager` |

Most "it will not engage" and "it stopped for no reason" reports are answered by this graph. See [debugging-guide.md](debugging-guide.md#cannot-engage-or-unexpected-stop).

## AD API

The AD API (`/api/...`, types in `autoware_adapi_v1_msgs`) is the stable external interface. Applications and test scripts should use it, not internal topics.

| Purpose | Name |
|---|---|
| Initialize pose | `/api/localization/initialize`, `/api/localization/initialization_state` |
| Set or clear route | `/api/routing/set_route_points`, `/api/routing/set_route`, `/api/routing/clear_route`, `/api/routing/state` |
| Change mode | `/api/operation_mode/change_to_autonomous`, `/api/operation_mode/change_to_stop`, `/api/operation_mode/state` |
| MRM state | `/api/fail_safe/mrm_state` |
| Why it slows down or steers | `/api/planning/velocity_factors`, `/api/planning/steering_factors` |

## Component interface specs

`autoware_component_interface_specs` (core) defines the interfaces between components: name, type, and QoS. All of them are RELIABLE.

```cpp
#include <autoware/component_interface_specs/localization.hpp>
#include <autoware/component_interface_specs/utils.hpp>

using KinematicState = autoware::component_interface_specs::localization::KinematicState;
pub_ = create_publisher<KinematicState::Message>(
  KinematicState::name, autoware::component_interface_specs::get_qos<KinematicState>());
```

**The spec name is not always the topic you see at runtime.** `autoware_launch` remaps some of them:

| Spec name | Name in the `autoware_launch` system |
|---|---|
| `/map/point_cloud_map` | `/map/pointcloud_map` |
| `/planning/route` | `/planning/mission_planning/route` |

Confirm with `ros2 topic list` before you write a subscriber or a rosbag filter. When you change a spec, update its domain `Version` and the `Specs` tuple too. `autoware_interface_spec_lint` checks both.

**Sensing** (`sensing.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `VehicleVelocityConverterTwist` | `/sensing/vehicle_velocity_converter/twist_with_covariance` | `geometry_msgs/msg/TwistWithCovarianceStamped` | volatile, depth 10 |

**Localization** (`localization.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `Initialize` | `/localization/initialize` | `autoware_localization_msgs/srv/InitializeLocalization` | service |
| `InitializationState` | `/localization/initialization_state` | `autoware_adapi_v1_msgs/msg/LocalizationInitializationState` | transient_local, depth 1 |
| `KinematicState` | `/localization/kinematic_state` | `nav_msgs/msg/Odometry` | volatile, depth 1 |
| `Acceleration` | `/localization/acceleration` | `geometry_msgs/msg/AccelWithCovarianceStamped` | volatile, depth 1 |

**Map** (`map.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `MapProjectorInfo` | `/map/map_projector_info` | `autoware_map_msgs/msg/MapProjectorInfo` | transient_local, depth 1 |
| `PointCloudMap` | `/map/point_cloud_map` | `sensor_msgs/msg/PointCloud2` | transient_local, depth 1 |
| `VectorMap` | `/map/vector_map` | `autoware_map_msgs/msg/LaneletMapBin` | transient_local, depth 1 |
| `GetDifferentialPointCloudMap` | `/map/get_differential_pointcloud_map` | `autoware_map_msgs/srv/GetDifferentialPointCloudMap` | service |
| `GetPartialPointCloudMap` | `/map/get_partial_pointcloud_map` | `autoware_map_msgs/srv/GetPartialPointCloudMap` | service |

**Perception** (`perception.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `ObjectRecognition` | `/perception/object_recognition/objects` | `autoware_perception_msgs/msg/PredictedObjects` | volatile, depth 1 |
| `TrafficSignals` | `/perception/traffic_light_recognition/traffic_signals` | `autoware_perception_msgs/msg/TrafficLightGroupArray` | volatile, depth 1 |
| `TrackedObjects` | `/perception/object_recognition/tracking/objects` | `autoware_perception_msgs/msg/TrackedObjects` | volatile, depth 1 |

**Planning** (`planning.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `SetLaneletRoute` | `/planning/set_lanelet_route` | `autoware_planning_msgs/srv/SetLaneletRoute` | service |
| `SetWaypointRoute` | `/planning/set_waypoint_route` | `autoware_planning_msgs/srv/SetWaypointRoute` | service |
| `ClearRoute` | `/planning/clear_route` | `autoware_planning_msgs/srv/ClearRoute` | service |
| `RouteState` | `/planning/route_state` | `autoware_planning_msgs/msg/RouteState` | transient_local, depth 1 |
| `LaneletRoute` | `/planning/route` | `autoware_planning_msgs/msg/LaneletRoute` | transient_local, depth 1 |
| `Trajectory` | `/planning/trajectory` | `autoware_planning_msgs/msg/Trajectory` | volatile, depth 1 |

**Control** (`control.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `ControlCommand` | `/control/command/control_cmd` | `autoware_control_msgs/msg/Control` | volatile, depth 1 |
| `GearCommand` | `/control/command/gear_cmd` | `autoware_vehicle_msgs/msg/GearCommand` | volatile, depth 1 |
| `TurnIndicatorsCommand` | `/control/command/turn_indicators_cmd` | `autoware_vehicle_msgs/msg/TurnIndicatorsCommand` | volatile, depth 1 |
| `HazardLightsCommand` | `/control/command/hazard_lights_cmd` | `autoware_vehicle_msgs/msg/HazardLightsCommand` | volatile, depth 1 |
| `PredictedTrajectory` | `/control/trajectory_follower/lateral/predicted_trajectory` | `autoware_planning_msgs/msg/Trajectory` | volatile, depth 1 |
| `ControlModeRequest` | `/control/control_mode_request` | `autoware_vehicle_msgs/srv/ControlModeCommand` | service |

**Vehicle** (`vehicle.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `VelocityStatus` | `/vehicle/status/velocity_status` | `autoware_vehicle_msgs/msg/VelocityReport` | volatile, depth 1 |
| `SteeringStatus` | `/vehicle/status/steering_status` | `autoware_vehicle_msgs/msg/SteeringReport` | volatile, depth 1 |
| `GearStatus` | `/vehicle/status/gear_status` | `autoware_vehicle_msgs/msg/GearReport` | volatile, depth 1 |
| `TurnIndicatorStatus` | `/vehicle/status/turn_indicators_status` | `autoware_vehicle_msgs/msg/TurnIndicatorsReport` | volatile, depth 1 |
| `HazardLightStatus` | `/vehicle/status/hazard_lights_status` | `autoware_vehicle_msgs/msg/HazardLightsReport` | volatile, depth 1 |
| `ControlModeStatus` | `/vehicle/status/control_mode` | `autoware_vehicle_msgs/msg/ControlModeReport` | volatile, depth 1 |

**System** (`system.hpp`)

| Struct | Name | Type | QoS |
|---|---|---|---|
| `ChangeAutowareControl` | `/system/operation_mode/change_autoware_control` | `autoware_system_msgs/srv/ChangeAutowareControl` | service |
| `ChangeOperationMode` | `/system/operation_mode/change_operation_mode` | `autoware_system_msgs/srv/ChangeOperationMode` | service |
| `OperationModeState` | `/system/operation_mode/state` | `autoware_adapi_v1_msgs/msg/OperationModeState` | transient_local, depth 1 |
| `MrmState` | `/system/fail_safe/mrm_state` | `autoware_adapi_v1_msgs/msg/MrmState` | volatile, depth 1 |

To regenerate this list: `grep -rn 'name\[\]' src/core/autoware_core/common/autoware_component_interface_specs/include`.

## Agnocast

[Agnocast](https://autowarefoundation.github.io/agnocast_doc/main/) is a zero-copy publish/subscribe middleware for all ROS 2 message types. It runs next to the normal RMW. It needs a kernel module and a heap hook library loaded through `LD_PRELOAD`.

- It is **off by default**. `ENABLE_AGNOCAST=1` must be set **at build time and at run time**. Changing it after a build needs a rebuild of the packages that use it.
- Install with the Ansible tag: `ansible-playbook autoware.dev_env.install_dev_env --tags agnocast --ask-become-pass`.
- Nodes integrate through `autoware_agnocast_wrapper`, not through the Agnocast API directly. See [development-guide.md](development-guide.md#agnocast-support).
- `ros2 topic` tools do not see everything on the Agnocast side. The `ros2agnocast` package adds verbs such as `ros2 topic list_agnocast`, `info_agnocast`, `echo_agnocast`, and `hz_agnocast`.
- A node that derives from `agnocast_wrapper::Node` cannot be loaded into a component container while Agnocast is enabled. It runs as its own process.

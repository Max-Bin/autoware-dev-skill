# Autoware Debugging Guide

## Table of Contents
- [Method](#method)
- [Build failures](#build-failures)
- [Startup and communication](#startup-and-communication)
- [Cannot engage, or unexpected stop](#cannot-engage-or-unexpected-stop)
- [Localization](#localization)
- [Perception](#perception)
- [Planning and control](#planning-and-control)
- [Slow nodes and latency](#slow-nodes-and-latency)
- [Crashes](#crashes)
- [Rosbag analysis](#rosbag-analysis)
- [Agnocast](#agnocast)

## Method

1. **Find the first error, not the last.** In a build log and in a launch log, most later errors are consequences.
2. **Follow the data from the output back to the input.** At each topic, check publisher, rate, stamp, and content. The fault is at the first node with good input and bad output.
   ```bash
   ros2 topic info -v <topic>      # who publishes, and the QoS of both sides
   ros2 topic hz <topic>           # rate
   ros2 topic delay <topic>        # age of the stamp
   ros2 topic echo --once <topic>
   ```
3. **Compare with a working version.** If it worked before, look at the diff first: `vcs export --exact src` in both workspaces, then `git log A..B` in the repositories that changed. Also compare the parameters in `autoware_launch`. An error that is also in the good run is not the cause.
4. **Change one thing at a time,** and reproduce the failure before you test a fix.

## Build failures

| Symptom | Cause | Fix |
|---|---|---|
| `Could not find a package configuration file provided by "X"` | Dependency not installed, or `src/` does not match `.repos` | `vcs import src < repositories/autoware.repos`, then `vcs pull src`, then `rosdep install -y --from-paths src --ignore-src --rosdistro $ROS_DISTRO`. Delete `build/<pkg>` to clear the CMake cache |
| Missing `*_msgs/msg/*.hpp`, or a missing message field | You updated one repository, but not the message repositories | Align all of `src/` to the same `.repos` file |
| It worked yesterday, and now fails after an update | Old build files, or a package that moved to another repository and now exists twice | `colcon list` to find duplicates. Then remove `build/ install/ log/`. If needed, import into an empty `src/` |
| `no member named ...`, but the member exists in `src/` | An installed `ros-<distro>-autoware-*` package hides the workspace header | `dpkg -l \| grep ros-$ROS_DISTRO-autoware`, then remove the package that you also build from source |
| `Cannot locate rosdep definition for [autoware_x]` | `package.xml` names a package that is not in the workspace | Fix the name, or import the repository that contains it |
| Compiler killed, or the computer freezes | Out of memory | `MAKEFLAGS="-j4" colcon build --parallel-workers 2 ...`, and add 16–32 GB of swap |
| Warning fails the build (`-Werror`) with a new compiler | `autoware_package()` makes warnings errors | To continue locally: `--cmake-args -DCMAKE_COMPILE_WARNING_AS_ERROR=OFF` (CMake 3.24+). Fix the warning before a PR |
| Very long `boost::geometry` template error | A lanelet2 geometry header is missing, or a 3D lanelet object is used | Include `<lanelet2_core/geometry/Lanelet.h>` or similar before the call. Convert with `lanelet::utils::to2D(...)` or `.polygon2d()` |
| `spconv is NOT available`, `cumm` not found | The `spconv` package is not installed | Install the NVIDIA part of the playbook, or [spconv_cpp](https://github.com/autowarefoundation/spconv_cpp) for the same CUDA version |
| `externally-managed-environment` from pip (Ubuntu 24.04) | PEP 668 | Use a virtual environment |

**CUDA and TensorRT.** Only the versions in the `cuda` and `tensorrt` Ansible roles are supported (`ansible/roles/*/defaults/main.yaml`). Most version conflicts are solved by `sudo apt-mark unhold` for the CUDA packages, then running the playbook again. Without a GPU, install with `--skip-tags nvidia`. The ML packages check for CUDA at build time and are skipped, so a build without GPU succeeds but **has no ML detector nodes**.

**Useful:** `VERBOSE=1 colcon build --packages-select <pkg> --event-handlers console_cohesion+`. The full output is in `log/latest_build/<pkg>/stdout_stderr.log`.

## Startup and communication

### `failed to create domain` / `Failed to find a free participant index`

On Jazzy, `rmw_cyclonedds_cpp` allows only about 32 participants for each host. Autoware needs more. In `cyclonedds.xml`:

```xml
<Discovery>
  <ParticipantIndex>none</ParticipantIndex>
</Discovery>
```

If the message stays, check `sysctl net.core.rmem_max`. The recommended XML asks for a 10 MB receive buffer. Use the complete [recommended DDS settings](https://docs.autoware.org/main/installation/additional-settings-for-developers/network-configuration/dds-settings/).

### A topic has no data

1. **No publisher.** The node did not start, crashed, or uses another name. Search the launch log for `process has died`. Check the remaps.
2. **QoS mismatch.** `ros2 topic info -v` shows it. A RELIABLE subscriber gets nothing from a BEST_EFFORT publisher. A `transient_local` subscriber gets nothing from a `volatile` publisher.
3. **Latched topic.** Map, route, and mode state are published once. Use `ros2 topic echo --qos-durability transient_local --qos-reliability reliable <topic>`.
4. **Large messages are lost** (point clouds, images, vector map), but small topics work: the kernel buffers and `cyclonedds.xml` are not tuned, or multicast is off on `lo`.
5. **A bag topic is skipped.** `ros2 bag play` ignores a topic if its message package is not sourced, and only warns: `Ignoring a topic`. Source `install/setup.bash` in that terminal too.
6. **Different `ROS_DOMAIN_ID` or `RMW_IMPLEMENTATION`** in the two terminals.

Topics that you did not start, or markers that flicker: another computer on the network uses the same domain. Bind CycloneDDS to `lo`. Do not set `ROS_LOCALHOST_ONLY=1`. It does not work correctly with CycloneDDS.

### `Statically typed parameter 'x' must be initialized`

The parameter is missing from the YAML file that was really loaded. That file is usually in `autoware_launch`, not in the node package. It often happens when the node is newer than `autoware_launch`.

If it is `wheel_radius` in RViz, and the file is correct, check the locale. A decimal comma locale breaks number parsing. Start with `LC_ALL=C`.

### The map does not load

- Use `$HOME` in `map_path`, not `~`.
- Search the log for `No such file or directory` and `No lanelet2 map files found`.
- The map needs `lanelet2_map.osm`, `pointcloud_map.pcd` (a file or a directory), and `map_projector_info.yaml`. A divided point cloud map also needs `pointcloud_map_metadata.yaml`.
- `projector_type` is case-sensitive: `Local`, not `local`.

### Model files are missing

From 2.0.0, models are in `~/autoware_data/ml_models/<package>/<variant>/`. After an update from 1.9.0 or older, download them again with `--tags artifacts`.

## Cannot engage, or unexpected stop

Start here for "autonomous mode is not available", "change to autonomous fails", and "it stopped, and no planner asked for it".

```bash
ros2 topic echo --once /api/operation_mode/state      # is_autonomous_mode_available
ros2 topic echo --once /api/fail_safe/mrm_state       # state 1 = NORMAL, 2 = MRM_OPERATING
ros2 topic echo --once /api/localization/initialization_state   # 3 = INITIALIZED
ros2 topic echo --once /api/routing/state             # 2 = SET
ros2 launch autoware_diagnostic_graph_utils dump.launch.xml     # live diagnostic graph
```

1. In the dump, find `/autoware/modes/autonomous`.
2. Follow the units that are not OK down to a unit of type `diag`. That is the real cause.
3. The `diag` unit names a node and a status. Look at that status on `/diagnostics`.

- "The target mode is not available. Please check the diagnostics." is this same check, seen from the API.
- STALE counts as an error. A node that never started blocks the mode in the same way as a fault.
- To see the graph definition: `ros2 run autoware_diagnostic_graph_aggregator tree '$(find-pkg-share autoware_launch)/config/system/diagnostics/autoware-main.yaml'`. Keep the single quotes. On `main` the package is `autoware_system_launch` and the directory is `config/diagnostics/`.
- In the planning simulator, a dummy publisher replaces the missing sensor diagnostics (`launch_dummy_diag_publisher:=true`). In the logging simulator it is off, so errors there are normal.
- Most topic checks need 5 Hz or more and no gap longer than 1 s. An overloaded computer causes many of these errors at the same time. Check the CPU load first.
- Which node decides the MRM depends on the version. See [architecture.md](architecture.md#mode-management-and-fail-safe).

If MRM is NORMAL and the vehicle still stops, a planner decided it. See [Planning and control](#planning-and-control).

## Localization

Data path: `/sensing/lidar/concatenated/pointcloud` → crop, voxel grid, and random filters in `/localization/util/` → NDT → EKF → `/localization/kinematic_state`.

NDT status is in `/diagnostics` (`scan_matching_status`). Each value points to a different cause:

| Value | If it is bad |
|---|---|
| `sensor_points_delay_time_sec` | The cloud arrives late. The problem is upstream, in sensing or CPU load |
| `sensor_points_size`, `sensor_points_max_distance` | The cloud is empty or too short. Check the filters |
| `execution_time` (limit 100 ms) | Matching is slow. **Check the build type first**, then CPU load and point count |
| `nearest_voxel_transformation_likelihood` (default threshold 2.3) | Poor match: wrong initial pose, wrong map, wrong LiDAR extrinsics, or the place changed after mapping |
| `iteration_num` | At the maximum (30): the initial guess is too far away |
| `is_succeed_interpolate_initial_pose` | The EKF gives no pose, or time stamps do not match |
| `is_set_map_points` | No map around the vehicle |

- **"The vehicle is not stopped." on initialization:** the check also fails when no twist arrives, or less than 3 s of it. Look at `/sensing/vehicle_velocity_converter/twist_with_covariance` first. The check is active only with `system_run_mode:=online`. If you see it during bag replay, you probably started `autoware.launch.xml` instead of `logging_simulator.launch.xml`.
- **"No InputSource. Please check the input lidar topic":** no scan reached NDT. It is not a matching problem.
- **Never converges, with no error, in a workspace that you built:** the build type is missing. NDT without `-DCMAKE_BUILD_TYPE=Release` is many times too slow.
- **`/localization/util/*` nodes die after the initial pose is set:** these filters share a container with GPU nodes. One crash stops all of them. Find the first exception in `component_container_mt`. It is often a CUDA or TensorRT version mismatch in a perception node, not a localization fault.
- **Score is low in one place only:** compare the scan with the map there in the logging simulator.
- **Drift with NDT OK:** check the inputs of the EKF: IMU, wheel velocity, `/localization/twist_estimator/*`. The EKF diagnostics show when an input is rejected by the Mahalanobis gate or arrives too late.
- **Pose is offset by a constant amount:** check `map_projector_info.yaml`, the sensor kit calibration, and `base_link`.

## Perception

- **No objects:** go through the chain: concatenated cloud → detection → `/perception/object_recognition/tracking/objects` → `/perception/object_recognition/objects`. Prediction also needs the vector map, and tracking needs TF.
- **"Concatenated pointcloud is published but misses some topics":** one LiDAR is late, missing, or has no TF to the output frame. The diagnostic lists which one.
- **TensorRT engine:** the first start builds an engine from the ONNX file. This takes minutes and is not a hang. The engine is built again when the TensorRT version or the tensor shapes change. After a change of GPU, delete the cached engine yourself. To build it in advance, launch the detector with `build_only:=true`.
- **No GPU:** set `lidar_detection_model` to `clustering` in `component_perception.launch.xml`. For traffic lights use the HSV classifier. See [running without CUDA](https://docs.autoware.org/main/tutorials/others/running-autoware-without-cuda/).
- **Empty clouds** are normal input. A node must not crash on them.
- **Wrong point type:** Autoware uses `PointXYZIRC` after the driver, and `PointXYZIRCAEDT` for the raw cloud of each LiDAR. Other layouts are rejected: `The pointcloud layout is not compatible with ...`. Compare the `fields` of the cloud before and after each filter.

## Planning and control

**Which module wants to stop or steer?**

```bash
ros2 topic echo --once /api/planning/velocity_factors
ros2 topic echo --once /api/planning/steering_factors
ros2 topic list | grep /planning/planning_factors     # one topic for each module
ros2 run planning_debug_tools closest_velocity_checker.py   # velocity after each planning stage
```

`planning_debug_tools` is in `autoware_tools`. In RViz, turn on the virtual walls: each wall shows the name of its module.

**No trajectory at all.** Check in order: `/localization/kinematic_state`, `/map/vector_map`, `/planning/mission_planning/route`, `/perception/object_recognition/objects`, `/perception/obstacle_segmentation/pointcloud`. Planning waits for all its inputs, and logs `waiting for <input>` every 5 s.

**Route is rejected.** The API answers only `The planned route is empty.` The real reason is a warning in the log of `mission_planner`, for example `Goal's footprint exceeds lane!`. The goal must be inside a lanelet, along its direction, with space for the vehicle. The lanelets must be connected.

**A module never starts.** Look in the preset (`autoware_planning_config/config/preset/`), then in the module parameters. Some modules need tags in the vector map, for example `detection_area` or `turn_direction`.

**A module plans but waits for approval.** In manual mode it needs approval through RTC. Set `enable_all_modules_auto_mode:=true` in a simulation.

**The trajectory is good and the vehicle does not follow it.** Compare `/planning/trajectory`, `/control/trajectory_follower/control_cmd`, and `/control/command/control_cmd`. If the last two are different, the command gate limits or replaces the command. If they are the same, look at the vehicle interface and `vehicle_info.param.yaml`.

**A parameter change has no effect.** You probably edited the file in the node package. The full system uses the copy in `autoware_launch`. Confirm with `ros2 param get <node> <name>`.

**A distance check silently fails.** Arc-length helpers such as `calcSignedArcLength` can return NaN if all remaining points are at one position, for example at a stop. Every comparison with NaN is false. Check `std::isfinite`.

**Do not fix an empty or invalid trajectory by publishing the previous one again.** That hides the fault from the validator and from the topic monitors. Find out why it is empty.

## Slow nodes and latency

1. **Build type.** One `colcon build` without `-DCMAKE_BUILD_TYPE=Release` is enough to make a package slow, also later. Check: `grep CMAKE_BUILD_TYPE build/<pkg>/CMakeCache.txt`.
2. **Which node?** Nodes publish `~/debug/processing_time_ms`.
   ```bash
   ros2 run planning_debug_tools processing_time_checker.py          # all modules, live
   ros2 run autoware_debug_tools processing_time_visualizer          # tree inside one node
   ros2 run autoware_debug_tools system_usage_monitor                # CPU and memory for each process
   ros2 run autoware_debug_tools processing_time_plotter <bag> -c planning
   ```
3. **Slow, or only late?** If the processing time is short and the output is late, the input is late or the callback waits. Look for a long callback in the same callback group or container.
4. **All cores busy with little work:** PCL 1.14 (Jazzy) turns on OpenMP in every package that uses it, and Eigen threads then wait in busy loops. `autoware_package()` prevents this with `EIGEN_DONT_PARALLELIZE`. A package that does not call `autoware_package()` must define it.
5. **RViz itself is slow.** Turn off point clouds before you measure.

## Crashes

The log line `process has died [pid ..., exit code -11, cmd '...']` gives the signal and the executable. -11 is a segmentation fault, -6 is an abort (often an uncaught exception, so read the lines above it), and -9 is a kill, often by the OOM killer.

```bash
colcon build --symlink-install --cmake-args -DCMAKE_BUILD_TYPE=RelWithDebInfo --packages-select <pkg>
ulimit -c unlimited
echo core | sudo tee /proc/sys/kernel/core_pattern
# reproduce, then:
gdb <executable from the log> core.<pid> -ex bt
```

- In a container, the executable is `component_container*`. The backtrace shows which node crashed. The other nodes in the container are victims.
- To isolate a node, run it outside the container, with `launch-prefix="gdb -ex run --args"` or `valgrind`.
- Frequent causes: empty point cloud or path, index `size() - 1` on an empty vector, NaN in a comparison, a `std::sort` comparator that uses `<=`, a reference captured in a lambda that outlives its object, and shared data without a mutex in a multi-threaded container.

## Rosbag analysis

See [setup-and-simulation.md](setup-and-simulation.md#rosbag-replay) for the replay commands.

- **Reproduce a planning problem from a bag.** Start the planning simulator, then:
  ```bash
  ros2 run planning_debug_tools perception_reproducer -b <bag> -p
  ```
  `-p` also takes the initial pose and the route from the bag. The tool publishes the recorded objects for the **ego position**, not for the time, so the result is useful even if the vehicle now drives differently. `perception_replayer` follows time and has a GUI. Both stop the running tracker and prediction nodes, so restart the simulator afterwards.
- **Read a bag without ROS:** the `rosbags` or `mcap-ros2-support` Python packages.
- **Messages do not decode:** the message definition changed after the recording. Use the message packages of the version that recorded the bag. MCAP files contain the definitions.
- A bag does not contain the topics that nobody selected. Before you conclude "the node did not publish", check `ros2 bag info`.

## Agnocast

Only for systems that run with `ENABLE_AGNOCAST=1`.

- **`... must be compatible` or `... must match exactly` at startup:** the kernel module, heaphook, and `agnocastlib` have different versions. Check with `ros2 agnocast version`. In Docker, the kernel module belongs to the **host**.
- **`Failed to open /dev/agnocast`:** the kernel module is not loaded. Use `sudo modprobe agnocast`.
- **`Failed to load node class: ...`:** the constructor of the node threw an exception. The text after the colon is the reason.
- **Strange build or link errors after you change `ENABLE_AGNOCAST`:** delete `build/` and `install/` of the package and of its dependencies, then build again. The compile options come from the dependencies.
- **A topic is missing in `ros2 topic list`:** it exists only on the Agnocast side. Use `ros2 topic list_agnocast`, `echo_agnocast`, `hz_agnocast`, and `ros2 bag record_agnocast`.
- **Node aborts at construction:** it derives from `agnocast_wrapper::Node`, but its executable is not registered with an `AgnocastOnly*` executor, or it was loaded into a component container.
- **`std::bad_alloc`:** the memory pool of the process is full. It must hold all messages that are alive at the same time. The size is a parameter of the kernel module, `mempool_size_gb` (default 16). It is a virtual address range, so a large value does not use memory.
- **Memory stays in `/dev/shm` after a crash or `killall`:** stop all Agnocast processes, then `rm /dev/shm/agnocast@*`.
- To find out if Agnocast is the cause, rebuild and run with `ENABLE_AGNOCAST=0`.

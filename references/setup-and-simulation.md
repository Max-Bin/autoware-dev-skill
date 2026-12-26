# Setup, Build, and Simulation

## Table of Contents
- [Supported platforms](#supported-platforms)
- [Install](#install)
- [Build](#build)
- [Update a workspace](#update-a-workspace)
- [Network settings](#network-settings)
- [Docker](#docker)
- [Planning simulator](#planning-simulator)
- [Drive without a GUI](#drive-without-a-gui)
- [Rosbag replay](#rosbag-replay)
- [Which simulation to use](#which-simulation-to-use)

## Supported platforms

| Ubuntu | ROS 2 | CUDA | TensorRT | Status |
|---|---|---|---|---|
| 22.04 | Humble | 12.8 | 10.8 (amd64), 10.3 (Jetson Orin) | Supported until May 2027 |
| 24.04 | Jazzy | 13.0 | 10.13 | Supported |
| 26.04 | Lyrical | – | – | Being added. See [the timeline](https://docs.autoware.org/main/home/roadmap/timelines/ros-2-distributions/) |

Values are for Autoware 2.1.1. For another version, read `ansible/roles/{cuda,tensorrt}/defaults/main.yaml` in the workspace.

## Install

```bash
git clone https://github.com/autowarefoundation/autoware.git && cd autoware
git checkout 2.1.1                        # a release tag. Skip this line to use main
bash ansible/scripts/install-ansible.sh && source ~/.bashrc
ansible-galaxy collection install -f -r ansible-galaxy-requirements.yaml
ansible-playbook autoware.dev_env.install_dev_env --ask-become-pass     # add --skip-tags nvidia without a GPU
mkdir -p src && vcs import src < repositories/autoware.repos
source /opt/ros/$ROS_DISTRO/setup.bash
rosdep update && rosdep install -y --from-paths src --ignore-src --rosdistro $ROS_DISTRO
```

The playbook changes system packages (ROS, CUDA, drivers). Ask the user before you run it. Older releases use `./setup-dev-env.sh` and a root-level `autoware.repos`.

Useful tags: `--tags artifacts` (ML models), `--tags demo_artifacts` (sample maps and rosbag), `--tags agnocast`.

## Build

```bash
colcon build --symlink-install --cmake-args -DCMAKE_BUILD_TYPE=Release                               # everything
colcon build --symlink-install --cmake-args -DCMAKE_BUILD_TYPE=Release --packages-up-to <pkg>        # one package and its dependencies
colcon build --symlink-install --cmake-args -DCMAKE_BUILD_TYPE=Release --packages-select <pkg>       # after an edit
colcon build --symlink-install --cmake-args -DCMAKE_BUILD_TYPE=Release --packages-above <pkg>        # check the users of a changed library
```

- **Always give the build type.** Without it there is no optimization. Localization can then fail to converge, with no error message. `RelWithDebInfo` is almost as fast and gives useful backtraces.
- Run `colcon` only in the workspace root. In another directory it creates a second `build/` and `install/`.
- Build in a terminal that did not source the `install/setup.bash` of another workspace. That one would become an underlay, and old packages can be used silently.
- With `--symlink-install`, a change of YAML, launch, or Python files needs no rebuild. A **new** file does.
- A change in a public header or in a message needs a rebuild of the packages above it.
- To save typing, put the arguments in `~/.colcon/defaults.yaml`. For faster rebuilds, use [ccache](https://docs.autoware.org/main/tutorials/others/advanced-usage-of-colcon/).

## Update a workspace

```bash
git pull
vcs import src < repositories/autoware.repos && vcs pull src
rosdep update && rosdep install -y --from-paths src --ignore-src --rosdistro $ROS_DISTRO
colcon build --symlink-install --cmake-args -DCMAKE_BUILD_TYPE=Release
```

- `git pull` or `git checkout` in `autoware` does **not** change `src/`. Only `vcs import` does.
- `vcs import` does not delete repositories that were removed from the `.repos` file. They stay as duplicates and break the build. Check with `vcs status src` for local work before you delete anything in `src/`.
- From 1.9.0 or older to 2.0.0 or newer, download the models again: `--tags artifacts`.

## Network settings

Needed for each computer that runs Autoware. Without them, point clouds and maps are lost.

1. `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp`, and `CYCLONEDDS_URI=file:///absolute/path/cyclonedds.xml`.
2. The [recommended `cyclonedds.xml`](https://docs.autoware.org/main/installation/additional-settings-for-developers/network-configuration/dds-settings/#cyclonedds-configuration), with `<ParticipantIndex>none</ParticipantIndex>`.
3. Kernel: `net.core.rmem_max=2147483647`, `net.ipv4.ipfrag_time=3`, `net.ipv4.ipfrag_high_thresh=134217728`.
4. Multicast on loopback: `sudo ip link set lo multicast on`.

`rmem_max` belongs to the host. A container cannot set it without `--privileged` and the host network.

## Docker

Images: `ghcr.io/autowarefoundation/autoware:<name>-<distro>`, for example `universe-jazzy`.

| Name | Use |
|---|---|
| `universe`, `universe-cuda` | Run Autoware |
| `universe-devel`, `universe-devel-cuda` | Develop universe packages |
| `core-devel` | Develop on top of core. Small, and enough to compile one new package |

`docker exec` does not run the entrypoint, so first source `/opt/ros/$ROS_DISTRO/setup.bash` and `/opt/autoware/setup.bash` there.

To compile and test one package without a local ROS installation:

```bash
docker run --rm -it --cap-add NET_ADMIN -e HOST_UID=$(id -u) -e HOST_GID=$(id -g) \
  -v "$PWD":/ws -w /ws ghcr.io/autowarefoundation/autoware:core-devel-jazzy \
  bash -c 'source /opt/autoware/setup.bash && colcon build --cmake-args -DCMAKE_BUILD_TYPE=Release && colcon test && colcon test-result --verbose'
```

## Planning simulator

It simulates the vehicle and uses dummy perception. It needs no GPU and no sensor data. Use it for planning, control, system, and API work.

```bash
source install/setup.bash
ros2 launch autoware_launch planning_simulator.launch.xml \
  map_path:=$HOME/autoware_data/maps/sample-map-planning \
  vehicle_model:=sample_vehicle sensor_model:=sample_sensor_kit
```

In RViz: `2D Pose Estimate`, then `2D Goal Pose`, then the `Auto` button. Add obstacles with the dummy car and pedestrian tools.

- The maximum speed is 15 km/h by default: `max_vel` in `autoware_planning_config/config/scenario_planning/common/common.param.yaml`.
- `use_sim_time` is `false` here by default.
- To use your own version of one module, turn the standard one off in the module preset.

## Drive without a GUI

For tests, CI, and agents. Add `rviz:=false` to the launch command and use the AD API. The poses below are on the sample planning map.

```bash
# Repeat a service call until it is accepted, and show the answer. Gives up after 15 tries.
call() {
  local answer
  for _ in $(seq 15); do
    answer=$(timeout 10 ros2 service call "$@" 2>&1 | grep -o 'success=.*'); echo "$1 $answer"
    [[ $answer == success=True* ]] && return
    sleep 2
  done; return 1
}

START="{position: {x: 3653.2, y: 73467.7, z: 18.9}, orientation: {z: 0.750, w: 0.661}}"
GOAL="{position: {x: 3642.7, y: 73550.5, z: 19.7}, orientation: {z: 0.750, w: 0.661}}"

call /api/localization/initialize autoware_adapi_v1_msgs/srv/InitializeLocalization \
  "{pose: [{header: {frame_id: map}, pose: {pose: $START}}]}" &&
call /api/routing/set_route_points autoware_adapi_v1_msgs/srv/SetRoutePoints \
  "{header: {frame_id: map}, goal: $GOAL}" &&
call /api/operation_mode/change_to_autonomous autoware_adapi_v1_msgs/srv/ChangeOperationMode &&
sleep 5 && ros2 topic echo --once /localization/kinematic_state --field twist.twist.linear.x    # > 0: it drives
```

Call the services in this order. Each one needs the state that the previous one creates. A goal must be inside a lane with space for the whole vehicle. When the vehicle arrives, `/api/routing/state` is 3 (ARRIVED). Before the next goal, call `/api/routing/clear_route`.

## Rosbag replay

For sensing, localization, and perception.

```bash
ros2 launch autoware_launch logging_simulator.launch.xml \
  map_path:=$HOME/autoware_data/maps/sample-map-rosbag \
  vehicle_model:=sample_vehicle sensor_model:=sample_sensor_kit
ros2 bag play ~/autoware_data/recordings/bags/sample-rosbag/ -r 0.2      # second terminal
```

- `use_sim_time` is `true` here, so nothing moves without `/clock`. If `ros2 bag info` shows no `/clock` in the bag, add `--clock 100` to `ros2 bag play`. If the bag has `/clock`, do not add it.
- Source `install/setup.bash` in the second terminal too. If not, `ros2 bag play` skips the Autoware message types and only warns.
- **Play only the inputs.** If the bag also contains outputs, such as `/tf`, `/localization/*`, or `/perception/*`, then the recorded data and the live nodes publish on the same topics. Select the sensor and vehicle topics with `--topics`.
- Turn off what you do not test: `planning:=false control:=false`.
- When you loop or restart a bag, time jumps back. TF buffers and trackers keep old data. Restart the launch for a clean result.
- Use `-r 0.2` on a slow computer. If the result depends on the rate, the computer is overloaded.
- Errors before you start the bag are normal.
- `vehicle_model`, `sensor_model`, and the map must be those of the recording.

## Which simulation to use

| Goal | Tool |
|---|---|
| One algorithm | Unit test |
| Planning or control behavior | Planning simulator |
| Many planning cases, regression, CI | [scenario_simulator_v2](https://docs.autoware.org/main/simulation/) with scenario files |
| Localization or perception on recorded data | `logging_simulator`, or [driving_log_replayer_v2](https://github.com/tier4/driving_log_replayer_v2) for scored results |
| A planning problem seen in a real log | `perception_reproducer`. See [debugging-guide.md](debugging-guide.md#rosbag-analysis) |
| Closed loop with sensor simulation | AWSIM or CARLA with `e2e_simulator.launch.xml` |

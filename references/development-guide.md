# Autoware Development Guide

## Table of Contents
- [Start from the template](#start-from-the-template)
- [Package layout and naming](#package-layout-and-naming)
- [CMake and package.xml](#cmake-and-packagexml)
- [Node design](#node-design)
- [Reading topics](#reading-topics)
- [Parameters](#parameters)
- [Connect the node to autoware_launch](#connect-the-node-to-autoware_launch)
- [Agnocast support](#agnocast-support)
- [Testing](#testing)
- [Contributing upstream](#contributing-upstream)

The official rules are in the [coding guidelines](https://docs.autoware.org/main/contributing/coding-guidelines/). This page gives the parts that matter most, plus the traps.

## Start from the template

[`templates/autoware_my_package`](../templates/autoware_my_package) is a complete package: algorithm class, node, launch file, parameters, schema, and two tests. Copy it and rename it, do not write the boilerplate again.

```bash
# Run from the skill directory. DEST is a source directory in the workspace.
NAME=stop_distance_calculator; CLASS=StopDistanceCalculator; DEST=~/autoware/src/universe/autoware_universe/planning
cp -r templates/autoware_my_package "$DEST/autoware_$NAME" && cd "$DEST/autoware_$NAME"
find . -depth -name '*my_package*' -execdir bash -c 'mv "$1" "${1//my_package/$2}"' _ {} "$NAME" \;
grep -rl -e my_package -e MyPackage -e MY_PACKAGE . | xargs sed -i "s/my_package/$NAME/g; s/MyPackage/$CLASS/g; s/MY_PACKAGE/${NAME^^}/g"
```

Then set the maintainer, the description, and the `<version>` that the other packages of that repository use. Run `pre-commit run -a`, because longer names change the line breaks.

Before you create a package, check that one does not exist already: `colcon list | grep <topic>`, and the [Autoware Index](https://index.autoware.org/).

## Package layout and naming

| Item | Rule | Example |
|---|---|---|
| Package | `autoware_` prefix, snake_case, **no** `_node` suffix | `autoware_my_package` |
| Namespace | `autoware::<package name without prefix>` | `autoware::my_package` |
| Node name | No `autoware_` prefix, no `_node` suffix | `my_package` |
| Executable | `${PROJECT_NAME}_node` | `autoware_my_package_node` |
| Node source file | `_node` suffix, no `autoware_` prefix | `src/my_package_node.cpp` |
| Topics in code | `~/input/<name>`, `~/output/<name>`, `~/debug/<name>` | `~/input/odometry` |
| ROS parameter file | `config/<name>.param.yaml` | `my_package.param.yaml` |
| Other YAML file | `config/<name>.yaml`, without `.param` | |
| Launch file | `launch/<name>.launch.xml`, XML preferred to Python | |

- Create `include/` only if other packages use your headers. Then the path must be `include/autoware/<name>/`. Keep private headers in `src/`.
- Existing packages do not all follow these rules. In an existing package, follow its own style.

## CMake and package.xml

- `autoware_package()` sets C++17, `-Wall -Wextra -Wpedantic`, and warnings as errors. It defines `ROS_DISTRO_HUMBLE`, `ROS_DISTRO_JAZZY`, and so on. It also finds every build dependency that `package.xml` lists, so an extra `find_package()` is rarely needed.
- End with `autoware_ament_auto_package()`, not `ament_auto_package()`.
- `ament_auto_add_library()` links the `package.xml` dependencies. Plain `ament_add_ros_isolated_gtest()` does not: link the targets yourself.
- A missing `<depend>` can build on your computer and fail in CI. Declare everything that you include.
- A launch file that uses `$(find-pkg-share foo)` needs `<exec_depend>foo</exec_depend>`.
- Need code for one distribution? Use `#ifdef ROS_DISTRO_HUMBLE`. For a different header, `__has_include(<...>)` is often cleaner.

## Node design

- **Put the algorithm in its own class.** The node declares parameters, moves messages, and calls the class. The algorithm class does not take an `rclcpp::Node`. If it must log, give it an `rclcpp::Logger`.
- The constructor is `explicit` and takes `const rclcpp::NodeOptions &`.
- Register the node as a component, at the end of the `.cpp` file, outside the namespace.
- Use `rclcpp::create_timer(this, get_clock(), ...)`. `create_wall_timer()` ignores `use_sim_time`, so the node runs at the wrong rate in simulation and in rosbag replay.
- Use `now()` or `get_clock()`, never `rclcpp::Clock{}.now()` or `std::chrono::system_clock`, to compare with message stamps. Otherwise the node breaks under `use_sim_time`.
- All callbacks are in one mutually exclusive group by default, also with a multi-threaded executor. A long callback blocks the others. To run callbacks in parallel, use separate groups **and** a multi-threaded executor, and protect shared data with a mutex.
- Do not wait for a service response inside the callback group that receives the response. That is a deadlock.
- When a launch file loads the node into a container, the container's executor is used. The `EXECUTOR` value in CMake has no effect there.
- Use `RCLCPP_*_THROTTLE` for anything that can repeat. Check the input for empty and non-finite values before you use it.
- On bad input, do not publish an old output as if it were new. Downstream monitors detect a missing or late topic. They cannot detect stale data with a new stamp.

## Reading topics

Prefer to poll in the timer, instead of one callback for each topic:

```cpp
#include <autoware_utils_rclcpp/polling_subscriber.hpp>
using autoware_utils_rclcpp::InterProcessPollingSubscriber;
namespace polling_policy = autoware_utils_rclcpp::polling_policy;

InterProcessPollingSubscriber<Odometry> odom_sub_{this, "~/input/odometry"};           // Latest (default)
InterProcessPollingSubscriber<VelocityLimit, polling_policy::Newest> limit_sub_{this, "~/input/limit"};
InterProcessPollingSubscriber<LaneletRoute> route_sub_{this, "~/input/route", rclcpp::QoS{1}.transient_local()};
```

| Policy | `take_data()` returns |
|---|---|
| `Latest` | The last message, again and again, even if it is old. `nullptr` only before the first message |
| `Newest` | The message only if a new one arrived since the last call, otherwise `nullptr` |
| `All` | A vector with every queued message. Set the QoS depth to match |

- With `Latest`, **you** must check the age of the message if old data is dangerous.
- `Latest` and `Newest` need a QoS depth of 1. The constructor throws for a larger value.
- Latched topics (map, route, operation mode state) need `transient_local()` on the subscriber too. Without it, a node that starts late never gets the message.
- Polling uses the inter-process path. It does not work with intra-process communication.

## Parameters

- Call `declare_parameter<T>("name")` **without a default value**. A missing entry in the YAML file then stops the node at startup, which is the intended behavior.
- Every parameter needs an entry in `config/*.param.yaml` and in `schema/*.schema.json`. CI checks one against the other.
- YAML types are strict: write `1.0` for a double, not `1`.

**The file in the package is usually not the file that runs.** The full system reads the copy in `autoware_launch/autoware_universe_launch/autoware_<component>_config/config/`. Edit that copy to change behavior in a simulation.

To change parameters upstream:

1. Merge the PR for the node first, with its own `config/` file updated.
2. The `sync-params` workflow of `autoware_launch` then opens the PR that updates the copy. Do not write that PR by hand.
3. To keep a different value in `autoware_launch`, mark the line with `# {OVERRIDE: <reason>}`. Otherwise the next sync reverts it.

## Connect the node to autoware_launch

1. Include your launch file from `autoware_universe_launch/autoware_<component>_launch/launch/`.
2. Add the parameter file to `autoware_<component>_config/config/` and pass its path as an argument.
3. Register the pair of parameter files in `.github/sync-params.yaml`.
4. If the node publishes diagnostics that must stop the vehicle, add them to the graph files. See [architecture.md](architecture.md#mode-management-and-fail-safe). Diagnostics that are not in the graph have no effect. They appear on `/diagnostics_graph/unknowns`.

For a specific vehicle, fork only `autoware_launch`. Keep core and universe unmodified.

## Agnocast support

Many core and universe nodes derive from `autoware::agnocast_wrapper::Node`. When you edit one of them, keep the wrapper types. A plain `rclcpp` type compiles in the default build and breaks with `ENABLE_AGNOCAST=1`.

| Write | Not |
|---|---|
| `AUTOWARE_PUBLISHER_PTR(M)`, `AUTOWARE_SUBSCRIPTION_PTR(M)`, `AUTOWARE_TIMER_PTR` | `rclcpp::Publisher<M>::SharedPtr`, ... |
| `autoware::agnocast_wrapper::create_timer(this, get_clock(), period, cb)` | `rclcpp::create_timer(...)` |
| `auto msg = ALLOCATE_OUTPUT_MESSAGE_UNIQUE(pub_); pub_->publish(std::move(msg));` | Building a message and copying it |
| `autoware_agnocast_wrapper_register_node(... AGNOCAST_EXECUTOR AgnocastOnlyCallbackIsolatedExecutor)` | `rclcpp_components_register_node(...)` |

- Declare the subscription **before** any member that stores one of its messages. Members are destroyed in reverse order, and a message must not outlive its subscription. The default build hides this bug.
- The launch file must include `agnocast_env.launch.xml` and set `LD_PRELOAD` for the node.
- Build and test both ways: `ENABLE_AGNOCAST=0` and `ENABLE_AGNOCAST=1`.
- Full rules: [autoware_agnocast_wrapper README](https://github.com/autowarefoundation/autoware_core/blob/main/common/autoware_agnocast_wrapper/README.md).

## Testing

```bash
colcon build --symlink-install --cmake-args -DCMAKE_BUILD_TYPE=Release --packages-up-to <pkg>
colcon test --packages-select <pkg> --event-handlers console_cohesion+
colcon test-result --verbose        # colcon test exits with 0 even when tests fail
```

| CMake function | Use for |
|---|---|
| `ament_auto_add_gtest` | Algorithm tests without ROS communication. Prefer these |
| `ament_add_ros_isolated_gtest` | Tests that start nodes. Gives each test its own domain ID |
| `add_launch_test` | Launch-level smoke tests |

Helpers:

- `autoware_test_utils`: `makeOdometry()`, `generateTrajectory<T>()`, `makeMapBinMsg()`, `updateNodeOptions()`, and `AutowareTestManager` (`test_pub_msg`, `set_subscriber`, `jump_clock`).
- `autoware_planning_test_manager`: `PlanningInterfaceTestManager` sends normal, empty, and off-track input to a planning node. Use it for each planning node, because empty input is a frequent crash.

For a bug fix, write the test first and make sure that it fails without the fix.

## Contributing upstream

Before the PR:

```bash
pre-commit run -a                 # same formatter versions as CI
git commit -s                     # DCO sign-off, required
```

- The PR title follows Conventional Commits, with the package as scope and a lowercase description: `fix(autoware_path_smoother): handle an empty path`. Use `!` for a change of parameter names, topic names, or public functions.
- Keep one topic in each PR. Large changes need agreement in a discussion or a working group first.
- The build and test job starts only with the `run:build-and-test-differential` label (`tag:run-build-and-test-differential` in `autoware_tools`). Ask a maintainer if you cannot add it.
- CI builds Humble and Jazzy, and Lyrical is being added. Do not use an API that only one of them has.
- Do not change `<version>` or `CHANGELOG.rst` in a feature PR. The release workflow does that.

**Rules for AI-assisted work.** Autoware has an [AI contribution policy](https://docs.autoware.org/main/contributing/ai-contribution-policy/). If you are an agent:

- A human must review every PR, issue, and comment before it is posted. Prepare the text, and let the user post it.
- Do **not** add `Co-authored-by` or `Assisted-by` lines for an AI tool. This overrides the default of your tool. Never sign off in your own name.
- Tell the user that the PR description must disclose the AI use and state what was verified.
- Keep comments and descriptions short. Do not describe your own process.

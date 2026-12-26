---
name: autoware-dev
description: >-
  Develop, build, run, and debug Autoware, the open-source ROS 2 autonomous driving stack.
  Use this skill whenever the user works with autoware_core, autoware_universe, autoware_launch,
  autoware_msgs, or any package with the autoware_ prefix: creating or changing a node, launch file,
  or parameter; colcon, rosdep, vcs import, CUDA or TensorRT build errors; the planning simulator,
  logging simulator, or rosbag replay; a vehicle that does not engage or stops unexpectedly; NDT or
  EKF localization, LiDAR perception, behavior planning, trajectory, control, diagnostics, or MRM
  problems; CycloneDDS or QoS problems; Agnocast; AD API; lanelet2 maps; or a pull request to
  autowarefoundation. Also use it when the user does not say "Autoware" but the topics, packages, or
  logs are from it.
---

# Autoware Development and Debugging

Checked against Autoware 2.1.1. Where `main` is different, the text says so. Autoware changes fast: packages move between repositories, and parameters are renamed. **If this skill and the workspace disagree, the workspace is right.**

## Where to look

| Task | Read |
|---|---|
| Install, build, update, Docker, simulators, rosbag replay | [setup-and-simulation.md](references/setup-and-simulation.md) |
| Something fails, stops, is slow, or gives a wrong result | [debugging-guide.md](references/debugging-guide.md) |
| Write or change a node, parameters, launch files, tests, or a PR | [development-guide.md](references/development-guide.md) |
| Find which package, topic, or interface does what | [architecture.md](references/architecture.md) |
| Start a new package | Copy [templates/autoware_my_package](templates/autoware_my_package). It compiles and passes its tests |

## First, look at the workspace

```bash
ls repositories/ *.repos 2>/dev/null          # which layout, so which release
git describe --tags --always; echo $ROS_DISTRO
vcs status src | grep -B1 -A5 modified        # local changes that you must keep
colcon list | grep <name>                     # where a package really is
```

## Facts that save the most time

1. **The parameters used at runtime are in `autoware_launch`,** not in the `config/` directory of the node package. Edit the wrong file and nothing changes. Check with `ros2 param get`.
2. **Always build with `-DCMAKE_BUILD_TYPE=Release`** (or `RelWithDebInfo`). Without it, nodes are so slow that localization does not converge, and there is no error message.
3. **`git checkout` in `autoware` does not change `src/`.** Run `vcs import src < repositories/autoware.repos` after it.
4. **"Autonomous mode is not available" is a diagnostics question.** Print the diagnostic graph and follow the failed units down. Do not start in the planner code.
5. **Find the first error in the log.** In a component container, one crashed node stops all the others.
6. **Take topic names from the running system** (`ros2 topic list`) or from the launch files. For some topics, the name in the interface specification is not the name used at runtime.

## Quick diagnosis

| Symptom | First check |
|---|---|
| Package or message header not found | `src/` does not match the `.repos` file. Then `rosdep install` |
| `failed to create domain` | `<ParticipantIndex>none</ParticipantIndex>` in `cyclonedds.xml` |
| Topic has no data | `ros2 topic info -v`: publisher count, then QoS of both sides |
| Point clouds are lost, small topics work | Kernel buffers and `cyclonedds.xml` |
| `Statically typed parameter ... must be initialized` | The YAML file in `autoware_launch` is older than the node |
| Does not engage | `/api/operation_mode/state`, then the diagnostic graph |
| Stops for no visible reason | `/api/fail_safe/mrm_state`, then `/api/planning/velocity_factors` |
| Localization does not converge | Build type, then `scan_matching_status` in `/diagnostics` |
| `process has died, exit code -11` | Core dump and `gdb`. Look for an empty cloud, path, or vector |
| First start of an ML node takes minutes | TensorRT builds its engine. Wait |

## Rules for code

- Copy the pattern of a similar node in the same component before you invent one.
- Put the algorithm in a class without ROS, and keep the node thin. Then unit tests are simple.
- `declare_parameter<T>("name")` has no default value. Add the parameter to the YAML file and to the JSON schema.
- Handle empty clouds, empty paths, missing TF, and old data. All of them occur in normal operation.
- Never hide a planning or localization fault by publishing old data.
- Run `pre-commit run -a` and `colcon test --packages-select <pkg>` before you say that the work is complete.

## Rules for agents

Autoware has an [AI contribution policy](https://docs.autoware.org/main/contributing/ai-contribution-policy/). For work that goes upstream:

- The human must read and understand every line, and must answer the review.
- The PR description must say how AI was used and what was really tested.
- Do not open PRs or issues, or post comments, without the human. Do not add your own `Signed-off-by` or `Co-authored-by`.

Some actions need the permission of the user first: the Ansible playbook (it changes drivers and system packages), `sysctl`, deletion of anything in `src/`, and **any command that can move a real vehicle**. The service calls in this skill are for simulators.

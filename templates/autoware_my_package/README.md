# autoware_my_package

Publishes the distance the ego vehicle needs to stop at a constant deceleration.

## Inputs and outputs

| Name                     | Type                                              | Description        |
| ------------------------ | ------------------------------------------------- | ------------------ |
| `~/input/odometry`       | `nav_msgs/msg/Odometry`                           | Ego odometry       |
| `~/output/stop_distance` | `autoware_internal_debug_msgs/msg/Float64Stamped` | Stop distance [m]  |

## Parameters

See [`schema/my_package.schema.json`](schema/my_package.schema.json).

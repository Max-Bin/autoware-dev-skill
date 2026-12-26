# autoware-dev-skill

**An agent skill for developing and debugging [Autoware](https://github.com/autowarefoundation/autoware), the open-source autonomous driving stack.**

It gives a coding agent the knowledge that is hard to find in the source code: where the parameters really are, why the vehicle does not engage, what a log message really means, and how to write a package that follows the upstream rules.

## Install

```bash
git clone https://github.com/Max-Bin/autoware-dev-skill.git ~/.claude/skills/autoware-dev
```

Or ask your agent:

> Install the Autoware dev skill from https://github.com/Max-Bin/autoware-dev-skill

## Contents

| File | Content |
|------|---------|
| `SKILL.md` | Entry point: routing, key facts, quick diagnosis, rules for code and for agents |
| `references/setup-and-simulation.md` | Install, build, update, DDS, Docker, planning simulator, driving without a GUI, rosbag replay |
| `references/debugging-guide.md` | Diagnosis by symptom: build, startup, engage, localization, perception, planning, performance, crashes |
| `references/development-guide.md` | Nodes, parameters, launch, Agnocast, tests, and contributing upstream |
| `references/architecture.md` | Repositories, launch tree, data flow, mode management, AD API, interface table |
| `templates/autoware_my_package/` | A small package with node, parameters, schema, launch file, and tests |

## Example questions

- "Autonomous mode is not available in my planning simulation. Why?"
- "Create an Autoware node that subscribes to the trajectory and publishes the distance to the next stop."
- "NDT does not converge after I built from source."
- "Update my workspace from 1.9.0 to 2.1.1."

## Version

Checked against Autoware 2.1.1 (December 2026) with public sources only. If something is out of date, please open an issue.

## Related

- [Autoware documentation](https://docs.autoware.org/main/)
- [autoware-harness](https://github.com/autowarefoundation/autoware-harness): agent skills from the Autoware Foundation for building and for message formats. The two work together.

## License

Apache-2.0

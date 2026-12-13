# LTB EMS

See the world through the electromagnetic spectrum: a physically based spectral path tracer
built on Vulkan ray tracing ([ltb-vlk](https://github.com/LoganBarnes/ltb-vlk)).

- `VISION.md`: the idea.
- `PLAN.md`: decisions, physics, material data sources and phases.
- `CLAUDE.md`: building, verifying and project layout.

## Apps

| App | What it does |
|---|---|
| `ems` | Interactive window with the rendered scene and an ImGui panel |
| `ems-check` | Headless render; fails on validation errors or a blank image; `--screenshot out.png` saves it |

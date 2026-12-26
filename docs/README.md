# Air360 Documentation

Top-level index for all documentation in this repository. For project-level context and repository layout see [`../README.md`](../README.md).

## Areas

| Directory | What it covers |
|-----------|----------------|
| [guide/README.md](guide/README.md) | Build and configure a station, flash firmware, set up uploads and troubleshoot |
| [Air360 V2 board](../pcb/air360_v2/README.md) | In-development integrated ESP32-S3 board design context and status |
| [firmware/README.md](firmware/README.md) | Full navigation map for firmware implementation docs — architecture, subsystems, sensor drivers, ADRs |
| [backend/README.md](backend/README.md) | Backend design notes, ingest API contract, Ubuntu deployment guide |
| [portal/README.md](portal/README.md) | Portal scope, stack direction, boundary with the backend |

## Agent entry points

See [Agent workflows](agent-workflows.md) for setup, skill selection and maintenance.

| Area | Start here |
|------|------------|
| Repository-wide work | [`../AGENTS.md`](../AGENTS.md) |
| Firmware work | [`../firmware/AGENTS.md`](../firmware/AGENTS.md) |
| Backend work | [`../backend/AGENTS.md`](../backend/AGENTS.md) |
| Portal work | [`../portal/AGENTS.md`](../portal/AGENTS.md) |
| V2.2 PCB work | [Board instructions](../pcb/air360_v2/AGENTS.md) |

## Source-of-truth hierarchy

- `firmware/` — source of truth for implemented device behavior
- `backend/` — source of truth for implemented backend behavior
- `portal/` — source of truth for implemented portal behavior
- `docs/` — explanatory, design context, and planning; not authoritative on its own

When a document here conflicts with the relevant implementation directory, trust the code.

# Air360

Air360 includes ESP32-S3 firmware, a native API and a public portal. Verify behavior in the owning implementation. Design notes and ADRs explain intent, and the [device guide](docs/guide/README.md) follows the firmware users actually run.

## Working in this repo

Read the closest instructions for the files you touch, including when you start the session at the repository root or work on docs for that area.

| Area | Instructions | Implementation map |
|---|---|---|
| ESP-IDF firmware | [firmware/AGENTS.md](firmware/AGENTS.md) | [Firmware docs](docs/firmware/README.md) |
| Fastify API and storage | [backend/AGENTS.md](backend/AGENTS.md) | [Backend docs](docs/backend/README.md) |
| Next.js portal | [portal/AGENTS.md](portal/AGENTS.md) | [Portal docs](docs/portal/README.md) |
| Air360 V2.2 PCB | [Board instructions](pcb/air360_v2/AGENTS.md) | [Board design record](pcb/air360_v2/docs/DESIGN-RECORD.md) |

When changing a shared API, trace its producer and consumers. For sensor types and measurement kinds, run `python3 scripts/check_api_contracts.py` from the root. Update the implementation docs and user guide where the change affects them. Review the diff against the request and report which checks ran and which still need a device or service.

## Skills

Project skills live in [`.agents/skills/`](.agents/skills/). Use the [skill catalog](docs/agent-workflows.md#choose-a-skill) when a task matches a workflow. It also explains how to open a skill manually if discovery is unavailable.

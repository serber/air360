---
name: air360-docs
description: Maintain the Air360 root README, documentation indexes, contributor onboarding, and repository navigation. Use for repo-wide documentation and agent entry points. Use the firmware docs skill for device behavior and subsystem implementation.
---

# Air360 repository documentation

Open the [root README](../../../README.md), the [docs index](../../../docs/README.md), and the area indexes affected by the request. Verify the current tree and implementation before changing claims about status, supported features, commands or layout.

- Keep contributor navigation in the root README and docs indexes. Link to the [agent workflow guide](../../../docs/agent-workflows.md) when explaining how agents work here.
- Keep end-user device setup under `docs/guide/` and subsystem implementation details in the owning area's docs. Open the relevant `AGENTS.md` before editing instructions for that area.
- For a new or substantially rewritten root README, use the [root README template](assets/root-readme.template.md). Preserve the structure of an existing document when making a targeted update.
- When adding or moving a document, update its index and check inbound links. Run `python3 scripts/check_firmware_docs.py` from the repository root and check any edited links outside its scope.

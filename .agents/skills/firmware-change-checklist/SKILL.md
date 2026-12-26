---
name: firmware-change-checklist
description: Produce a targeted Air360 firmware change-impact or verification checklist for a proposed patch or an existing diff. Use when asked what must change together or how to verify a change. Ordinary implementation belongs in esp-idf-cpp-developer.
---

# Firmware change checklist

1. Identify the requested outcome or inspect the supplied diff. Start from the changed entry points and find their rows in the [change impact map](../../../docs/firmware/change-impact-map.md).
2. Read [firmware instructions](../../../firmware/AGENTS.md) and the relevant [implementation recipe](../esp-idf-cpp-developer/references/recipes.md). Trace the paths that matter for this change, such as existing NVS records, failure and retry handling, form fields, status JSON, boot order, transport ownership or shared backend and portal contracts.
3. Return a short checklist of required code and docs changes, the specific checks to run, and any board-only scenarios. Mark completed checks separately from proposed checks. Include only items relevant to the patch.

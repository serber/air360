---
name: firmware-code-audit
description: Review Air360 firmware code for correctness and reliability. Use for a firmware PR, commit range, subsystem or full-project review covering ESP-IDF task lifecycles, persistence, uploads, sensors, networking and web behavior.
---

# Firmware code audit

Read the [firmware instructions](../../../firmware/AGENTS.md) and locate the subsystem through the [firmware map](../esp-idf-cpp-developer/references/air360-map.md). Review the requested range or subsystem. When reviewing a diff, follow the current callers and ownership beyond the changed lines. Use the [review checklist](references/review-checklist.md) for the risks that fit the change.

Lead with verified findings ordered by user impact. For each, cite `file:line`, describe the triggering conditions and failure, and suggest a focused correction. State which checks actually ran and flag findings that depend on a particular build, timing or hardware. Keep a review read-only unless the user also asks to fix findings.

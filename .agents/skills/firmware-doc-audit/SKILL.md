---
name: firmware-doc-audit
description: Audit Air360 firmware docs and the device guide against the implementation. Use for drift checks before a release or after a series of firmware changes, or to identify inaccuracies across multiple documents.
---

# Firmware documentation audit

Audit the requested subsystem, commit range or documentation set. For a range, map the touched code to affected documents with the [change impact map](../../../docs/firmware/change-impact-map.md). Build a small inventory from the implementation first using the [source inventory](references/source-inventory.md). Compare it with the relevant claims in the implementation docs and the device guide.

Run `python3 scripts/check_firmware_docs.py` from the repository root for links, required sections and indexes. For each factual discrepancy give the doc location, implementation location, user impact and a correction. Identify claims that require hardware or a particular build configuration to verify. Keep the audit read-only unless the user also asks for fixes.

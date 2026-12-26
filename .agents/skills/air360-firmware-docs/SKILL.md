---
name: air360-firmware-docs
description: Write or update Air360 firmware implementation docs, firmware/README.md, or device-guide sections for a specific behavior. Use for targeted documentation edits. Use firmware-doc-audit when the request is to find discrepancies across several docs.
---

# Air360 firmware documentation

Use [firmware instructions](../../../firmware/AGENTS.md) and the [firmware docs index](../../../docs/firmware/README.md) to find the relevant source. Follow the normal entry point from configuration or input to runtime behavior. Verify defaults in `sdkconfig.defaults`, `main/Kconfig.projbuild` or the repository and driver that applies them. Distinguish build defaults from persisted values and generated local `sdkconfig`.

- For a targeted edit, update the affected claims and any companion docs listed in the [change impact map](../../../docs/firmware/change-impact-map.md).
- For a new subsystem doc, start with the [firmware doc template](../../../docs/firmware/doc-template.md) and add it to the relevant index. For a rewrite, use the [firmware README](assets/firmware-readme.template.md) or [architecture](assets/firmware-architecture.template.md) template only when its structure fits.
- For user-facing changes, check the device guide and actual HTML bindings or hardware behavior alongside the implementation docs.
- Identify planned behavior and observations that need device verification. Use source files as evidence and link generated artifacts only when describing build outputs.

Check every changed claim against code and run `python3 scripts/check_firmware_docs.py` from the repository root. Link validation covers structure and navigation. Verify numeric and behavioral claims directly.

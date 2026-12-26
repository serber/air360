---
name: firmware-subsystem-walkthrough
description: Explain how an Air360 firmware subsystem works or give a reading order for boot, power gate, networking, sensors, uploads, web UI or OTA. Use for architecture orientation and ownership questions.
---

# Firmware subsystem walkthrough

Use the [firmware map](../esp-idf-cpp-developer/references/air360-map.md) to locate the subsystem, then open its [implementation doc](../../../docs/firmware/README.md). Check the doc's entry points against current headers, implementations and callers.

Trace one normal flow and any recovery path relevant to the request. Explain which object owns the state, which task or callback changes it, and how another subsystem consumes it. Include persisted keys, timing constants or startup ordering only when the code confirms them and they matter to the question.

Give code links and a short reading order. If the task is to verify the docs or review correctness, use the corresponding audit workflow.

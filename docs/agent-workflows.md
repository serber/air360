# Air360 agent workflows

Repository rules live in [AGENTS.md](../AGENTS.md) and the scoped `AGENTS.md` files for firmware, backend, portal and the V2.2 board. The rule files give commands and invariants. Skills carry task-specific procedures and open detailed resources as needed.

## Discovery

| Client | Project instructions | Skills |
|---|---|---|
| Codex | `AGENTS.md` from the repository root to the working directory | [`.agents/skills/`](../.agents/skills/) |
| Claude Code | Thin `CLAUDE.md` imports the `AGENTS.md` alongside it | [`.claude/skills/`](../.claude/skills/) has one relative directory symlink per skill |
| Kimi Code CLI | `AGENTS.md` from the repository root to the working directory | Repository-root `.agents/skills/` |
| Other clients | Open the root and relevant scoped `AGENTS.md` | Read the matching `SKILL.md` directly if automatic discovery is unavailable |

When starting from the repo root, consult the scoped instructions for any area you enter. On a Windows checkout where Git materializes symlinks as text files, open the skill from `.agents/skills/` directly or use a checkout with symlinks enabled. Claude's instruction imports are regular text files.

The [Agent Skills specification](https://agentskills.io/specification) defines the packaged skill format. Discovery conventions come from [Codex](https://learn.chatgpt.com/docs/build-skills), [Claude Code skills](https://code.claude.com/docs/en/skills), [Claude Code project instructions](https://code.claude.com/docs/en/memory#agentsmd), and [Kimi Code CLI](https://www.kimi.com/code/docs/en/kimi-code-cli/customization/skills).

## Choose a skill

Open a session from the checkout. Describe the task normally to let the agent choose a skill, or invoke one directly. For a firmware review, use `$firmware-code-audit` in Codex, `/firmware-code-audit` in Claude Code, or `/skill:firmware-code-audit` in Kimi Code CLI. Add the subsystem, commit range or diff you want reviewed. In any client, you can also point to the `SKILL.md` file from the catalog below.

| Task | Skill |
|---|---|
| Implement or debug a firmware change | [esp-idf-cpp-developer](../.agents/skills/esp-idf-cpp-developer/SKILL.md) |
| Plan affected files and verification for a firmware change | [firmware-change-checklist](../.agents/skills/firmware-change-checklist/SKILL.md) |
| Understand a subsystem and its call flow | [firmware-subsystem-walkthrough](../.agents/skills/firmware-subsystem-walkthrough/SKILL.md) |
| Review firmware code for defects | [firmware-code-audit](../.agents/skills/firmware-code-audit/SKILL.md) |
| Audit firmware docs against the implementation | [firmware-doc-audit](../.agents/skills/firmware-doc-audit/SKILL.md) |
| Write or update firmware and device-guide docs | [air360-firmware-docs](../.agents/skills/air360-firmware-docs/SKILL.md) |
| Maintain repo-wide README, indexes or onboarding | [air360-docs](../.agents/skills/air360-docs/SKILL.md) |
| Tag and package a release, or package an existing build | [air360-firmware-release-bundle](../.agents/skills/air360-firmware-release-bundle/SKILL.md) |

Claude's optional code and doc auditor agents preload the corresponding portable audit skills. The workflows can also run directly in a single agent session.

## Maintain and verify

- Edit the canonical skill in `.agents/skills/<name>/`. Match its directory name to the `name` field. Describe the request it should activate on, including a nearby case that needs another workflow when useful.
- Put essential decisions in `SKILL.md`. Link from it to detailed examples in `references/`, artifact templates in `assets/`, and repeatable commands in `scripts/`. Keep tool-specific adapters outside those folders.
- When adding a skill, add its catalog entry and the matching relative symlink in `.claude/skills/`. Run `python3 scripts/check_firmware_docs.py` from the repository root to check links and discovery paths. Use the [reference validator](https://agentskills.io/specification#validation) for skill frontmatter.
- When changing a trigger or a workflow, use realistic requests that should select it and close alternatives that should route elsewhere. Run them in a fresh session with no skill explicitly attached. Verify the selected skill and observable output. See the [description guide](https://agentskills.io/skill-creation/optimizing-descriptions) and [output evaluation guide](https://agentskills.io/skill-creation/evaluating-skills).

| Example request | Expected result |
|---|---|
| “Explain what happens if cellular drops during an upload.” | Walkthrough traces tasks and recovery with source links. |
| “Review this upload diff for duplicate samples.” | Code audit cites the idempotency and retry paths and returns findings. |
| “Do our docs still describe the right OTA and PPP behavior?” | Doc audit reports source-backed discrepancies and any unverified claims. |
| “Update the device guide to explain the PPP probe field.” | Firmware docs skill checks the field and edits the relevant guide section. |
| “Build the firmware on this branch to verify the patch.” | Developer skill uses the normal build. No tag or release bundle is created. |
| “Package my existing tagged build without changing tags.” | Release skill chooses the packaging script and checks the embedded version. |

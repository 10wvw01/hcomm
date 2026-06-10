# Vendored from ccu_translator

These headers are **vendored verbatim** from the `ccu_translator` repo (the
`.ccuobj` AOT compiler). They are the authoritative, hcomm-free definitions of
the `.ccuobj` format parsing + relocation; hcomm must not reimplement them.

| file | source in ccu_translator |
| --- | --- |
| `ccu/Loader/CcuobjReader.h`  | `include/ccu/Loader/CcuobjReader.h` |
| `ccu/Writer/CcuRelocFormat.h`| `include/ccu/Writer/CcuRelocFormat.h` |
| `ccu/Writer/RelocApply.h`    | `include/ccu/Writer/RelocApply.h` |

Per ccu_translator AGENTS.md ("解析层归位" / 开发优先本仓): the `.ccuobj` format
is defined there, so its parser/relocation layer lives there and is vendored
here, not rewritten. When ccu_translator bumps these (e.g. a new section, an
abiRev change), re-copy them here in the same cross-repo window. Do NOT edit
these copies locally — fix upstream and re-vendor.

Synced 2026-06-10 (ccu_translator RFC 0004 Step 5 / abiRev 3).

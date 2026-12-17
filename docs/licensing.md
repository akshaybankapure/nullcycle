# Licensing and provenance

The project intends GNU GPL version 3. The original [LICENSE](../LICENSE) is unchanged. The owner still needs to choose GPL-3.0-only or GPL-3.0-or-later for publication and define the terms for artwork. No later-version permission or brand licence is inferred here. Resolve these decisions before a public software release.

| Item | Origin | Handling |
| --- | --- | --- |
| Brand kit and licence text | Existing repository at 682812053087 | Preserve originals. Boot graphics, terminal themes, logos and icons are not linked into M1. |
| Entry, linker script, C, M2 range parser, build rules, tests, measurements and engineering notes | Written for NullCycle in this milestone | No third-party kernel source, vendored runtime, external binary objects or libraries linked. Use the project's GPLv3 intent pending the exact variant. |
| ABI, debug device and design references | Linked in [0001](decisions/0001-bootstrap.md) and [hardware support](hardware-support.md) | Interface facts and design comparisons only. |
| GCC, GNU binutils, Make, Python, QEMU and SeaBIOS | External development and emulation tools | Installed separately. Do not bundle them with the kernel without a distribution review. |

Before importing source, record the upstream URL, exact revision, paths, notices, licence expression, local edits, linkage, redistribution obligations and reviewer. Retain notices and supply corresponding source and build scripts with covered binary distributions as applicable. Block GPLv2-only incorporation into a GPLv3 derivative absent appropriate permission. Check dual licensing and later-version grants individually. See the [GNU compatibility FAQ](https://www.gnu.org/licenses/gpl-faq.html#v2v3Compatibility) and [GPLv3 terms](../LICENSE).

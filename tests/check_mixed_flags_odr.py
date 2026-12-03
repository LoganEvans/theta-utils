#!/usr/bin/env python3
# FILENAME: tests/check_mixed_flags_odr.py
# Copyright (c) 2026 Logan Evans
# SPDX-License-Identifier: MIT

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections.abc import Callable, Iterator
from contextlib import contextmanager
from pathlib import Path
from typing import NamedTuple

FORBIDDEN_INSN_RE = re.compile(
    r"(?:%r(?:1[6-9]|2[0-9]|3[01])[dwb]?\b"
    r"|\{nf\}|\{zu\}|\bccmp|\bpush2p?\b|\bpop2p?\b|\bjmpabs\b"
    r"|%ymm[0-9]+|%zmm[0-9]+"
    r"|\bvzero(?:upper|all)\b"
    r"|\bv(?:add|sub|mul|div|min|max|sqrt|rsqrt|rcp|and|andn|or|xor|mov|blend"
    r"|cmp|comi|ucomi|cvt|pack|punpck|unpck|pshuf|shuf|perm|insert|extract"
    r"|broadcast|gather|scatter|fmadd|fmsub|fnmadd|fnmsub|padd|psub|pmul"
    r"|pmadd|pand|por|pxor|pcmp|psll|psrl|psra|palignr|pabs|psign|pavg"
    r"|psad|phadd|phsub|aes|pclmul|gf2p8|sha|sm3|sm4|popcnt|lzcnt|tzcnt)\w*\b"
    r"|\b(?:addsubp[sd]|haddp[sd]|hsubp[sd]|mov(?:sh|sl|d)dup|lddqu|fisttp[slq]?)\b"
    r"|\b(?:pshufb|phadd(?:w|d|sw)|phsub(?:w|d|sw)|pmaddubsw|palignr"
    r"|pabs[bwd]|psign[bwd]|pmulhrsw)\b"
    r"|\b(?:pblend(?:vb|w)|ptest|pmuldq|pmulld|pmin(?:sb|uw|ud|sd)"
    r"|pmax(?:sb|uw|ud|sd)|pinsr[bdq]|pextr[bdq]"
    r"|pmov[sz]x(?:bw|bd|bq|wd|wq|dq)|round[ps][sd]|dpp[sd]|mpsadbw"
    r"|phminposuw|pcmp[ei]str[im]|pcmpgtq|extrq|insertq|movnts[sd])\b"
    r"|\bcrc32[bwlq]?\b|\bmovbe[wlq]?\b|\badcx[lq]?\b|\badox[lq]?\b"
    r"|\b(?:andn|bextr|blsi|blsmsk|blsr|mulx|rorx|bzhi)[lq]?\b"
    r"|\b(?:blcfill|blci|blcic|blcmsk|blcs|blsfill|blsic|t1mskc|tzmsk)[lq]?\b"
    r"|\b(?:femms|pavgusb|pf2i[dw]|pfacc|pfadd|pfcmp(?:eq|ge|gt)|pfmax|pfmin"
    r"|pfmul|pfnacc|pfpnacc|pfrcp\w*|pfrsqrt\w*|pfsub\w*|pi2f[dw]|pmulhrw|pswapd)\b"
    r"|\b(?:rdrand|rdseed|rdpid|clflushopt|clwb|cldemote|clzero|wbnoinvd"
    r"|serialize|xsusldtrk|xresldtrk|xbegin|xend|xabort|xtest"
    r"|umonitor|umwait|tpause|monitorx?|mwaitx?|enqcmds?|movdiri|movdir64b"
    r"|pconfig|hreset|invpcid|sahf|lahf|rdpkru|wrpkru|ptwrite[lq]?"
    r"|clui|stui|testui|senduipi|uiret|encls|enclu|enclv|urdmsr|uwrmsr"
    r"|prefetchw|prefetchit[01]|incssp[dq]?|rdssp[dq]?|saveprevssp|rstorssp"
    r"|wrss[dq]?|wruss[dq]?|setssbsy|clrssbsy|llwpcb|slwpcb|lwpins|lwpval"
    r"|ldtilecfg|sttilecfg|tilerelease|tilezero|tileload\w*|tilestore\w*"
    r"|tdp\w*|tcmm\w*|tconj\w*|t2rpntlvw\w*|ttransposed"
    r"|loadiwkey|encodekey(?:128|256)|aes(?:enc|dec)(?:wide)?(?:128|256)kl"
    r"|aadd|aand|aor|axor|cmp[a-z]+xadd|xsave\w*|xrstor\w*|xsetbv)\b"
    r"|\bv?pclmul\w*qdq\b"
    r"|\bv?aes(?:enc|dec|imc|keygenassist)\w*\b"
    r"|\bsha(?:1|256)\w*\b"
    r"|\bv?gf2p8\w*\b"
    r"|\bcmpxchg16b\b|\b(?:rd|wr)[fg]sbase[lq]?\b"
    r"|\bmovrs[bwlq]?\b|\brdpru\b"
    r"|\bpopcnt[bwlq]?\b|\blzcnt[bwlq]?\b|\btzcnt[bwlq]?\b"
    r"|\bshlx[lq]?\b|\bshrx[lq]?\b|\bsarx[lq]?\b"
    r"|\bpext[lq]?\b|\bpdep[lq]?\b)",
    re.IGNORECASE,
)

# XOP shares the 0x8f opcode with POP (map-select >= 8); 0f 38 / 0f 3a 3-byte
# escape maps and `0f 01 e8` (`serialize`) contain exclusively post-SSE2 instructions.
FORBIDDEN_OPCODE_RE = re.compile(
    r"^\s*[0-9a-f]+:[ \t]+(?:(?:26|2e|36|3e|64|65|66|67|f0|f2|f3|4[0-9a-f])\s+)*"
    r"(?:(?:c4|c5|62|d5)\s+[0-9a-f]{2}"
    r"|0f\s+3[8a]\s+[0-9a-f]{2}"
    r"|0f\s+01\s+e8"
    r"|8f\s+(?:[0-9a-f][89a-f]|[13579bdf][0-7]))\b",
    re.IGNORECASE,
)
# GNU/LLVM objdump wraps long instructions onto hex-only continuation lines
# (`  1007:\tc5 f8 58 ` or `  1007: c5 f8 58`) that have NO `\t<mnemonic>` column.
INSN_LINE_RE = re.compile(
    r"^\s*(?P<addr>[0-9a-f]+):[ \t]+"
    r"(?:(?P<bytes>(?:[0-9a-f]{8}|[0-9a-f]{2})(?:[ \t]+[0-9a-f]{2})*)[ \t]+)?"
    r"(?P<asm>(?!(?:[0-9a-f]{2}|[0-9a-f]{8})(?:[ \t]|$))[a-z.({].*)$",
    re.IGNORECASE,
)
CONTINUATION_LINE_RE = re.compile(
    r"^\s*[0-9a-f]+:[ \t]+(?:[0-9a-f]{2}[ ]*)+\s*$", re.IGNORECASE
)
DEF_HEADER_RE = re.compile(r"^[0-9a-f]+\s+<(.+)>:\s*$")
# Address-keyed function header (`0000000000401003 <helper>:`), so same-named
# local/static symbols at distinct addresses are never merged.
FUNC_HEADER_RE = re.compile(r"^([0-9a-f]+)\s+<(.+)>:\s*$", re.IGNORECASE)
INSN_ADDR_RE = re.compile(r"^\s*([0-9a-f]+):", re.IGNORECASE)
SECTION_HEADER_RE = re.compile(r"^Disassembly of section (\S+):\s*$")
X86_BRANCH_MNEMONICS = (
    r"lcall[wlq]?|callq?|jmpabs|ljmp[wlq]?|jmpq?|xbegin|"
    r"j(?:ecxz|rcxz|nae|nbe|nge|nle|ae|be|ge|le|na|nb|nc|ne|ng|"
    r"nl|no|np|ns|nz|pe|po|a|b|c|e|g|l|o|p|s|z)|loop(?:ne|nz|e|z)?"
)
X86_BRANCH_RE = re.compile(
    r"^(?:(?:rex(?:\.[a-z0-9]+)?|\{[a-z0-9]+\}|bnd|notrack|data16|addr32|"
    r"cs|ds|es|fs|gs|ss|rep(?:e|ne|z|nz)?)\s+)*"
    rf"(?P<mnemonic>{X86_BRANCH_MNEMONICS})\b",
    re.IGNORECASE,
)
X86_UNCOND_TERMINATOR_RE = re.compile(
    r"^(?:(?:rex(?:\.[a-z0-9]+)?|\{[a-z0-9]+\}|bnd|notrack|data16|addr32|"
    r"cs|ds|es|fs|gs|ss|rep(?:e|ne|z|nz)?)\s+)*"
    r"(?:ret[fqw]?|l?jmp[wlq]?|jmpabs|ud2|hlt|iret[dqw]?|uiret)\b",
    re.IGNORECASE,
)
SYMTAB_FUNC_RE = re.compile(
    r"^([0-9a-f]+)\s+[lgu!wCWIidDFfO ]*F\s+(\S+)\s+([0-9a-f]+)"
    r"\s+(?:\.(?:hidden|protected|internal)\s+)?(.+?)\s*$"
)
CALL_TARGET_RE = re.compile(
    rf"\b(?:{X86_BRANCH_MNEMONICS})"
    r"\s+(?:\$0x|0x)?(?P<addr>[0-9a-f]+)\s+<(?P<label>.+)>\s*$",
    re.IGNORECASE,
)
RELOC_ROW_RE = re.compile(
    r"^\s*([0-9a-f]+):\s*(R_(?:X86_64|AARCH64)_[A-Z0-9_]+)\s+(\S.*?)\s*$",
    re.IGNORECASE,
)
CALL_OFFSET_RE = re.compile(r"\+0x[0-9a-f]+$", re.IGNORECASE)
# Only a trailing NUMERIC addend may be stripped from relocation targets and
# `<sym+0x...>` labels; `-extra` / `+suffix` symbol characters must survive.
RELOC_ADDEND_RE = re.compile(r"[-+](?:0x[0-9a-f]+|\d+)$", re.IGNORECASE)
BRANCH_LABEL_RE = re.compile(r"<(.+?)(?:[-+]0x[0-9a-f]+)?>\s*$", re.IGNORECASE)
EXACT_BRANCH_LABEL_RE = re.compile(r"<([^<>+-]+?)>\s*$")


class DisasmFunction(NamedTuple):
    """One objdump function block; same-named blocks are kept separately."""

    start_addr: int
    name: str
    lines: list[str]
    insn_addrs: set[int]
    section: str = ""
    insn_relocs: dict[int, list[str]] | None = None
    insn_raw_relocs: dict[int, list[tuple[str, str]]] | None = None
    interior_labels: dict[str, int] | None = None
    has_elf_size: bool = False

    def instructions(self) -> Iterator[tuple[str, str, tuple[str, ...]]]:
        """Yield each instruction line, its assembly, and its relocation symbols."""
        for line, asm, relocs, _raw in self.raw_instructions():
            yield line, asm, relocs

    def raw_instructions(
        self,
    ) -> Iterator[tuple[str, str, tuple[str, ...], tuple[tuple[str, str], ...]]]:
        """Yield line, assembly, stripped relocation symbols, and raw (type, target) pairs."""
        relocations = self.insn_relocs or {}
        raw_relocations = self.insn_raw_relocs or {}
        for line in self.lines:
            match = INSN_LINE_RE.match(line)
            if match:
                addr = int(match.group("addr"), 16)
                yield (
                    line,
                    match.group("asm"),
                    tuple(relocations.get(addr, ())),
                    tuple(raw_relocations.get(addr, ())),
                )


def block_falls_through(block: DisasmFunction) -> bool:
    """Return True if an unsized block can fall through into the next same-section label."""
    if block.has_elf_size:
        return False
    last_asm: str | None = None
    for _line, asm, _relocs in block.instructions():
        if re.match(
            r"^(?:(?:cs|ds|es|fs|gs|ss|data16|addr32|rex(?:\.[a-z0-9]+)?)\s+)*"
            r"(?:nop[wlq]?|xchg\s+%ax,\s*%ax|int3)\b",
            asm,
            re.IGNORECASE,
        ):
            continue
        last_asm = asm
    if last_asm is None:
        return True
    return X86_UNCOND_TERMINATOR_RE.match(last_asm) is None


def expand_fallthrough_indices(
    blocks: list[DisasmFunction], seed_indices: list[int]
) -> list[int]:
    """Include consecutive same-section fallthrough blocks starting from `seed_indices`."""
    expanded: list[int] = []
    seen: set[int] = set()
    for start_idx in seed_indices:
        k = start_idx
        while k < len(blocks) and k not in seen:
            seen.add(k)
            expanded.append(k)
            if (
                block_falls_through(blocks[k])
                and k + 1 < len(blocks)
                and blocks[k + 1].section == blocks[k].section
            ):
                k += 1
            else:
                break
    return expanded


def parse_disasm_functions(disasm: str) -> list[DisasmFunction]:
    """Parse EVERY objdump function block as an address-keyed record.

    Blocks are never keyed or merged by display name, so a later local/static
    `<helper>` cannot overwrite an earlier `<helper>` at a different address.
    When `objdump -t` symbol-table rows are present, non-function interior labels
    inside a sized `STT_FUNC` (`[start_addr, start_addr + size)`) stay merged into
    the enclosing function record rather than truncating its body.
    """
    func_spans: dict[tuple[str, int], int] = {}
    for line in disasm.splitlines():
        stm = SYMTAB_FUNC_RE.match(line)
        if stm:
            sym_addr = int(stm.group(1), 16)
            sym_sec = stm.group(2)
            sym_size = int(stm.group(3), 16)
            if sym_size > 0:
                end_addr = sym_addr + sym_size
                key = (sym_sec, sym_addr)
                func_spans[key] = max(func_spans.get(key, 0), end_addr)

    blocks: list[DisasmFunction] = []
    section = ""
    cur: DisasmFunction | None = None
    enclosing_func: DisasmFunction | None = None
    enclosing_end: int = 0
    relocations: dict[int, list[str]] = {}
    raw_relocations: dict[int, list[tuple[str, str]]] = {}
    last_insn_addr: int | None = None
    for line in disasm.splitlines():
        sm = SECTION_HEADER_RE.match(line)
        if sm:
            section = sm.group(1)
            cur = None
            enclosing_func = None
            enclosing_end = 0
            continue
        hm = FUNC_HEADER_RE.match(line)
        if hm:
            start_addr = int(hm.group(1), 16)
            label_name = hm.group(2)
            if (
                enclosing_func is not None
                and enclosing_func.section == section
                and enclosing_func.start_addr < start_addr < enclosing_end
                and (section, start_addr) not in func_spans
            ):
                cur = enclosing_func
                relocations = cur.insn_relocs if cur.insn_relocs is not None else {}
                raw_relocations = (
                    cur.insn_raw_relocs if cur.insn_raw_relocs is not None else {}
                )
                if cur.interior_labels is not None:
                    cur.interior_labels[label_name] = start_addr
                cur.insn_addrs.add(start_addr)
                last_insn_addr = None
                continue
            relocations = {}
            raw_relocations = {}
            interior_labels: dict[str, int] = {}
            last_insn_addr = None
            span_end = func_spans.get((section, start_addr), 0)
            cur = DisasmFunction(
                start_addr,
                label_name,
                [],
                {start_addr},
                section,
                relocations,
                raw_relocations,
                interior_labels,
                span_end > start_addr,
            )
            blocks.append(cur)
            if span_end > start_addr:
                enclosing_func = cur
                enclosing_end = span_end
            else:
                enclosing_func = None
                enclosing_end = 0
            continue
        if cur is None:
            continue
        if not line.strip():
            cur = None
            continue
        rm = RELOC_ROW_RE.match(line)
        if rm:
            # x86 relocations usually point into the instruction encoding.
            if last_insn_addr is not None and int(rm.group(1), 16) >= last_insn_addr:
                reloc_type = rm.group(2).upper()
                raw_target = rm.group(3)
                symbol = RELOC_ADDEND_RE.sub("", raw_target)
                relocations.setdefault(last_insn_addr, []).append(symbol)
                raw_relocations.setdefault(last_insn_addr, []).append(
                    (reloc_type, raw_target)
                )
            continue
        im = INSN_LINE_RE.match(line)
        if im:
            insn_addr = int(im.group("addr"), 16)
            if enclosing_end > 0 and insn_addr >= enclosing_end:
                cur = None
                enclosing_func = None
                enclosing_end = 0
                continue
            last_insn_addr = insn_addr
            cur.insn_addrs.add(last_insn_addr)
            cur.lines.append(line)
    return blocks


def disassemble(
    obj: Path, env: dict[str, str], label: str, *, demangle: bool = True
) -> str:
    flags = ["-t", "-dr", "-C"] if demangle else ["-t", "-dr"]
    return run_cmd(["objdump", *flags, str(obj)], env, label).stdout


def is_forbidden_instruction(line: str) -> bool:
    m = INSN_LINE_RE.match(line)
    if not m:
        return False
    if FORBIDDEN_OPCODE_RE.search(line):
        return True
    asm = m.group("asm")
    operands = asm.split("#", 1)[0].split("<", 1)[0]
    return FORBIDDEN_INSN_RE.search(operands) is not None


def resolve_branch_targets(
    blocks: list[DisasmFunction], cur_idx: int, target_addr: int, target_label: str
) -> list[int]:
    """Resolve a direct call/branch to function-block indices.

    In linked binaries (unique section VMAs), numeric `target_addr` resolves
    first, preferring same-section blocks. In `-ffunction-sections` relocatable
    objects (multiple sections starting at 0), numeric matching is restricted
    strictly to the branching block's own section so section-relative offsets in
    other `.text.*` sections never alias, while cross-section `<fn.cold>` labels
    resolve by name.
    """
    stripped_label = CALL_OFFSET_RE.sub("", target_label)
    names = {target_label, stripped_label}
    section = blocks[cur_idx].section
    zero_sections = {b.section for b in blocks if b.section and b.start_addr == 0}
    is_relocatable_multi_sec = len(zero_sections) > 1

    same_section = [
        idx
        for idx, block in enumerate(blocks)
        if block.section == section
        and (block.start_addr == target_addr or target_addr in block.insn_addrs)
    ]
    cross_sec_named = [
        idx
        for idx, block in enumerate(blocks)
        if block.section != section and block.name in names
    ]
    if same_section and not (
        is_relocatable_multi_sec
        and cross_sec_named
        and stripped_label != blocks[cur_idx].name
    ):
        return same_section
    if not is_relocatable_multi_sec:
        by_addr = [
            idx
            for idx, block in enumerate(blocks)
            if block.start_addr == target_addr or target_addr in block.insn_addrs
        ]
        if by_addr:
            return by_addr
    return [idx for idx, block in enumerate(blocks) if block.name in names]


def parse_relocation_addend(raw_target: str) -> tuple[str, int]:
    """Split `sym[+-0xhex|dec]` into `(sym, signed_addend)`."""
    match = RELOC_ADDEND_RE.search(raw_target)
    if match is None:
        return raw_target, 0
    return raw_target[: match.start()], int(match.group(0), 0)


X86_PC_REL_ADJUST = {
    "R_X86_64_PC8": 1,
    "R_X86_64_PC16": 2,
    "R_X86_64_PC32": 4,
    "R_X86_64_PLT32": 4,
    "R_X86_64_GOTPCREL": 4,
    "R_X86_64_GOTPCRELX": 4,
    "R_X86_64_REX_GOTPCRELX": 4,
    "R_X86_64_CODE_4_GOTPCRELX": 4,
    "R_X86_64_PC64": 8,
}


def resolve_relocation_targets(
    blocks: list[DisasmFunction], reloc_type: str, raw_target: str
) -> list[int]:
    symbol, addend = parse_relocation_addend(raw_target)
    name = symbol.removesuffix("@plt")
    pc_adj = X86_PC_REL_ADJUST.get(reloc_type, 0)
    delta = addend + pc_adj
    if name == ".text" or name.startswith(".text."):
        exact = [
            idx
            for idx, block in enumerate(blocks)
            if block.section == name
            and (block.start_addr == delta or delta in block.insn_addrs)
        ]
        if exact:
            return exact
        return [idx for idx, block in enumerate(blocks) if block.section == name]

    matched: list[tuple[int, int]] = []
    for idx, block in enumerate(blocks):
        if name in (block.name.removesuffix("@plt"), block.name.split("(", 1)[0]):
            matched.append((idx, block.start_addr))
        elif block.interior_labels and name in block.interior_labels:
            matched.append((idx, block.interior_labels[name]))
    if not matched:
        return []
    if delta == 0:
        return [idx for idx, _base in matched]
    eff_targets: list[int] = []
    for idx, base_addr in matched:
        eff_addr = base_addr + delta
        sec = blocks[idx].section
        for b_idx, block in enumerate(blocks):
            if block.section == sec and (
                block.start_addr == eff_addr or eff_addr in block.insn_addrs
            ):
                eff_targets.append(b_idx)
    if not eff_targets:
        raise RuntimeError(
            f"Relocation {reloc_type} {raw_target} lands at unmapped offset {delta:+#x}"
        )
    return eff_targets


def scan_disasm_reachability(
    disasm: str, label: str, extra_roots: tuple[str, ...] = ()
) -> None:
    blocks = parse_disasm_functions(disasm)
    root_tokens = (
        "init_runtime_caps(",
        "capture_avx2_tu_baseline_snapshot(",
        "capture_baseline_tu_snapshot(",
        *extra_roots,
    )
    roots = [
        idx
        for idx, block in enumerate(blocks)
        if any(tok in block.name for tok in root_tokens)
    ]
    has_init_root = any("init_runtime_caps(" in blocks[idx].name for idx in roots)
    if not extra_roots and not has_init_root:
        raise RuntimeError(f"[{label}] Missing init_runtime_caps definition")
    if extra_roots and not roots:
        raise RuntimeError(
            f"[{label}] Missing requested root definitions: {extra_roots}"
        )

    visited: set[int] = set()
    stack = list(roots)
    while stack:
        idx = stack.pop()
        if idx in visited:
            continue
        visited.add(idx)
        block = blocks[idx]
        if (
            block_falls_through(block)
            and idx + 1 < len(blocks)
            and blocks[idx + 1].section == block.section
        ):
            stack.append(idx + 1)
        for line, asm, _relocations, raw_relocs in block.raw_instructions():
            if is_forbidden_instruction(line):
                body = "\n".join(block.lines)
                raise RuntimeError(
                    f"[{label}] Non-baseline instruction in {block.name} "
                    f"@ {block.start_addr:#x}:\n  {line}\nFull body:\n{body}"
                )
            if raw_relocs:
                for rtype, rtarget in raw_relocs:
                    stack.extend(resolve_relocation_targets(blocks, rtype, rtarget))
                continue
            cm = CALL_TARGET_RE.search(asm)
            if cm is None:
                continue
            target_label = cm.group("label")
            if CALL_OFFSET_RE.sub("", target_label).endswith("@plt"):
                continue
            target_addr = int(cm.group("addr"), 16)
            targets = resolve_branch_targets(blocks, idx, target_addr, target_label)
            stack.extend(targets)


# LLVM `sanitizer_flag_parser.cpp` (`FlagParser`) separators and quotes.
TSAN_FLAG_SEPARATORS = frozenset(" \t\n\r:,")
TSAN_FLAG_QUOTES = frozenset("'\"")
TSAN_FLAG_VALUE_STOP = TSAN_FLAG_SEPARATORS | TSAN_FLAG_QUOTES
TSAN_FLAG_KEY_RE = re.compile(r"[A-Za-z0-9_]+")
# Keys this harness owns or that can inject indirect flag files; explicit
# trailing `report_bugs=1 exitcode=66 halt_on_error=1` overrides are appended.
TSAN_FORCED_KEYS = {
    "report_bugs",
    "exitcode",
    "halt_on_error",
    "report_atomic_races",
    "include",
    "include_if_exists",
}
TSAN_FORCED_TAIL = ("report_bugs=1", "exitcode=66", "halt_on_error=1")
TSAN_EMPTY_VALUES = {"", '""', "''"}


def skip_to_unquoted_separator(text: str, pos: int) -> int:
    """Return the index of the next flag separator outside any quotes."""
    end = len(text)
    while pos < end and text[pos] not in TSAN_FLAG_SEPARATORS:
        if text[pos] in TSAN_FLAG_QUOTES:
            close = text.find(text[pos], pos + 1)
            if close < 0:
                return end
            pos = close + 1
        else:
            pos += 1
    return pos


def tokenize_sanitizer_flags(inherited: str) -> list[tuple[str, str]]:
    """Split sanitizer options like LLVM's `FlagParser`.

    Whitespace, `:` and `,` separate flags outside single/double quotes, and
    quoted values may contain separators. Returns `(key, raw_value)` pairs with
    quotes preserved. Malformed tokens (no `key=`, unterminated quotes, junk
    after a closing quote, stray quotes in unquoted values) are dropped.
    """
    entries: list[tuple[str, str]] = []
    end = len(inherited)
    pos = 0
    while pos < end:
        if inherited[pos] in TSAN_FLAG_SEPARATORS:
            pos += 1
            continue
        km = TSAN_FLAG_KEY_RE.match(inherited, pos)
        if km is None or km.end() >= end or inherited[km.end()] != "=":
            pos = skip_to_unquoted_separator(inherited, pos)
            continue
        key = km.group(0)
        vstart = km.end() + 1
        if vstart < end and inherited[vstart] in TSAN_FLAG_QUOTES:
            close = inherited.find(inherited[vstart], vstart + 1)
            pos = end if close < 0 else close + 1
            trailing = inherited[pos] if pos < end else ""
            if close < 0 or (trailing and trailing not in TSAN_FLAG_SEPARATORS):
                pos = skip_to_unquoted_separator(inherited, pos)
                continue
        else:
            pos = vstart
            while pos < end and inherited[pos] not in TSAN_FLAG_VALUE_STOP:
                pos += 1
            if pos < end and inherited[pos] in TSAN_FLAG_QUOTES:
                pos = skip_to_unquoted_separator(inherited, pos)
                continue
        entries.append((key, inherited[vstart:pos]))
    return entries


def build_tsan_options(inherited: str) -> str:
    """Filter inherited TSAN_OPTIONS and force halting on reported races.

    Harness-owned keys and empty values are dropped; compatible entries
    (including quoted values) are preserved verbatim.
    """
    kept = [
        f"{key}={value}"
        for key, value in tokenize_sanitizer_flags(inherited)
        if key not in TSAN_FORCED_KEYS and value not in TSAN_EMPTY_VALUES
    ]
    kept.extend(TSAN_FORCED_TAIL)
    return " ".join(kept)


def is_tsan_aslr_startup_conflict(stderr: str) -> bool:
    startup_failures = (
        "unexpected memory mapping",
        "failed to intercept",
        "shadow memory range interleaves",
    )
    saw_startup_conflict = False
    for raw_line in stderr.splitlines():
        low = raw_line.strip().lower()
        if not low:
            continue
        is_startup_line = any(marker in low for marker in startup_failures)
        if is_startup_line:
            saw_startup_conflict = True
            continue
        if "threadsanitizer:" in low:
            return False
    return saw_startup_conflict


def has_indirect_branch_operand(asm: str) -> bool:
    return "*" in asm.split("#", 1)[0].split("<", 1)[0]


def is_local_direct_branch(asm: str, blocks: list[DisasmFunction]) -> bool:
    if has_indirect_branch_operand(asm):
        return False
    branch = X86_BRANCH_RE.match(asm)
    if branch and branch.group("mnemonic").lower().startswith(
        ("lcall", "ljmp", "jmpabs", "xbegin")
    ):
        return False
    target = CALL_TARGET_RE.search(asm)
    if target is None:
        return False
    addr = int(target.group("addr"), 16)
    name = CALL_OFFSET_RE.sub("", target.group("label"))
    return any(
        (
            block.name == name
            or (block.interior_labels is not None and name in block.interior_labels)
        )
        and addr in block.insn_addrs
        for block in blocks
    )


def audit_cx16_guarded_disasm(disasm: str, label: str) -> None:
    if re.search(r"\bcmpxchg16b\b", disasm, re.IGNORECASE):
        raise RuntimeError(f"[{label}] Found forbidden cmpxchg16b:\n{disasm}")

    allowed_atomic_relocs = {
        "__atomic_compare_exchange_16",
        "__atomic_compare_exchange",
    }
    allowed_raw_reloc_targets = {f"{sym}-0x4" for sym in allowed_atomic_relocs} | {
        f"{sym}@PLT-0x4" for sym in allowed_atomic_relocs
    }
    allowed_reloc_types = {"R_X86_64_PLT32", "R_X86_64_PC32"}
    approved_call_count = 0
    all_blocks = parse_disasm_functions(disasm)
    gate_seed = [
        idx for idx, block in enumerate(all_blocks) if "test_isa_gate" in block.name
    ]
    gate_blocks = [
        all_blocks[idx] for idx in expand_fallthrough_indices(all_blocks, gate_seed)
    ]
    for gate in gate_blocks:
        for line, asm, relocations, raw_relocs in gate.raw_instructions():
            branch = X86_BRANCH_RE.match(asm)
            symbols = {symbol.removesuffix("@plt") for symbol in relocations}
            if symbols - allowed_atomic_relocs:
                raise RuntimeError(
                    f"[{label}] Unapproved relocation in test_isa_gate: "
                    f"{sorted(symbols)}\n{line}\n{disasm}"
                )
            if branch is None:
                if raw_relocs:
                    raise RuntimeError(
                        f"[{label}] Unapproved non-branch relocation in test_isa_gate: "
                        f"{raw_relocs}\n{line}\n{disasm}"
                    )
                continue
            mnemonic = branch.group("mnemonic").lower()
            if has_indirect_branch_operand(asm) or mnemonic.startswith(
                ("lcall", "ljmp")
            ):
                raise RuntimeError(
                    f"[{label}] Indirect call/jump forbidden in test_isa_gate: "
                    f"{line}\n{disasm}"
                )
            if mnemonic not in {"call", "callq", "jmp", "jmpq"}:
                if raw_relocs or not is_local_direct_branch(asm, gate_blocks):
                    raise RuntimeError(
                        f"[{label}] Out-of-gate conditional branch in test_isa_gate: "
                        f"{line}\n{disasm}"
                    )
                continue
            exact_target = EXACT_BRANCH_LABEL_RE.search(asm)
            if raw_relocs:
                if any(
                    rtype not in allowed_reloc_types
                    or rtarget not in allowed_raw_reloc_targets
                    for rtype, rtarget in raw_relocs
                ):
                    raise RuntimeError(
                        f"[{label}] Non-entrypoint or unapproved atomic relocation "
                        f"{raw_relocs} in test_isa_gate:\n{line}\n{disasm}"
                    )
                approved_call_count += 1
            elif (
                exact_target
                and exact_target.group(1).removesuffix("@plt") in allowed_atomic_relocs
            ):
                approved_call_count += 1
            elif mnemonic.startswith("call") or not is_local_direct_branch(
                asm, gate_blocks
            ):
                raise RuntimeError(
                    f"[{label}] Unapproved/unresolved call or jump in test_isa_gate: "
                    f"{line}\n{disasm}"
                )

    if approved_call_count < 1:
        raise RuntimeError(
            f"[{label}] Expected >=1 approved atomic fallback call in test_isa_gate:\n{disasm}"
        )


def expect_disasm_rejection(
    audit: Callable[[str, str], None], disasm: str, label: str, expected: str
) -> None:
    try:
        audit(disasm, label)
    except RuntimeError as exc:
        if expected not in str(exc):
            raise
        return
    raise RuntimeError(f"[{label}] Audit accepted a forbidden instruction or target")


def select_tsan_exe_link_flags(
    compiler: str,
    probe_tsan_o: Path,
    probe_tsan_bin: Path,
    tsan_runtime: Path,
    env: dict[str, str],
    mode: str,
    runner=subprocess.run,
) -> list[str]:
    direct_probe = runner(
        [
            compiler,
            "-fsanitize=thread",
            "-pie",
            str(probe_tsan_o),
            "-o",
            str(probe_tsan_bin),
        ],
        check=False,
        env=env,
        capture_output=True,
        text=True,
    )
    if direct_probe.returncode == 0:
        return [
            "-fsanitize=thread",
            f"-Wl,-rpath,{tsan_runtime.parent}",
        ]
    err_low = (direct_probe.stderr or "").lower()
    missing_unversioned_tsan = (
        "cannot find -ltsan" in err_low or "unable to find library -ltsan" in err_low
    )
    if not missing_unversioned_tsan:
        raise RuntimeError(
            f"[{mode}:probe-tsan-direct-link] Direct -fsanitize=thread link failed "
            f"(rc={direct_probe.returncode}):\n"
            f"stdout:\n{direct_probe.stdout}\nstderr:\n{direct_probe.stderr}"
        )
    fallback_flags = [
        "-pie",
        "-Wl,--no-as-needed",
        str(tsan_runtime),
        "-pthread",
        "-ldl",
        "-lm",
        f"-Wl,-rpath,{tsan_runtime.parent}",
    ]
    verify_tsan_probe_link(
        [
            compiler,
            *fallback_flags,
            str(probe_tsan_o),
            "-o",
            str(probe_tsan_bin),
        ],
        env,
        f"{mode}:probe-tsan-link",
        runner=runner,
    )
    return fallback_flags


def self_test_scanner() -> None:
    sample_ok = (
        "0000000000001000 <theta::arch::detail::init_runtime_caps()>:\n"
        "    1000:\t55                   \tpush   %rbp\n"
        "    1001:\t0f a2                \tcpuid\n"
        "    1003:\t8f 07                \tpop    (%rdi)\n"
        "    1005:\t48 b8 00 00 00 00 00 \tmovabs $0x58f8c50000000000,%rax\n"
        "    100c:\tc5 f8 58 \n"
        "    100f:\tc3                   \tret\n"
    )
    blocks = parse_disasm_functions(sample_ok)
    assert [b.name for b in blocks] == ["theta::arch::detail::init_runtime_caps()"]
    assert blocks[0].start_addr == 0x1000
    assert len(blocks[0].lines) == 5
    assert blocks[0].insn_addrs == {0x1000, 0x1001, 0x1003, 0x1005, 0x100F}
    scan_disasm_reachability(sample_ok, "self-test-baseline")

    must_fail = [
        "    1010:\tf3 0f b8 c2          \tpopcntl %edx,%eax",
        "    1014:\tf3 0f bd c1          \tlzcntl %ecx,%eax",
        "    1018:\tc4 e2 71 f7 c0       \tshlxl  %ecx,%eax,%eax",
        "    101d:\tc5 f9 ef c0          \tvpxor  %xmm0,%xmm0,%xmm0",
        "    1021:\t62 f4 7c 08 09 f7    \t{nf} or %rsi,%rdi",
        "    1027:\td5 10 89 d5          \tmov    %edx,%r21d",
        "    102b:\t66 0f 3a 44 c1 00    \tpclmulqdq $0x0,%xmm1,%xmm0",
        "    102d:\t66 0f 3a 44 c1 00    \tpclmullqlqdq %xmm1,%xmm0",
        "    102f:\t66 0f 38 dc c1       \taesenc %xmm1,%xmm0",
        "    1031:\td5 00 a1 00 10       \tjmpabs $0x1000",
        "    1035:\td5 08 ff f5          \tpush2p %r12,%r13",
        "    1039:\td5 08 8f c4          \tpop2p  %r12,%r13",
        "    1040:\tf0 48 0f c7 0f       \tlock cmpxchg16b (%rdi)",
        "    1045:\tf3 48 0f ae c0       \trdfsbaseq %rax",
        "    104a:\t66 0f 38 cf c1       \tgf2p8mulb %xmm1,%xmm0",
        "    104e:\t0f 38 8b 07          \tmovrs  (%rdi),%eax",
        "    1052:\t0f 01 fd             \trdpru",
        "    1055:\t                     \tvgf2p8mulb %xmm0,%xmm1,%xmm2",
        "    1058:\t                     \tvaddps %xmm0,%xmm1,%xmm2",
        "    105c:\tc4 e1 78 58 c1       \t(bad)",
        "    1061:\tc5 f8 58 c1          \t(bad)",
        "    1065:\t62 f1 7c 08 58 c1    \t(bad)",
        "    106b:\t8f e8 78 85 c1 00    \t(bad)",
        "    1071:\td5 10 89 d5          \t(bad)",
        "    1075:\t67 c5 f8 58 00       \t(bad)",
    ]
    root_header = sample_ok.splitlines()[0]
    for bad in must_fail:
        try:
            scan_disasm_reachability(f"{root_header}\n{bad}\n", "self-test-opcode")
        except RuntimeError as exc:
            if bad not in str(exc):
                raise
        else:
            raise RuntimeError(f"Scanner self-test missed forbidden line: {bad}")

    templated_bad = (
        "0000000000001000 <theta::arch::detail::init_runtime_caps()>:\n"
        "    1000:\te8 0b 00 00 00       \tcallq  1010 <theta::arch::detail::Helper<(theta::arch::Tier)4>::run()>\n"
        "    1005:\tc3                   \tret\n\n"
        "0000000000001010 <theta::arch::detail::Helper<(theta::arch::Tier)4>::run()>:\n"
        "    1010:\t66 0f 3a 44 c1 00    \tpclmullqlqdq %xmm1,%xmm0\n"
        "    1016:\tc3                   \tret\n"
    )
    caught = False
    try:
        scan_disasm_reachability(templated_bad, "self-test-templated")
    except RuntimeError:
        caught = True
    if not caught:
        raise RuntimeError(
            "Scanner self-test failed to traverse templated call target containing '>'!"
        )

    jcc_cold_bad = (
        "0000000000001000 <theta::arch::detail::init_runtime_caps()>:\n"
        "    1000:\t75 0e                \tjne    1010 <helper_outside_roots.cold>\n"
        "    1002:\tc3                   \tret\n\n"
        "0000000000001010 <helper_outside_roots.cold>:\n"
        "    1010:\tc5 f8 58 c1          \tvaddps %xmm1,%xmm0,%xmm0\n"
        "    1014:\tc3                   \tret\n"
    )
    caught_jcc = False
    try:
        scan_disasm_reachability(jcc_cold_bad, "self-test-jcc-cold")
    except RuntimeError:
        caught_jcc = True
    if not caught_jcc:
        raise RuntimeError(
            "Scanner self-test failed to traverse conditional branch (jne) into external .cold symbol!"
        )
    jcc_cold_unreached = jcc_cold_bad.replace(
        "75 0e                \tjne    1010 <helper_outside_roots.cold>",
        "90                   \tnop",
    )
    scan_disasm_reachability(jcc_cold_unreached, "self-test-jcc-unreached-control")

    dup_helper = (
        "0000000000401000 <theta::arch::detail::init_runtime_caps()>:\n"
        "  401000:\t75 01                \tjne    401003 <helper>\n"
        "  401002:\tc3                   \tret\n\n"
        "0000000000401003 <helper>:\n"
        "  401003:\tc5 f8 58 c1          \tvaddps %xmm1,%xmm0,%xmm0\n"
        "  401007:\tc3                   \tret\n\n"
        "0000000000401008 <helper>:\n"
        "  401008:\tc3                   \tret\n"
    )
    dup_layout = [(b.start_addr, b.name) for b in parse_disasm_functions(dup_helper)]
    expected_layout = [
        (0x401000, "theta::arch::detail::init_runtime_caps()"),
        (0x401003, "helper"),
        (0x401008, "helper"),
    ]
    assert dup_layout == expected_layout, dup_layout
    try:
        scan_disasm_reachability(dup_helper, "self-test-dup-helper-401003")
    except RuntimeError as exc:
        if "vaddps" not in str(exc) or "0x401003" not in str(exc):
            raise
    else:
        raise RuntimeError(
            "Scanner merged same-named <helper> blocks instead of resolving 401003!"
        )
    dup_helper_ok = dup_helper.replace(
        "jne    401003 <helper>", "jne    401008 <helper>"
    )
    assert dup_helper_ok != dup_helper
    scan_disasm_reachability(dup_helper_ok, "self-test-dup-helper-401008")
    dup_helper_unlinked = dup_helper.replace(
        "jne    401003 <helper>", "jne    500000 <helper>"
    )
    try:
        scan_disasm_reachability(dup_helper_unlinked, "self-test-dup-helper-by-name")
    except RuntimeError as exc:
        if "vaddps" not in str(exc):
            raise
    else:
        raise RuntimeError(
            "Scanner name fallback skipped a same-named <helper> function block!"
        )

    reloc_two_zero_secs = (
        "Disassembly of section .text._ZN5theta4arch6detail17init_runtime_capsEv:\n\n"
        "0000000000000000 <theta::arch::detail::init_runtime_caps()>:\n"
        "   0:\te9 00 00 00 00       \tjmp    5 <theta::arch::detail::init_runtime_caps()+0x5>\n\n"
        "Disassembly of section .text.unrelated_avx2_fn:\n\n"
        "0000000000000000 <unrelated_avx2_fn()>:\n"
        "   0:\t90                   \tnop\n"
        "   1:\t90                   \tnop\n"
        "   2:\t90                   \tnop\n"
        "   3:\t90                   \tnop\n"
        "   4:\t90                   \tnop\n"
        "   5:\tc5 f8 58 c1          \tvaddps %xmm1,%xmm0,%xmm0\n"
        "   9:\tc3                   \tret\n"
    )
    reloc_blocks = parse_disasm_functions(reloc_two_zero_secs)
    assert resolve_branch_targets(
        reloc_blocks, 0, 5, "theta::arch::detail::init_runtime_caps()+0x5"
    ) == [0]
    scan_disasm_reachability(reloc_two_zero_secs, "self-test-two-zero-sections")

    reloc_cross_cold_bad = (
        "Disassembly of section .text._ZN5theta4arch6detail17init_runtime_capsEv:\n\n"
        "0000000000000000 <theta::arch::detail::init_runtime_caps()>:\n"
        "   0:\t75 00                \tjne    0 <init_runtime_caps.cold>\n"
        "   2:\tc3                   \tret\n\n"
        "Disassembly of section .text.unlikely:\n\n"
        "0000000000000000 <init_runtime_caps.cold>:\n"
        "   0:\tc5 f8 58 c1          \tvaddps %xmm1,%xmm0,%xmm0\n"
        "   4:\tc3                   \tret\n"
    )
    assert resolve_branch_targets(
        parse_disasm_functions(reloc_cross_cold_bad), 0, 0, "init_runtime_caps.cold"
    ) == [1]
    caught_reloc_cold = False
    try:
        scan_disasm_reachability(reloc_cross_cold_bad, "self-test-reloc-cold")
    except RuntimeError:
        caught_reloc_cold = True
    assert caught_reloc_cold

    assert is_forbidden_instruction(
        "    1055:\t                     \tvgf2p8mulb %xmm0,%xmm1,%xmm2"
    )
    reloc_caller = (
        "Disassembly of section .text.init:\n\n"
        "0000000000000000 <init_runtime_caps()>:\n"
        "   0: e8 00 00 00 00 callq 5 <init_runtime_caps()+0x5>\n"
        "   1: R_X86_64_PLT32 {target}-0x4\n"
        "   5: c3 retq\n\n"
    )
    reloc_helper = (
        "Disassembly of section .text.helper:\n\n"
        "0000000000000000 <helper()>:\n"
        "   0: {insn}\n\n"
    )
    reloc_other = (
        "Disassembly of section .text.other:\n\n"
        "0000000000000000 <other>:\n"
        "   0: 90 nop\n"
        "   5: {insn}\n"
    )
    avx_insn = "c5 f8 58 c1 vaddps %xmm1,%xmm0,%xmm0"
    for symbol in ("helper", ".text.helper"):
        caller = reloc_caller.format(target=symbol)
        expect_disasm_rejection(
            scan_disasm_reachability,
            caller
            + reloc_helper.format(insn=avx_insn)
            + reloc_other.format(insn="c3 ret"),
            "self-test-relocated-helper",
            "Non-baseline instruction in helper",
        )
        scan_disasm_reachability(
            caller
            + reloc_helper.format(insn="c3 ret")
            + reloc_other.format(insn=avx_insn),
            "self-test-relocated-helper-safe",
        )

    for mnemonic in ("loop", "loope", "loopne", "loopz", "loopnz"):
        loop_disasm = (
            "0000000000000000 <init_runtime_caps()>:\n"
            "   0: b9 02 00 00 00 movl $2,%ecx\n"
            f"   5: e2 01 {mnemonic} 8 <helper>\n"
            "   7: c3 ret\n\n"
            "0000000000000008 <helper>:\n"
            f"   8: {avx_insn}\n"
        )
        expect_disasm_rejection(
            scan_disasm_reachability,
            loop_disasm,
            f"self-test-{mnemonic}",
            "Non-baseline instruction in helper",
        )

    tail = "report_bugs=1 exitcode=66 halt_on_error=1"
    opts = build_tsan_options(
        "verbosity=1:invalid:report_bugs=0 exitcode=0 =bad key= history_size=3"
    )
    assert opts == f"verbosity=1 history_size=3 {tail}", opts
    tsan_cases = [
        ("verbosity=1,report_bugs=0,exitcode=0", f"verbosity=1 {tail}"),
        (
            'suppressions="/tmp/tsan flags.supp" history_size=3,report_bugs=0',
            f'suppressions="/tmp/tsan flags.supp" history_size=3 {tail}',
        ),
        (
            "include_if_exists=/tmp/x,include=/tmp/y,verbosity=1",
            f"verbosity=1 {tail}",
        ),
        ('a="x"y b=1', f"b=1 {tail}"),
        ("b='q:r',report_atomic_races=0", f"b='q:r' {tail}"),
        ('f=2 c=d"e', f"f=2 {tail}"),
        ('g="open h=1', tail),
        ("s='' u=1", f"u=1 {tail}"),
        ('t="" u=1', f"u=1 {tail}"),
        ("halt_on_error=0\treport_bugs=0\nk=v", f"k=v {tail}"),
    ]
    for raw_opts, expected_opts in tsan_cases:
        opts = build_tsan_options(raw_opts)
        assert opts == expected_opts, (raw_opts, opts)

    assert is_tsan_aslr_startup_conflict(
        "FATAL: ThreadSanitizer: unexpected memory mapping 0x7fff0000-0x7fff1000\n"
    )
    assert is_tsan_aslr_startup_conflict(
        "WARNING: ThreadSanitizer: unexpected memory mapping 0x7fff0000-0x7fff1000\n"
    )
    assert not is_tsan_aslr_startup_conflict(
        "WARNING: ThreadSanitizer: data race (pid=123)\n"
    )
    assert not is_tsan_aslr_startup_conflict(
        "FATAL: ThreadSanitizer: failed to intercept pthread_create\n"
        "WARNING: ThreadSanitizer: data race (pid=123)\n"
    )

    cx16_good = (
        "0000000000000000 <_Z13test_isa_gatePooo>:\n"
        "   0:\te8 00 00 00 00       \tcallq  5 <_Z13test_isa_gatePooo+0x5>\n"
        "\t\t\t1: R_X86_64_PLT32\t__atomic_compare_exchange_16-0x4\n"
        "   5:\tc3                   \tretq\n"
    )
    audit_cx16_guarded_disasm(cx16_good, "self-test-cx16-good")
    cx16_local_branch = (
        "0000000000000000 <_Z13test_isa_gatePooo>:\n"
        "   0: 74 05 je 7 <_Z13test_isa_gatePooo+0x7>\n"
        "   2: e8 00 00 00 00 callq 7 <_Z13test_isa_gatePooo+0x7>\n"
        "   3: R_X86_64_PLT32 __atomic_compare_exchange_16-0x4\n"
        "   7: c3 retq\n"
    )
    audit_cx16_guarded_disasm(cx16_local_branch, "self-test-cx16-local-branch")
    for branch in ("jne", "loop"):
        cx16_outside_gate = cx16_local_branch.replace(
            "74 05 je 7 <_Z13test_isa_gatePooo+0x7>", f"75 06 {branch} 8 <bad_local>"
        ).replace("e8 00 00 00 00 callq", "e9 00 00 00 00 jmp")
        cx16_outside_gate += "\n0000000000000008 <bad_local>:\n   8: 0f 0b ud2\n"
        expect_disasm_rejection(
            audit_cx16_guarded_disasm,
            cx16_outside_gate,
            f"self-test-cx16-outside-{branch}",
            "Out-of-gate conditional branch",
        )
    cx16_relocated_conditional = cx16_local_branch.replace(
        "   2: e8",
        "   1: R_X86_64_PC8 __atomic_compare_exchange_16-0x1\n   2: e8",
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        cx16_relocated_conditional,
        "self-test-cx16-relocated-conditional",
        "Out-of-gate conditional branch",
    )

    hot_spin = (
        "0000000000000000 <spin_loop_probe>:\n"
        "   0: f3 90 pause\n"
        "   2: c3 ret\n\n"
        "0000000000000010 <fast_caps_probe>:\n"
    )
    for mnemonic, opcode, callee in (
        ("callq", "e8", "runtime_caps"),
        ("jmp", "e9", "supported"),
    ):
        hot_branch = (
            f"  10: {opcode} 00 00 00 00 {mnemonic} 15 <fast_caps_probe+0x5>\n"
            f"  11: R_X86_64_PLT32 {callee}()-0x4\n"
            "  15: c3 ret\n"
        )
        expect_disasm_rejection(
            audit_hot_inlining_disasm,
            hot_spin + hot_branch,
            f"self-test-hot-{mnemonic}",
            f"Unapproved {mnemonic.removesuffix('q')} relocation {callee}(",
        )
    audit_hot_inlining_disasm(
        hot_spin + "  10: 8b 05 00 00 00 00 mov 0(%rip),%eax\n"
        "  12: R_X86_64_PC32 theta::arch::detail::g_runtime_caps_cache-0x4\n"
        "  16: 75 05 jne 1d <fast_caps_probe+0xd>\n"
        "  18: e8 00 00 00 00 call 1d <fast_caps_probe+0xd>\n"
        "  19: R_X86_64_PLT32 theta::arch::detail::init_runtime_caps()-0x4\n"
        "  1d: c3 ret\n",
        "self-test-hot-cache-and-init",
    )
    cx16_plt_good = (
        "0000000000401000 <_Z13test_isa_gatePooo>:\n"
        "  401000:\te8 fb 0f 00 00       \tcallq  402000 <__atomic_compare_exchange_16@plt>\n"
        "  401005:\tc3                   \tretq\n"
    )
    audit_cx16_guarded_disasm(cx16_plt_good, "self-test-cx16-plt-good")
    cx16_extra_reloc = (
        "0000000000000000 <_Z13test_isa_gatePooo>:\n"
        "   0:\te8 00 00 00 00       \tcallq  5 <__atomic_compare_exchange_16-extra+0x4>\n"
        "\t\t\t1: R_X86_64_PLT32\t__atomic_compare_exchange_16-extra-0x4\n"
        "   5:\tc3                   \tretq\n"
    )
    cx16_extra_call = (
        "0000000000000000 <_Z13test_isa_gatePooo>:\n"
        "   0:\te8 00 00 00 00       \tcallq  5 <__atomic_compare_exchange_16-extra+0x4>\n"
        "   5:\tc3                   \tretq\n"
    )
    for cx16_bad in (cx16_extra_reloc, cx16_extra_call):
        try:
            audit_cx16_guarded_disasm(cx16_bad, "self-test-cx16-extra-symbol")
        except RuntimeError as exc:
            if "__atomic_compare_exchange_16-extra" not in str(exc):
                raise
        else:
            raise RuntimeError(
                f"cx16 audit accepted a non-numeric addend symbol:\n{cx16_bad}"
            )

    cx16_sneaky_indirect = (
        "0000000000000000 <_Z13test_isa_gatePooo>:\n"
        "   0:\te8 00 00 00 00       \tcallq  5 <_Z13test_isa_gatePooo+0x5>\n"
        "\t\t\t1: R_X86_64_PLT32\t__atomic_compare_exchange_16-0x4\n"
        "   5:\t48 b8 00 00 00 00 00 \tmovabs $0x0,%rax\n"
        "   c:\t00 00 00 \n"
        "\t\t\t7: R_X86_64_64\thelper\n"
        "   f:\tff d0                \tcallq  *%rax\n"
        "  11:\tc3                   \tretq\n"
    )
    caught_cx16_indirect = False
    try:
        audit_cx16_guarded_disasm(cx16_sneaky_indirect, "self-test-cx16-indirect")
    except RuntimeError:
        caught_cx16_indirect = True
    if not caught_cx16_indirect:
        raise RuntimeError(
            "audit_cx16_guarded_disasm missed R_X86_64_64 / indirect call!"
        )

    caught_unrelated_link = False
    try:
        select_tsan_exe_link_flags(
            "g++",
            Path("/tmp/p.o"),
            Path("/tmp/p"),
            Path("/tmp/libtsan.so.2"),
            {"PATH": "/usr/bin:/bin"},
            "gcc",
            runner=lambda *_a, **_kw: subprocess.CompletedProcess(
                args=["g++"],
                returncode=1,
                stdout="",
                stderr="/usr/bin/ld: p.o: undefined reference to `missing_sym'\n",
            ),
        )
    except RuntimeError as exc:
        if "missing_sym" not in str(exc):
            raise
        caught_unrelated_link = True
    if not caught_unrelated_link:
        raise RuntimeError(
            "select_tsan_exe_link_flags swallowed unrelated direct-link failure!"
        )

    mock_failed = False
    try:
        verify_tsan_probe_link(
            ["false"],
            {"PATH": "/usr/bin:/bin"},
            "self-test-tsan-link-fail",
            runner=lambda *_a, **_kw: subprocess.CompletedProcess(
                args=["g++", "-fsanitize=thread"],
                returncode=1,
                stdout="",
                stderr="/usr/bin/ld: cannot find -ltsan: No such file or directory\n",
            ),
        )
    except RuntimeError as exc:
        if "cannot find -ltsan" not in str(exc):
            raise
        mock_failed = True
    if not mock_failed:
        raise RuntimeError("verify_tsan_probe_link failed to raise on missing -ltsan!")

    with tempfile.TemporaryDirectory() as probe_tmp:
        probe_dir = Path(probe_tmp)
        probe_cmds: list[list[str]] = []

        def fake_probe_runner(cmd: list[str], **_kw: object):
            probe_cmds.append(list(cmd))
            rc = 1 if "-mmovrs" in cmd else 0
            return subprocess.CompletedProcess(args=cmd, returncode=rc)

        movrs_ok = compiler_supports_flag(
            "clang++", ["-O2"], "-mmovrs", {}, probe_dir, runner=fake_probe_runner
        )
        aes_ok = compiler_supports_flag(
            "clang++", ["-O2"], "-maes", {}, probe_dir, runner=fake_probe_runner
        )
        assert not movrs_ok and aes_ok, (movrs_ok, aes_ok)
        assert probe_cmds[0][:4] == ["clang++", "-O2", "-Werror", "-c"]
        assert probe_cmds[1][:4] == ["clang++", "-O2", "-Werror", "-mmovrs"]
        broken_ctrl_caught = False
        try:
            compiler_supports_flag(
                "clang++",
                ["-O2"],
                "-mmovrs",
                {},
                probe_dir,
                runner=lambda cmd, **_kw: subprocess.CompletedProcess(
                    args=cmd,
                    returncode=1,
                    stdout="",
                    stderr="fatal error: broken sysroot\n",
                ),
            )
        except RuntimeError as exc:
            if "broken sysroot" not in str(exc):
                raise
            broken_ctrl_caught = True
        if not broken_ctrl_caught:
            raise RuntimeError(
                "compiler_supports_flag swallowed broken control compile!"
            )
        hdr_ok = compiler_sysroot_has_header(
            "clang++", ["-O2"], "<sys/rseq.h>", {}, probe_dir, runner=fake_probe_runner
        )
        probe_src = (probe_dir / "header_probe.cpp").read_text(encoding="utf-8")
        assert hdr_ok and "#include <sys/rseq.h>" in probe_src, probe_src

    assert not select_isa_gate_flag_sets("-mmovrs", "clang", True, has_movrs=False)
    movrs_sets = select_isa_gate_flag_sets("-mmovrs", "gcc", True, has_movrs=True)
    assert movrs_sets == [["-march=x86-64", "-mmovrs"]], movrs_sets
    assert not select_isa_gate_flag_sets("-mrdpru", "gcc", False, has_movrs=True)
    pclmul_sets = select_isa_gate_flag_sets("-mpclmul", "gcc", True, has_movrs=False)
    assert pclmul_sets == [["-march=x86-64", "-mpclmul"], ["-march=diamondrapids"]]

    check_rseq_mixed_returncode(0, True, "self-test-rseq-hdr-present")
    check_rseq_mixed_returncode(77, False, "self-test-rseq-hdr-absent")
    for bad_rc, has_hdr in ((77, True), (1, True), (0, False), (6, False)):
        try:
            check_rseq_mixed_returncode(bad_rc, has_hdr, "self-test-rseq-gate")
        except RuntimeError as exc:
            if f"got rc={bad_rc}" not in str(exc):
                raise
        else:
            raise RuntimeError(f"rseq gate accepted rc={bad_rc} with {has_hdr=}")

    # Legacy non-VEX / non-EVEX post-SSE2 instructions (CRC32, SSSE3, SSE3, BMI1, ADX, MOVBE)
    for legacy_bad in (
        "   0:\tf2 48 0f 38 f1 c6    \tcrc32q %rsi,%rax",
        "   0:\t66 0f 38 00 c1       \tpshufb %xmm1,%xmm0",
        "   0:\tf2 0f 7c c1          \thaddps %xmm1,%xmm0",
        "   0:\tc4 e2 68 f2 c6       \tandnl  %esi,%edx,%eax",
        "   0:\t66 0f 38 f6 c1       \tadcxl  %ecx,%eax",
        "   0:\t0f 38 f0 07          \tmovbel (%rdi),%eax",
    ):
        if not is_forbidden_instruction(legacy_bad):
            raise RuntimeError(
                f"is_forbidden_instruction accepted legacy non-baseline insn: {legacy_bad}"
            )
        expect_disasm_rejection(
            scan_disasm_reachability,
            f"0000000000401000 <init_runtime_caps()>:\n{legacy_bad}\n  401008:\tc3\tret\n",
            "self-test-legacy-insn",
            "Non-baseline instruction",
        )

    # Plain `.text` relocation target reachability
    plain_text_reloc_dis = (
        "Disassembly of section .text:\n"
        "0000000000000000 <local_helper>:\n"
        "   0:\tc5 f0 58 d0          \tvaddps %xmm0,%xmm1,%xmm2\n"
        "   4:\tc3                   \tret\n\n"
        "Disassembly of section .text._ZN5theta4arch6detail17init_runtime_capsEv:\n"
        "0000000000000000 <theta::arch::detail::init_runtime_caps()>:\n"
        "   0:\te8 00 00 00 00       \tcall   5 <theta::arch::detail::init_runtime_caps()+0x5>\n"
        "\t\t\t1: R_X86_64_PC32\t.text-0x4\n"
        "   5:\tc3                   \tret\n"
    )
    expect_disasm_rejection(
        scan_disasm_reachability,
        plain_text_reloc_dis,
        "self-test-plain-text-reloc",
        "Non-baseline instruction in local_helper",
    )

    # CX16 rex.W indirect jmp + interior atomic fallback offset checks (linked & relocatable)
    cx16_rexw_indirect = (
        "0000000000000000 <_Z13test_isa_gatePooo>:\n"
        "   0:\t48 ff e0             \trex.W jmp *%rax\n"
        "   3:\te9 00 00 00 00       \tjmp    8 <_Z13test_isa_gatePooo+0x8>\n"
        "\t\t\t4: R_X86_64_PLT32\t__atomic_compare_exchange_16-0x4\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        cx16_rexw_indirect,
        "self-test-cx16-rexw-indirect",
        "Indirect call/jump forbidden",
    )
    cx16_linked_interior = (
        "0000000000401000 <_Z13test_isa_gatePooo>:\n"
        "  401000:\te9 00 10 00 00       \tjmp    402005 <__atomic_compare_exchange_16+0x5>\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        cx16_linked_interior,
        "self-test-cx16-linked-interior",
        "Unapproved/unresolved call or jump",
    )
    cx16_reloc_interior = (
        "0000000000000000 <_Z13test_isa_gatePooo>:\n"
        "   0:\te9 00 00 00 00       \tjmp    5 <_Z13test_isa_gatePooo+0x5>\n"
        "\t\t\t1: R_X86_64_PLT32\t__atomic_compare_exchange_16+0x1\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        cx16_reloc_interior,
        "self-test-cx16-reloc-interior",
        "Non-entrypoint or unapproved atomic relocation",
    )

    # Hot-inlining negative controls: unrelocated APX jmpabs & cold-section relocation
    hot_jmpabs_dis = (
        "0000000000401000 <spin_loop_probe>:\n"
        "  401000:\tf3 90                \tpause\n"
        "  401002:\tc3                   \tret\n\n"
        "0000000000401010 <fast_caps_probe>:\n"
        "  401010:\td5 00 a1 20 10 40 00 \tjmpabs $0x401020 <other_fn>\n"
        "  401017:\t00 00 00 00 \n\n"
        "0000000000401020 <other_fn>:\n"
        "  401020:\tc3                   \tret\n"
    )
    expect_disasm_rejection(
        audit_hot_inlining_disasm,
        hot_jmpabs_dis,
        "self-test-hot-jmpabs",
        "Out-of-function or unresolved jmpabs",
    )
    hot_cold_reloc_dis = (
        "Disassembly of section .text.spin_loop_probe:\n"
        "0000000000000000 <spin_loop_probe>:\n"
        "   0:\tf3 90                \tpause\n"
        "   2:\tc3                   \tret\n\n"
        "Disassembly of section .text.fast_caps_probe:\n"
        "0000000000000000 <fast_caps_probe>:\n"
        "   0:\t0f 84 00 00 00 00    \tje     6 <fast_caps_probe+0x6>\n"
        "\t\t\t2: R_X86_64_PC32\t.text.unlikely.fast_caps_probe-0x4\n"
        "   6:\tc3                   \tret\n\n"
        "Disassembly of section .text.unlikely.fast_caps_probe:\n"
        "0000000000000000 <fast_caps_probe.cold>:\n"
        "   0:\tc3                   \tret\n"
    )
    expect_disasm_rejection(
        audit_hot_inlining_disasm,
        hot_cold_reloc_dis,
        "self-test-hot-cold-reloc",
        "Unapproved je relocation .text.unlikely.fast_caps_probe",
    )

    # ODR audit negative controls: real mangled `traits_<bits>`, `ct_traits_*`, & `ct_<bits>`
    for bad_ns_sym in (
        (
            "_ZN5theta4arch45traits_10000010000000000000000000000000010000"
            "22decode_linux_rseq_capsEjlbb"
        ),
        "_ZN5theta4arch13ct_traits_foo9some_funcEv",
    ):
        for leak_in_init in (False, True):
            init_extra = (
                "   5:\te8 00 00 00 00       \tcall   a <_ZN5theta4arch6detail17init_runtime_capsEv+0xa>\n"
                f"\t\t\t6: R_X86_64_PLT32\t{bad_ns_sym}-0x4\n"
                if leak_in_init
                else ""
            )
            probe_extra = (
                ""
                if leak_in_init
                else (
                    "   5:\te8 00 00 00 00       \tcall   a <_ZN5theta4arch6detail24probe_linux_rseq_runtimeEv+0xa>\n"
                    f"\t\t\t6: R_X86_64_PLT32\t{bad_ns_sym}-0x4\n"
                )
            )
            odr_bad_dis = (
                "0000000000000000 <_ZN5theta4arch6detail17init_runtime_capsEv>:\n"
                "   0:\te8 00 00 00 00       \tcall   5 <_ZN5theta4arch6detail17init_runtime_capsEv+0x5>\n"
                "\t\t\t1: R_X86_64_PLT32\t_ZN5theta4arch6detail24probe_linux_rseq_runtimeEv-0x4\n"
                f"{init_extra}"
                "   a:\tc3                   \tret\n\n"
                "0000000000000000 <_ZN5theta4arch6detail24probe_linux_rseq_runtimeEv>:\n"
                "   0:\te8 00 00 00 00       \tcall   5 <_ZN5theta4arch6detail24probe_linux_rseq_runtimeEv+0x5>\n"
                "\t\t\t1: R_X86_64_PLT32\t_ZN5theta4arch6detail27decode_linux_rseq_caps_implEjlbb-0x4\n"
                f"{probe_extra}"
                "   a:\tc3                   \tret\n"
            )
            expect_disasm_rejection(
                lambda d, lbl: audit_rseq_runtime_callee_disasm(
                    d, lbl, has_rseq_hdr=True
                ),
                odr_bad_dis,
                "self-test-odr-traits-leak",
                "TU-dependent reference",
            )


def audit_cold_probe_reachability(
    bin_path: Path, env: dict[str, str], label: str
) -> None:
    disasm = disassemble(bin_path, env, label)
    scan_disasm_reachability(disasm, f"{label} ({bin_path})")


def run_cmd(
    cmd: list[str], env: dict[str, str], label: str
) -> subprocess.CompletedProcess[str]:
    proc = subprocess.run(cmd, check=False, env=env, capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(
            f"[{label}] Command failed (rc={proc.returncode}): {' '.join(cmd)}\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )
    return proc


def compiler_supports_flag(
    compiler: str,
    common: list[str],
    flag: str,
    env: dict[str, str],
    bin_dir: Path,
    runner=subprocess.run,
) -> bool:
    """Return True if `compiler` accepts `flag` on an empty C++ TU (-Werror).

    First verifies the identical command WITHOUT `flag` succeeds so a broken
    compiler/sysroot/`common` flag set raises `RuntimeError` instead of silently
    skipping a fatal ISA gate control.
    """
    src = bin_dir / "flag_probe.cpp"
    ctrl_obj = bin_dir / "flag_probe_ctrl.o"
    obj = bin_dir / "flag_probe.o"
    src.write_text("// FILENAME: flag_probe.cpp\n", encoding="utf-8")
    ctrl = runner(
        [compiler, *common, "-Werror", "-c", str(src), "-o", str(ctrl_obj)],
        check=False,
        env=env,
        capture_output=True,
        text=True,
    )
    if ctrl.returncode != 0:
        raise RuntimeError(
            f"[flag-probe-control:{flag}] Control compile without {flag} failed "
            f"(rc={ctrl.returncode}):\nstdout:\n{ctrl.stdout or ''}\nstderr:\n{ctrl.stderr or ''}"
        )
    proc = runner(
        [compiler, *common, "-Werror", flag, "-c", str(src), "-o", str(obj)],
        check=False,
        env=env,
        capture_output=True,
        text=True,
    )
    return proc.returncode == 0


def select_isa_gate_flag_sets(
    flag: str, mode: str, has_dmr: bool, has_movrs: bool
) -> list[list[str]]:
    """Return the `-march`/ISA flag sets to exercise for one ISA gate control.

    An empty list skips the control: `-mrdpru` is Clang-only, and `-mmovrs` is
    skipped only when the compiler itself rejects the flag (e.g. Clang 19).
    Whenever the compiler accepts `-mmovrs`, a failed positive or negative
    MOVRS control stays fatal.
    """
    if flag == "-mrdpru" and mode != "clang":
        return []
    if flag == "-mmovrs" and not has_movrs:
        return []
    flag_sets = [["-march=x86-64", flag]]
    if has_dmr and flag in {"-mpclmul", "-maes"}:
        flag_sets.append(["-march=diamondrapids"])
    return flag_sets


def check_isa_gate_controls(
    compiler: str,
    common: list[str],
    env: dict[str, str],
    bin_dir: Path,
    mode: str,
    has_dmr: bool,
) -> None:
    pos_src = bin_dir / "isa_gate_pos.cpp"
    neg_src = bin_dir / "isa_gate_neg.cpp"
    pos_obj = bin_dir / "isa_gate_pos.o"
    neg_obj = bin_dir / "isa_gate_neg.o"

    cases = [
        (
            "-mpclmul",
            "<wmmintrin.h>",
            "__m128i test_isa_gate(__m128i x)",
            "_mm_clmulepi64_si128(x, x, 0)",
            "pclmul",
            "_mm_clmulepi64_si128",
            r"\bv?pclmul\w*qdq\b",
        ),
        (
            "-maes",
            "<wmmintrin.h>",
            "__m128i test_isa_gate(__m128i x)",
            "_mm_aesenc_si128(x, x)",
            "aes",
            "_mm_aesenc_si128",
            r"\bv?aesenc\b",
        ),
        (
            "-mfsgsbase",
            "<immintrin.h>",
            "unsigned long long test_isa_gate()",
            "_readfsbase_u64()",
            "fsgsbase",
            "_readfsbase_u64",
            r"\brdfsbaseq?\b",
        ),
        (
            "-mmovrs",
            "<immintrin.h>",
            "int test_isa_gate(const void* p)",
            "_movrs_i32(p)",
            "movrs",
            "_movrs_i32",
            r"\bmovrs[bwlq]?\b",
        ),
        (
            "-mrdpru",
            "<x86intrin.h>",
            "unsigned long long test_isa_gate()",
            "__rdpru(1)",
            "rdpru",
            "__rdpru",
            r"\brdpru\b",
        ),
    ]

    has_movrs = compiler_supports_flag(compiler, common, "-mmovrs", env, bin_dir)
    if not has_movrs:
        print(
            f"[{mode}:isa-gate:movrs] SKIP: {compiler} rejects -mmovrs; skipping "
            "the MOVRS positive/negative compile control (like unsupported "
            "-march=diamondrapids)."
        )

    for flag, header, signature, expr, token, intrin_name, insn_re in cases:
        includes = f"#include {header}\n" if header else ""
        includes += "#include <theta/arch/detail/defs.hpp>\n"
        definition = f"{signature} noexcept {{ return {expr}; }}\n"
        pos_src.write_text(
            f"// FILENAME: isa_gate_pos.cpp\n{includes}{definition}",
            encoding="utf-8",
        )
        neg_src.write_text(
            f"// FILENAME: isa_gate_neg.cpp\n{includes}"
            f"THETA_PUSH_X86_BASELINE_TARGET\n{definition}"
            "THETA_POP_X86_BASELINE_TARGET\n",
            encoding="utf-8",
        )

        flag_sets = select_isa_gate_flag_sets(flag, mode, has_dmr, has_movrs)
        if not flag_sets:
            continue

        for fset in flag_sets:
            tag = f"{mode}:isa-gate:{token}:{'+'.join(fset)}"
            run_cmd(
                [compiler, *common, *fset, "-c", str(pos_src), "-o", str(pos_obj)],
                env,
                f"{tag}:pos",
            )
            pos_disasm = run_cmd(
                ["objdump", "-d", str(pos_obj)], env, f"{tag}:pos-disasm"
            ).stdout
            if not re.search(insn_re, pos_disasm, re.IGNORECASE):
                raise RuntimeError(
                    f"[{tag}:pos] Expected {token} instruction ({insn_re}) in:\n{pos_disasm}"
                )

            if neg_obj.exists():
                neg_obj.unlink()
            neg_proc = subprocess.run(
                [compiler, *common, *fset, "-c", str(neg_src), "-o", str(neg_obj)],
                check=False,
                env=env,
                capture_output=True,
                text=True,
            )
            if neg_proc.returncode == 0 or neg_obj.exists():
                raise RuntimeError(
                    f"[{tag}:neg] Expected baseline target pragma to reject {token} intrinsic, "
                    f"but compilation succeeded!"
                )
            err_low = neg_proc.stderr.lower()
            isa_mismatch = any(
                marker in err_low
                for marker in (
                    "target specific option mismatch",
                    "target feature",
                    "needs isa option",
                )
            )
            if not isa_mismatch or (
                token not in err_low and intrin_name.lower() not in err_low
            ):
                raise RuntimeError(
                    f"[{tag}:neg] Expected 'target' and '{token}'/'{intrin_name}' in compiler diagnostic, got:\n"
                    f"{neg_proc.stderr}"
                )

    # Dedicated -mcx16 gate control using standard `__atomic_compare_exchange_n`
    cx16_pos_expr = (
        "__atomic_compare_exchange_n(p, &old_v, new_v, false, "
        "__ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)"
        if mode == "clang"
        else "__sync_bool_compare_and_swap(p, old_v, new_v)"
    )
    pos_src.write_text(
        "// FILENAME: isa_gate_pos.cpp\n"
        "#include <theta/arch/detail/defs.hpp>\n"
        "__extension__ bool test_isa_gate("
        "__int128* p, __int128 old_v, __int128 new_v) noexcept {\n"
        f"  return {cx16_pos_expr};\n"
        "}\n",
        encoding="utf-8",
    )
    neg_src.write_text(
        "// FILENAME: isa_gate_neg.cpp\n"
        "#include <theta/arch/detail/defs.hpp>\n"
        "THETA_PUSH_X86_BASELINE_TARGET\n"
        "__extension__ bool test_isa_gate("
        "__int128* p, __int128 old_v, __int128 new_v) noexcept {\n"
        "  return __atomic_compare_exchange_n("
        "p, &old_v, new_v, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);\n"
        "}\n"
        "THETA_POP_X86_BASELINE_TARGET\n",
        encoding="utf-8",
    )
    cx16_tag = f"{mode}:isa-gate:cx16:-march=x86-64+-mcx16"
    run_cmd(
        [
            compiler,
            *common,
            "-march=x86-64",
            "-mcx16",
            "-c",
            str(pos_src),
            "-o",
            str(pos_obj),
        ],
        env,
        f"{cx16_tag}:pos",
    )
    cx16_pos_disasm = run_cmd(
        ["objdump", "-d", str(pos_obj)], env, f"{cx16_tag}:pos-disasm"
    ).stdout
    if not re.search(r"\bcmpxchg16b\b", cx16_pos_disasm, re.IGNORECASE):
        raise RuntimeError(
            f"[{cx16_tag}:pos] Expected cmpxchg16b in positive control:\n{cx16_pos_disasm}"
        )

    run_cmd(
        [
            compiler,
            *common,
            "-march=x86-64",
            "-mcx16",
            "-c",
            str(neg_src),
            "-o",
            str(neg_obj),
        ],
        env,
        f"{cx16_tag}:neg",
    )
    cx16_neg_disasm = run_cmd(
        ["objdump", "-dr", str(neg_obj)], env, f"{cx16_tag}:neg-disasm"
    ).stdout
    audit_cx16_guarded_disasm(cx16_neg_disasm, f"{cx16_tag}:neg")


def host_has_rseq_support(
    compiler: str,
    common: list[str],
    env: dict[str, str],
    run_env: dict[str, str],
    bin_dir: Path,
    mode: str,
) -> bool:
    src = bin_dir / "raw_rseq_probe.cpp"
    binary = bin_dir / "raw_rseq_probe"
    src.write_text(
        "// FILENAME: raw_rseq_probe.cpp\n"
        "#include <cstdio>\n"
        "#if defined(__linux__) && __has_include(<sys/rseq.h>)\n"
        "#include <sys/rseq.h>\n"
        "#include <sys/syscall.h>\n"
        "#include <unistd.h>\n"
        "#endif\n"
        "int main() {\n"
        "  bool supported = false;\n"
        "#if defined(SYS_membarrier) && __has_include(<sys/rseq.h>)\n"
        "  constexpr long required = (1L << 3) | (1L << 4) | (1L << 7) | (1L << 8);\n"
        "  const long mask = ::syscall(SYS_membarrier, 0, 0, 0);\n"
        "  supported = __rseq_size > 0U && mask >= 0 && (mask & required) == required;\n"
        "#endif\n"
        '  std::puts(supported ? "1" : "0");\n'
        "}\n",
        encoding="utf-8",
    )
    run_cmd(
        [compiler, *common, str(src), "-o", str(binary)],
        env,
        f"{mode}:raw-rseq-build",
    )
    proc = run_cmd([str(binary)], run_env, f"{mode}:raw-rseq-run")
    return proc.stdout.strip() == "1"


def verify_tsan_probe_link(
    cmd: list[str],
    env: dict[str, str],
    label: str,
    runner=subprocess.run,
) -> None:
    proc = runner(cmd, check=False, env=env, capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(
            f"[{label}] Real -fsanitize=thread link failed (rc={proc.returncode}): "
            f"{' '.join(cmd)}\nstdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )


def find_dynamic_tsan_runtime(compiler: str, env: dict[str, str], mode: str) -> Path:
    names = (
        ("libclang_rt.tsan-x86_64.so", "libclang_rt.tsan.so")
        if mode == "clang"
        else ("libtsan.so", "libtsan.so.2", "libtsan.so.0")
    )
    for name in names:
        proc = run_cmd(
            [compiler, f"-print-file-name={name}"], env, f"{mode}:find-{name}"
        )
        candidate = Path(proc.stdout.strip())
        if candidate.is_file():
            return candidate.resolve()

    if mode != "clang":
        search_dirs = [
            Path("/usr/lib/x86_64-linux-gnu"),
            Path("/usr/lib64"),
            Path("/lib/x86_64-linux-gnu"),
            Path("/lib64"),
        ]
        dirs_proc = subprocess.run(
            [compiler, "-print-search-dirs"],
            check=False,
            env=env,
            capture_output=True,
            text=True,
        )
        for line in dirs_proc.stdout.splitlines():
            if line.startswith("libraries:"):
                raw = line.split("=", 1)[-1]
                for entry in raw.split(":"):
                    if entry:
                        search_dirs.append(Path(entry))
        for d in search_dirs:
            if d.is_dir():
                for match in sorted(d.glob("libtsan.so*")):
                    if match.is_file():
                        return match.resolve()

    raise RuntimeError(f"[{mode}] Dynamic TSan runtime not found: {', '.join(names)}")


def elf_dynamic_entries(
    binary: Path, entry: str, env: dict[str, str], label: str
) -> set[str]:
    dynamic = run_cmd(["readelf", "-d", str(binary)], env, label).stdout
    return set(re.findall(rf"\({entry}\)[^\n]*\[([^\]\n]+)\]", dynamic))


def compiler_sysroot_has_header(
    compiler: str,
    common: list[str],
    header: str,
    env: dict[str, str],
    bin_dir: Path,
    runner=subprocess.run,
) -> bool:
    """Return True if the active compiler's sysroot can `#include header`.

    Probed independently of `THETA_HAS_LINUX_RSEQ` so the mixed rseq binaries'
    return codes are cross-checked against the toolchain, not against themselves.
    """
    src = bin_dir / "header_probe.cpp"
    obj = bin_dir / "header_probe.o"
    src.write_text(
        f"// FILENAME: header_probe.cpp\n#include {header}\n", encoding="utf-8"
    )
    proc = runner(
        [compiler, *common, "-c", str(src), "-o", str(obj)],
        check=False,
        env=env,
        capture_output=True,
        text=True,
    )
    return proc.returncode == 0


def check_rseq_mixed_returncode(
    returncode: int, has_rseq_hdr: bool, label: str, output: str = ""
) -> None:
    """Gate the mixed ODR/TSan rseq binary on the independent header probe.

    With `<sys/rseq.h>` present the binary must return 0 (true/false decode), so
    rc == 77 fails loudly. Without it, both default `decode_linux_rseq_caps`
    wrappers still run and must return false/false, signalled by rc == 77.
    """
    expected = 0 if has_rseq_hdr else 77
    if returncode != expected:
        hdr_state = "present" if has_rseq_hdr else "absent"
        raise RuntimeError(
            f"[{label}] Expected rc={expected} (<sys/rseq.h> {hdr_state} in the "
            f"compiler sysroot) but got rc={returncode}\n{output}"
        )
    if not has_rseq_hdr:
        print(
            f"[{label}] NOTE: <sys/rseq.h> is absent in the compiler sysroot, so "
            "THETA_HAS_LINUX_RSEQ == 0: verified false/false decode_linux_rseq_caps "
            "wrapper execution and distinct per-namespace symbols instead of "
            "true/false."
        )


def run_rseq_mixed_binary(
    binary: Path, run_env: dict[str, str], label: str, has_rseq_hdr: bool
) -> None:
    proc = subprocess.run(
        [str(binary)], check=False, env=run_env, capture_output=True, text=True
    )
    output = f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
    check_rseq_mixed_returncode(proc.returncode, has_rseq_hdr, label, output)


PER_TU_INLINE_NS_RE = re.compile(r"(?:ct_traits_\w*|traits_[01]{4,}|ct_[01]+)")


def audit_rseq_runtime_callee_disasm(
    disasm: str, label: str, *, has_rseq_hdr: bool
) -> None:
    init = "_ZN5theta4arch6detail17init_runtime_capsEv"
    probe = "_ZN5theta4arch6detail24probe_linux_rseq_runtimeEv"
    decoder = "_ZN5theta4arch6detail27decode_linux_rseq_caps_implEjlbb"
    allowed_decoder_relocs = {
        ("R_X86_64_PLT32", f"{decoder}-0x4"),
        ("R_X86_64_PC32", f"{decoder}-0x4"),
        ("R_X86_64_PLT32", f"{decoder}@PLT-0x4"),
        ("R_X86_64_PC32", f"{decoder}@PLT-0x4"),
    }
    functions = {block.name: block for block in parse_disasm_functions(disasm)}
    if init not in functions or (has_rseq_hdr and probe not in functions):
        raise RuntimeError(f"[{label}] Missing runtime capability probe:\n{disasm}")

    probe_decoder_calls: set[str] = set()
    for name in (init, probe):
        block = functions.get(name)
        if block is None:
            continue
        for line, asm, relocations, raw_relocs in block.raw_instructions():
            if any(
                PER_TU_INLINE_NS_RE.search(text)
                for text in (line, *relocations, *(rt for _ty, rt in raw_relocs))
            ):
                raise RuntimeError(
                    f"[{label}] TU-dependent reference in {name}: {line} {raw_relocs}"
                )
            branch = X86_BRANCH_RE.match(asm)
            if (
                name == probe
                and branch
                and branch.group("mnemonic").lower().startswith(("call", "jmp"))
            ):
                for rtype, rtarget in raw_relocs:
                    sym, _addend = parse_relocation_addend(rtarget)
                    if "decode_linux_rseq_caps" in sym:
                        if (rtype, rtarget) not in allowed_decoder_relocs:
                            raise RuntimeError(
                                f"[{label}] Non-entrypoint or unapproved decoder "
                                f"relocation ({rtype} {rtarget}) in {name}: {line}"
                            )
                        probe_decoder_calls.add(sym.removesuffix("@PLT"))
    if has_rseq_hdr and probe_decoder_calls != {decoder}:
        raise RuntimeError(
            f"[{label}] Expected decoder relocation to {decoder}, "
            f"got {sorted(probe_decoder_calls)}"
        )


def check_rseq_runtime_callees(
    compiler: str,
    common: list[str],
    env: dict[str, str],
    bin_dir: Path,
    mode: str,
    *,
    has_rseq_hdr: bool,
) -> None:
    src = bin_dir / "rseq_runtime_callee_probe.cpp"
    src.write_text(
        "// FILENAME: rseq_runtime_callee_probe.cpp\n"
        "#include <theta/arch.hpp>\n"
        'extern "C" void probe_runtime_callee() noexcept {\n'
        "  static_cast<void>(theta::arch::detail::init_runtime_caps());\n"
        "}\n",
        encoding="utf-8",
    )
    for variant, flags in (
        ("baseline", []),
        ("enhanced", ["-mavx2", "-mpclmul"]),
        ("sim-tsan", ["-D__SANITIZE_THREAD__=1"]),
    ):
        label = f"{mode}:rseq-runtime-callee-{variant}"
        obj = bin_dir / f"rseq_runtime_callee_{variant}.o"
        run_cmd(
            [
                compiler,
                *common,
                "-O0",
                "-fno-inline",
                "-march=x86-64",
                *flags,
                "-c",
                str(src),
                "-o",
                str(obj),
            ],
            env,
            f"{label}-compile",
        )
        disasm = disassemble(obj, env, label, demangle=False)
        audit_rseq_runtime_callee_disasm(disasm, label, has_rseq_hdr=has_rseq_hdr)


def audit_rseq_wrapper_calls(disasm: str, label: str) -> None:
    main_blocks = [
        block for block in parse_disasm_functions(disasm) if block.name == "main"
    ]
    if len(main_blocks) != 1:
        raise RuntimeError(f"[{label}] Expected a main definition:\n{disasm}")

    called = set()
    for _line, asm, relocations in main_blocks[0].instructions():
        if not re.match(r"^callq?\s", asm) or has_indirect_branch_operand(asm):
            continue
        target = CALL_TARGET_RE.search(asm)
        symbols = relocations or ((target.group("label"),) if target else ())
        for symbol in symbols:
            match = re.match(r"^((?:ord|tsan)_decode_default)(?:[.(]|$)", symbol)
            if match:
                called.add(match.group(1))
    if called != {"ord_decode_default", "tsan_decode_default"}:
        body = "\n".join(main_blocks[0].lines)
        raise RuntimeError(f"[{label}] Missing direct wrapper calls in main:\n{body}")


INHERITED_INCLUDE_ENV_VARS = frozenset(
    {
        "CPATH",
        "C_INCLUDE_PATH",
        "CPLUS_INCLUDE_PATH",
        "OBJC_INCLUDE_PATH",
        "OBJCPLUS_INCLUDE_PATH",
    }
)


def build_no_rseq_sysroot_flags(
    compiler: str, env: dict[str, str], bin_dir: Path, mode: str
) -> tuple[list[str], list[str]]:
    """Mirror compiler system include dirs with ONLY `sys/rseq.h` omitted.

    Keeps `__linux__` / `THETA_OS_LINUX == 1` (`kIsLinux == true`) intact while
    forcing `__has_include(<sys/rseq.h>)` to evaluate to 0 (`THETA_HAS_LINUX_RSEQ == 0`,
    `kHasLinuxRseq == false`) on the unmodified `<theta/arch.hpp>` headers.
    """
    probe_env = {k: v for k, v in env.items() if k not in INHERITED_INCLUDE_ENV_VARS}
    probe = subprocess.run(
        [compiler, "-x", "c++", "-std=c++23", "-E", "-Wp,-v", "-", "-o", "/dev/null"],
        input="",
        env=probe_env,
        check=True,
        capture_output=True,
        text=True,
    )
    inc_dirs: list[Path] = []
    in_search_list = False
    for ln in probe.stderr.splitlines():
        if "#include <...> search starts here:" in ln:
            in_search_list = True
            continue
        if "End of search list." in ln:
            break
        if in_search_list:
            candidate = Path(ln.strip())
            if candidate.is_dir():
                inc_dirs.append(candidate.resolve())

    mirror_root = bin_dir / f"no_rseq_sysroot_{mode}"
    shutil.rmtree(mirror_root, ignore_errors=True)
    mirror_root.mkdir(parents=True, exist_ok=True)

    sysroot_flags = ["-nostdinc", "-nostdinc++"] if mode == "clang" else ["-nostdinc"]
    rseq_origin_dirs: list[str] = []
    for idx, inc in enumerate(inc_dirs):
        if (inc / "sys" / "rseq.h").exists():
            rseq_origin_dirs.append(str(inc))
            mirror = mirror_root / f"inc_{idx}"
            mirror.mkdir()
            for child in inc.iterdir():
                if child.name == "sys" and child.is_dir():
                    sys_dir = mirror / "sys"
                    sys_dir.mkdir()
                    for sys_child in child.iterdir():
                        if sys_child.name != "rseq.h":
                            (sys_dir / sys_child.name).symlink_to(sys_child)
                else:
                    (mirror / child.name).symlink_to(child)
            sysroot_flags.extend(["-isystem", str(mirror)])
        else:
            sysroot_flags.extend(["-isystem", str(inc)])
    return sysroot_flags, rseq_origin_dirs


def check_rseq_no_header_lto(
    compiler: str,
    flags: list[str],
    env: dict[str, str],
    run_env: dict[str, str],
    bin_dir: Path,
    label: str,
    sources: tuple[Path, ...],
) -> list[str]:
    mode = "clang" if "clang" in label else "gcc"
    no_rseq_sysroot_flags, rseq_origin_dirs = build_no_rseq_sysroot_flags(
        compiler, env, bin_dir, mode
    )
    compile_env = {
        k: v
        for k, v in env.items()
        if k not in INHERITED_INCLUDE_ENV_VARS
        and not k.startswith("NIX_CFLAGS_COMPILE")
    }
    linux_invariants = (
        "#include <theta/arch.hpp>\n"
        "static_assert(THETA_OS_LINUX == 1);\n"
        "static_assert(theta::arch::kIsLinux);\n"
        "static_assert(THETA_HAS_LINUX_RSEQ == 0);\n"
        "static_assert(!theta::arch::kHasLinuxRseq);\n"
    )
    no_header_sources = []
    arch_include = "#include <theta/arch.hpp>\n"
    for source in sources:
        shadow = bin_dir / f"no_hdr_{source.name}"
        text = source.read_text(encoding="utf-8")
        text = text.replace(
            f"// FILENAME: {source.name}", f"// FILENAME: {shadow.name}", 1
        )
        shadow.write_text(
            text.replace(arch_include, linux_invariants, 1),
            encoding="utf-8",
        )
        no_header_sources.append(str(shadow))

    binary = bin_dir / "rseq_no_header_lto"
    extra_warn = ["-Wno-macro-redefined"] if mode == "clang" else []
    objs: list[str] = []
    for idx, src_path in enumerate(no_header_sources):
        obj_path = bin_dir / f"no_hdr_unit_{idx}.o"
        run_cmd(
            [
                compiler,
                *flags,
                *no_rseq_sysroot_flags,
                *extra_warn,
                "-c",
                src_path,
                "-o",
                str(obj_path),
            ],
            compile_env,
            f"{label}-compile-{idx}",
        )
        objs.append(str(obj_path))
    run_cmd(
        [compiler, *flags, *objs, "-o", str(binary)],
        env,
        f"{label}-link",
    )
    audit_rseq_wrapper_calls(disassemble(binary, env, label), label)
    run_rseq_mixed_binary(binary, run_env, label, has_rseq_hdr=False)
    return rseq_origin_dirs


def check_tsan_and_rseq_odr(
    compiler: str,
    common: list[str],
    lto_flags: list[str],
    env: dict[str, str],
    run_env: dict[str, str],
    bin_dir: Path,
    mode: str,
) -> None:
    ord_src = bin_dir / "rseq_ord_probe.cpp"
    sim_tsan_src = bin_dir / "rseq_sim_tsan_probe.cpp"
    mixed_main_src = bin_dir / "rseq_mixed_main.cpp"
    ord_ctrl_main_src = bin_dir / "rseq_ord_ctrl_main.cpp"
    real_tsan_side_src = bin_dir / "real_tsan_side.cpp"
    real_tsan_main_src = bin_dir / "real_tsan_main.cpp"

    decode_fn_type = (
        "using DecodeFn = bool (*)(theta::arch::detail::ArchU32,\n"
        "                          theta::arch::detail::ArchI64, bool, bool) noexcept;\n"
    )
    decode_args = (
        "theta::arch::detail::ArchU32 rseq_sz, theta::arch::detail::ArchI64 mask"
    )
    volatile_increment_diagnostics = (
        "#pragma GCC diagnostic push\n"
        "#if defined(__clang__)\n"
        '#pragma GCC diagnostic ignored "-Wdeprecated-volatile"\n'
        "#else\n"
        '#pragma GCC diagnostic ignored "-Wvolatile"\n'
        "#endif\n"
    )

    ord_src.write_text(
        "// FILENAME: rseq_ord_probe.cpp\n"
        "#include <theta/arch.hpp>\n"
        f"{decode_fn_type}"
        'extern "C" { volatile unsigned ord_decode_calls = 0U; }\n'
        f"{volatile_increment_diagnostics}"
        f'extern "C" THETA_NOINLINE bool ord_decode_default({decode_args}) noexcept {{\n'
        "  ++ord_decode_calls;\n"
        "  return theta::arch::decode_linux_rseq_caps(rseq_sz, mask);\n"
        "}\n"
        "#pragma GCC diagnostic pop\n"
        'extern "C" DecodeFn ord_decode_fn_ptr() noexcept {\n'
        "  return &theta::arch::decode_linux_rseq_caps;\n"
        "}\n"
        'extern "C" bool ord_can_mv_ns() noexcept {\n'
        "  return theta::arch::linux_rseq::kCanMultiversion &&\n"
        "         theta::arch::linux_rseq::can_multiversion();\n"
        "}\n"
        'extern "C" bool ord_can_mv_enum() noexcept {\n'
        "  return theta::arch::can_multiversion(theta::arch::Tier::kLinuxRseq);\n"
        "}\n"
        'extern "C" bool ord_tag_can_mv() noexcept {\n'
        "  return theta::arch::linux_rseq::Tag::kCanMultiversion;\n"
        "}\n"
        'extern "C" bool ord_rseq_rt() noexcept {\n'
        "  theta::arch::detail::g_runtime_caps_cache.store_relaxed(0ULL);\n"
        "  return theta::arch::linux_rseq::supported();\n"
        "}\n"
        'extern "C" int ord_best_conc_tier() noexcept {\n'
        "  theta::arch::detail::g_runtime_caps_cache.store_relaxed(0ULL);\n"
        "  return static_cast<int>(theta::arch::best_runtime_concurrency_tier());\n"
        "}\n",
        encoding="utf-8",
    )

    sim_tsan_src.write_text(
        "// FILENAME: rseq_sim_tsan_probe.cpp\n"
        "#define __SANITIZE_THREAD__ 1\n"
        "#include <theta/arch.hpp>\n"
        f"{decode_fn_type}"
        'extern "C" { volatile unsigned tsan_decode_calls = 0U; }\n'
        f"{volatile_increment_diagnostics}"
        f'extern "C" THETA_NOINLINE bool tsan_decode_default({decode_args}) noexcept {{\n'
        "  ++tsan_decode_calls;\n"
        "  return theta::arch::decode_linux_rseq_caps(rseq_sz, mask);\n"
        "}\n"
        "#pragma GCC diagnostic pop\n"
        'extern "C" DecodeFn tsan_decode_fn_ptr() noexcept {\n'
        "  return &theta::arch::decode_linux_rseq_caps;\n"
        "}\n"
        'extern "C" bool tsan_can_mv_ns() noexcept {\n'
        "  return theta::arch::linux_rseq::kCanMultiversion ||\n"
        "         theta::arch::linux_rseq::can_multiversion();\n"
        "}\n"
        'extern "C" bool tsan_can_mv_enum() noexcept {\n'
        "  return theta::arch::can_multiversion(theta::arch::Tier::kLinuxRseq);\n"
        "}\n"
        'extern "C" bool tsan_tag_can_mv() noexcept {\n'
        "  return theta::arch::linux_rseq::Tag::kCanMultiversion;\n"
        "}\n",
        encoding="utf-8",
    )

    mixed_main_src.write_text(
        "// FILENAME: rseq_mixed_main.cpp\n"
        "#include <theta/arch.hpp>\n"
        f"{decode_fn_type}"
        f'extern "C" bool ord_decode_default({decode_args}) noexcept;\n'
        'extern "C" DecodeFn ord_decode_fn_ptr() noexcept;\n'
        'extern "C" bool ord_can_mv_ns() noexcept;\n'
        'extern "C" bool ord_can_mv_enum() noexcept;\n'
        'extern "C" bool ord_tag_can_mv() noexcept;\n'
        f'extern "C" bool tsan_decode_default({decode_args}) noexcept;\n'
        'extern "C" DecodeFn tsan_decode_fn_ptr() noexcept;\n'
        'extern "C" bool tsan_can_mv_ns() noexcept;\n'
        'extern "C" bool tsan_can_mv_enum() noexcept;\n'
        'extern "C" bool tsan_tag_can_mv() noexcept;\n'
        'extern "C" volatile unsigned ord_decode_calls;\n'
        'extern "C" volatile unsigned tsan_decode_calls;\n'
        "int main() {\n"
        "  volatile theta::arch::detail::ArchU32 input_size = 32U;\n"
        "  volatile theta::arch::detail::ArchI64 input_mask = 0x198;\n"
        "  const auto rseq_sz = input_size;\n"
        "  const auto mask = input_mask;\n"
        "  const bool ord_ok = ord_decode_default(rseq_sz, mask);\n"
        "  const bool tsan_ok = tsan_decode_default(rseq_sz, mask);\n"
        "  DecodeFn volatile ord_fn = ord_decode_fn_ptr();\n"
        "  DecodeFn volatile tsan_fn = tsan_decode_fn_ptr();\n"
        "  if (ord_fn == tsan_fn) return 5;\n"
        "  if (ord_decode_calls != 1U || tsan_decode_calls != 1U) return 7;\n"
        "#if THETA_HAS_LINUX_RSEQ\n"
        "  if (!ord_ok || tsan_ok) return 1;\n"
        "  if (!ord_can_mv_ns() || !ord_can_mv_enum()) return 2;\n"
        "  if (tsan_can_mv_ns() || tsan_can_mv_enum()) return 3;\n"
        "  if (!ord_tag_can_mv() || !tsan_tag_can_mv()) return 4;\n"
        "  return 0;\n"
        "#else\n"
        "  // Both default-argument wrappers above STILL executed; without\n"
        "  // <sys/rseq.h> each must report false.\n"
        "  if (ord_ok || tsan_ok) return 6;\n"
        "  return 77;\n"
        "#endif\n"
        "}\n",
        encoding="utf-8",
    )

    has_rseq_hdr = compiler_sysroot_has_header(
        compiler, common, "<sys/rseq.h>", env, bin_dir
    )
    check_rseq_runtime_callees(
        compiler, common, env, bin_dir, mode, has_rseq_hdr=has_rseq_hdr
    )
    ord_lto_o = bin_dir / "rseq_ord_lto.o"
    sim_tsan_lto_o = bin_dir / "rseq_sim_tsan_lto.o"
    mixed_main_lto_o = bin_dir / "rseq_mixed_main_lto.o"
    mixed_lto_bin = bin_dir / "rseq_mixed_lto_bin"

    run_cmd(
        [compiler, *common, *lto_flags, "-c", str(ord_src), "-o", str(ord_lto_o)],
        env,
        f"{mode}:rseq-ord-lto-compile",
    )
    run_cmd(
        [
            compiler,
            *common,
            *lto_flags,
            "-Wno-macro-redefined" if mode == "clang" else "-Wall",
            "-c",
            str(sim_tsan_src),
            "-o",
            str(sim_tsan_lto_o),
        ],
        env,
        f"{mode}:rseq-sim-tsan-lto-compile",
    )
    run_cmd(
        [
            compiler,
            *common,
            *lto_flags,
            "-c",
            str(mixed_main_src),
            "-o",
            str(mixed_main_lto_o),
        ],
        env,
        f"{mode}:rseq-mixed-main-lto-compile",
    )
    run_cmd(
        [
            compiler,
            *common,
            *lto_flags,
            str(ord_lto_o),
            str(sim_tsan_lto_o),
            str(mixed_main_lto_o),
            "-o",
            str(mixed_lto_bin),
        ],
        env,
        f"{mode}:rseq-mixed-lto-link",
    )
    lto_label = f"{mode}:rseq-mixed-lto"
    audit_rseq_wrapper_calls(disassemble(mixed_lto_bin, env, lto_label), lto_label)
    run_rseq_mixed_binary(mixed_lto_bin, run_env, lto_label, has_rseq_hdr)
    rseq_origin_dirs = check_rseq_no_header_lto(
        compiler,
        [*common, *lto_flags],
        env,
        run_env,
        bin_dir,
        f"{mode}:rseq-no-header-lto",
        (ord_src, sim_tsan_src, mixed_main_src),
    )
    if rseq_origin_dirs:
        joined_origins = os.pathsep.join(rseq_origin_dirs)
        poisoned_env = {
            **env,
            "CPATH": joined_origins,
            "C_INCLUDE_PATH": joined_origins,
            "CPLUS_INCLUDE_PATH": joined_origins,
        }
        check_rseq_no_header_lto(
            compiler,
            [*common, *lto_flags],
            poisoned_env,
            run_env,
            bin_dir,
            f"{mode}:rseq-no-header-poisoned-cpath-lto",
            (ord_src, sim_tsan_src, mixed_main_src),
        )

    # Un-inlined (-O1 -fno-inline) mixed-TU binary proving BOTH omitted-default
    # decode_linux_rseq_caps calls survive optimization as real `call` instructions
    # to distinct per-inline-namespace symbols and return true vs false at runtime.
    noinline_flags = [f for f in common if not f.startswith("-O")] + [
        "-O1",
        "-fno-inline",
        "-fno-optimize-sibling-calls",
    ]
    ord_ni_o = bin_dir / "rseq_ord_noinline.o"
    sim_tsan_ni_o = bin_dir / "rseq_sim_tsan_noinline.o"
    mixed_main_ni_o = bin_dir / "rseq_mixed_main_noinline.o"
    mixed_ni_bin = bin_dir / "rseq_mixed_noinline_bin"

    run_cmd(
        [compiler, *noinline_flags, "-c", str(ord_src), "-o", str(ord_ni_o)],
        env,
        f"{mode}:rseq-ord-noinline-compile",
    )
    run_cmd(
        [
            compiler,
            *noinline_flags,
            "-Wno-macro-redefined" if mode == "clang" else "-Wall",
            "-c",
            str(sim_tsan_src),
            "-o",
            str(sim_tsan_ni_o),
        ],
        env,
        f"{mode}:rseq-sim-tsan-noinline-compile",
    )
    run_cmd(
        [
            compiler,
            *noinline_flags,
            "-c",
            str(mixed_main_src),
            "-o",
            str(mixed_main_ni_o),
        ],
        env,
        f"{mode}:rseq-mixed-main-noinline-compile",
    )
    run_cmd(
        [
            compiler,
            *noinline_flags,
            str(ord_ni_o),
            str(sim_tsan_ni_o),
            str(mixed_main_ni_o),
            "-o",
            str(mixed_ni_bin),
        ],
        env,
        f"{mode}:rseq-mixed-noinline-link",
    )
    run_rseq_mixed_binary(
        mixed_ni_bin, run_env, f"{mode}:rseq-mixed-noinline-run", has_rseq_hdr
    )

    ni_label = f"{mode}:rseq-mixed-noinline"
    ni_disasm = disassemble(mixed_ni_bin, env, ni_label)
    audit_rseq_wrapper_calls(ni_disasm, ni_label)
    ni_funcs = parse_disasm_functions(ni_disasm)
    call_targets_by_wrapper: dict[str, str] = {}
    for wrapper in ("ord_decode_default", "tsan_decode_default"):
        matches = [
            b for b in ni_funcs if b.name == wrapper or b.name.startswith(f"{wrapper}(")
        ]
        if len(matches) != 1:
            raise RuntimeError(
                f"[{mode}:rseq-mixed-noinline] Missing {wrapper} in disassembly"
            )
        wbody = matches[0].lines
        decoded_callees: list[str] = []
        for insn in wbody:
            cm = re.search(r"\bcallq?\s+(?:0x)?[0-9a-f]+\s+<(.+)>\s*$", insn)
            if cm and "decode_linux_rseq_caps" in cm.group(1):
                decoded_callees.append(cm.group(1))
        if not decoded_callees:
            body_text = "\n".join(wbody)
            raise RuntimeError(
                f"[{mode}:rseq-mixed-noinline] Expected direct call/callq to "
                f"decode_linux_rseq_caps inside {wrapper}, got:\n{body_text}"
            )
        call_targets_by_wrapper[wrapper] = decoded_callees[0]
    if (
        call_targets_by_wrapper["ord_decode_default"]
        == call_targets_by_wrapper["tsan_decode_default"]
    ):
        raise RuntimeError(
            f"[{mode}:rseq-mixed-noinline] ord_decode_default and tsan_decode_default "
            f"called the same symbol: {call_targets_by_wrapper}"
        )

    # Ordinary non-TSan control binary
    ord_ctrl_main_src.write_text(
        "// FILENAME: rseq_ord_ctrl_main.cpp\n"
        "#include <theta/arch.hpp>\n"
        'extern "C" bool ord_can_mv_ns() noexcept;\n'
        'extern "C" bool ord_can_mv_enum() noexcept;\n'
        'extern "C" bool ord_rseq_rt() noexcept;\n'
        "int main() {\n"
        "#if THETA_HAS_LINUX_RSEQ\n"
        "  static_assert(theta::arch::linux_rseq::kCanMultiversion);\n"
        "  static_assert(theta::arch::can_multiversion(theta::arch::Tier::kLinuxRseq));\n"
        "  if (!ord_can_mv_ns() || !ord_can_mv_enum()) return 10;\n"
        "#endif\n"
        "  return ord_rseq_rt() ? 0 : 11;\n"
        "}\n",
        encoding="utf-8",
    )

    ord_probe_o = bin_dir / "ord_probe.o"
    ord_ctrl_bin = bin_dir / "ord_ctrl_bin"
    run_cmd(
        [compiler, *common, "-fPIC", "-c", str(ord_src), "-o", str(ord_probe_o)],
        env,
        f"{mode}:ord-probe-compile",
    )
    run_cmd(
        [
            compiler,
            *common,
            str(ord_probe_o),
            str(ord_ctrl_main_src),
            "-o",
            str(ord_ctrl_bin),
        ],
        env,
        f"{mode}:ord-ctrl-link",
    )
    host_has_rseq = host_has_rseq_support(compiler, common, env, run_env, bin_dir, mode)
    ord_ctrl = subprocess.run(
        [str(ord_ctrl_bin)], check=False, env=run_env, capture_output=True, text=True
    )
    expected_rc = 0 if host_has_rseq else 11
    if ord_ctrl.returncode != expected_rc:
        raise RuntimeError(
            f"[{mode}:ord-ctrl] Raw host rseq support is {host_has_rseq}, "
            f"but the ordinary control exited {ord_ctrl.returncode} "
            f"(expected {expected_rc}, exit 11 means ord_rseq_rt() is false).\n"
            f"stdout:\n{ord_ctrl.stdout}\nstderr:\n{ord_ctrl.stderr}"
        )
    if not host_has_rseq:
        print(
            f"[{mode}:ord-ctrl] Host kernel/glibc lacks usable rseq or the required "
            "membarrier commands. The TSan suppression boundary cannot be exercised."
        )

    # Real -fsanitize=thread linkage tests (without including <theta/arch.hpp> in TSan TU)
    real_tsan_side_src.write_text(
        "// FILENAME: real_tsan_side.cpp\n"
        'extern "C" __attribute__((visibility("default"))) void real_tsan_touch(int* p) {\n'
        "  *p += 1;\n"
        "}\n",
        encoding="utf-8",
    )
    real_tsan_main_src.write_text(
        "// FILENAME: real_tsan_main.cpp\n"
        "#include <theta/arch.hpp>\n"
        'extern "C" void real_tsan_touch(int* p);\n'
        'extern "C" bool ord_rseq_rt() noexcept;\n'
        'extern "C" int ord_best_conc_tier() noexcept;\n'
        "int main() {\n"
        "  int x = 0;\n"
        "  real_tsan_touch(&x);\n"
        "  if (x != 1) return 20;\n"
        "  if (ord_rseq_rt()) return 21;\n"
        "  if (ord_best_conc_tier() != "
        "static_cast<int>(theta::arch::Tier::kPortable)) return 22;\n"
        "  return 0;\n"
        "}\n",
        encoding="utf-8",
    )

    tsan_runtime = find_dynamic_tsan_runtime(compiler, env, mode)
    runtime_names = elf_dynamic_entries(
        tsan_runtime, "SONAME", env, f"{mode}:real-tsan-runtime-soname"
    ) or {tsan_runtime.name, str(tsan_runtime)}
    real_tsan_side_o = bin_dir / "real_tsan_side.o"
    real_tsan_main_o = bin_dir / "real_tsan_main.o"
    tsan_bin_1 = bin_dir / "real_tsan_order1"
    tsan_bin_2 = bin_dir / "real_tsan_order2"
    tsan_so = bin_dir / "libtsan_side.so"
    tsan_bin_so = bin_dir / "real_tsan_so_bin"

    run_cmd(
        [
            compiler,
            *common,
            "-fsanitize=thread",
            "-fPIC",
            "-fvisibility=hidden",
            "-c",
            str(real_tsan_side_src),
            "-o",
            str(real_tsan_side_o),
        ],
        env,
        f"{mode}:real-tsan-side-compile",
    )
    run_cmd(
        [
            compiler,
            *common,
            "-fPIC",
            "-c",
            str(real_tsan_main_src),
            "-o",
            str(real_tsan_main_o),
        ],
        env,
        f"{mode}:real-tsan-main-compile",
    )

    # Probe whether `-fsanitize=thread` links directly or needs explicit
    # dynamic `tsan_runtime` path (e.g. Ubuntu GCC with `libtsan.so.2` only).
    probe_tsan_src = bin_dir / "probe_tsan_link.cpp"
    probe_tsan_o = bin_dir / "probe_tsan_link.o"
    probe_tsan_bin = bin_dir / "probe_tsan_link"
    probe_tsan_src.write_text("int main() { return 0; }\n", encoding="utf-8")
    run_cmd(
        [
            compiler,
            "-fsanitize=thread",
            "-fPIE",
            "-c",
            str(probe_tsan_src),
            "-o",
            str(probe_tsan_o),
        ],
        env,
        f"{mode}:probe-tsan-compile",
    )
    tsan_exe_link_flags = select_tsan_exe_link_flags(
        compiler,
        probe_tsan_o,
        probe_tsan_bin,
        tsan_runtime,
        env,
        mode,
    )

    # Link order 1: ord_probe.o real_tsan_side.o
    verify_tsan_probe_link(
        [
            compiler,
            *common,
            *tsan_exe_link_flags,
            str(ord_probe_o),
            str(real_tsan_side_o),
            str(real_tsan_main_o),
            "-o",
            str(tsan_bin_1),
        ],
        env,
        f"{mode}:real-tsan-link-order1",
    )
    # Link order 2: real_tsan_side.o ord_probe.o
    verify_tsan_probe_link(
        [
            compiler,
            *common,
            *tsan_exe_link_flags,
            str(real_tsan_side_o),
            str(ord_probe_o),
            str(real_tsan_main_o),
            "-o",
            str(tsan_bin_2),
        ],
        env,
        f"{mode}:real-tsan-link-order2",
    )
    # The instrumented DSO owns the executable's only TSan dependency.
    verify_tsan_probe_link(
        [
            compiler,
            *common,
            "-shared",
            "-fPIC",
            "-fvisibility=hidden",
            str(real_tsan_side_o),
            f"-Wl,-soname,{tsan_so.name}",
            "-Wl,--no-as-needed",
            str(tsan_runtime),
            f"-Wl,-rpath,{tsan_runtime.parent}",
            "-o",
            str(tsan_so),
        ],
        env,
        f"{mode}:real-tsan-so-build",
    )
    verify_tsan_probe_link(
        [
            compiler,
            *common,
            "-pie",
            str(ord_probe_o),
            str(real_tsan_main_o),
            "-Wl,--no-as-needed",
            str(tsan_so),
            f"-Wl,-rpath,{bin_dir}:{tsan_runtime.parent}",
            "-o",
            str(tsan_bin_so),
        ],
        env,
        f"{mode}:real-tsan-so-link",
    )
    side_needed = elf_dynamic_entries(
        tsan_so, "NEEDED", env, f"{mode}:real-tsan-so-needed"
    )
    exe_needed = elf_dynamic_entries(
        tsan_bin_so, "NEEDED", env, f"{mode}:real-tsan-exe-needed"
    )
    if runtime_names.isdisjoint(side_needed):
        raise RuntimeError(
            f"[{mode}] {tsan_so.name} is missing its dynamic TSan dependency: "
            f"{sorted(side_needed)}"
        )
    if tsan_so.name not in exe_needed or not runtime_names.isdisjoint(exe_needed):
        raise RuntimeError(
            f"[{mode}] Expected the ordinary executable to load TSan via "
            f"{tsan_so.name}: {sorted(exe_needed)}"
        )

    tsan_run_env = dict(
        run_env,
        TSAN_OPTIONS=build_tsan_options(run_env.get("TSAN_OPTIONS", "")),
    )

    for label_suffix, bpath in [
        ("order1", tsan_bin_1),
        ("order2", tsan_bin_2),
        ("shared-so", tsan_bin_so),
    ]:
        proc = subprocess.run(
            [str(bpath)],
            check=False,
            env=tsan_run_env,
            capture_output=True,
            text=True,
        )
        if proc.returncode != 0 and is_tsan_aslr_startup_conflict(proc.stderr):
            setarch = shutil.which("setarch")
            if setarch:
                proc = subprocess.run(
                    [setarch, "x86_64", "-R", str(bpath)],
                    check=False,
                    env=tsan_run_env,
                    capture_output=True,
                    text=True,
                )
        if proc.returncode != 0:
            raise RuntimeError(
                f"[{mode}:real-tsan-run:{label_suffix}] Binary failed (rc={proc.returncode}):\n"
                f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
            )


def check_darwin_arm64_freestanding(
    compiler: str, src_dir: Path, env: dict[str, str], bin_dir: Path
) -> None:
    arm_src = bin_dir / "arm_freestanding.cpp"
    arm_src.write_text(
        "// FILENAME: arm_freestanding.cpp\n"
        "#include <theta/arch/detail/runtime_caps.hpp>\n"
        "static_assert(\n"
        "    theta::arch::detail::fallback_non_linux_arm_caps().raw_bits() ==\n"
        "    (theta::arch::detail::kCapTierPortable |\n"
        "     theta::arch::detail::kCapTierAarch64 |\n"
        "     theta::arch::detail::kCapNeon));\n"
        "theta::arch::detail::ArchU64 query_arm_freestanding_caps() noexcept {\n"
        "  return theta::arch::detail::probe_arch_runtime_caps().raw_bits();\n"
        "}\n",
        encoding="utf-8",
    )

    for idx, march in enumerate(["-march=armv8-a", "-march=armv9-a+sve2+sha3+lse+crc"]):
        out_o = bin_dir / f"arm_freestanding_{idx}.o"
        run_cmd(
            [
                compiler,
                "--target=arm64-apple-darwin",
                "-ffreestanding",
                "-std=c++23",
                "-O2",
                "-Wall",
                "-Wextra",
                "-Wpedantic",
                "-Werror",
                "-Wno-unused-command-line-argument",
                "-Wundef",
                march,
                f"-I{src_dir / 'include'}",
                "-c",
                str(arm_src),
                "-o",
                str(out_o),
            ],
            env,
            f"clang:darwin-arm64-freestanding:{march}",
        )


LEGACY_CORE_ALLOWLIST = frozenset(
    {
        "arch=x86-64",
        "no-sse3",
        "no-ssse3",
        "no-sse4.1",
        "no-sse4.2",
        "no-sse4a",
        "no-crc32",
        "no-pclmul",
        "no-aes",
        "no-vaes",
        "no-vpclmulqdq",
        "no-gfni",
        "no-sha",
        "no-kl",
        "no-widekl",
        "no-amx-tile",
        "no-amx-int8",
        "no-amx-bf16",
        "no-avx",
        "no-avx2",
        "no-avx512f",
        "no-fma",
        "no-fma4",
        "no-xop",
        "no-f16c",
        "no-shstk",
        "no-rdrnd",
        "no-rdseed",
        "no-prfchw",
        "no-rdpid",
        "no-waitpkg",
        "no-clflushopt",
        "no-clwb",
        "no-cldemote",
        "no-movdiri",
        "no-movdir64b",
        "no-enqcmd",
        "no-serialize",
        "no-tsxldtrk",
        "no-uintr",
        "no-bmi",
        "no-bmi2",
        "no-lzcnt",
        "no-popcnt",
        "no-tbm",
        "no-xsave",
        "no-movbe",
        "no-adx",
        "no-cx16",
        "no-sahf",
        "no-fsgsbase",
        "no-xsaveopt",
        "no-xsavec",
        "no-xsaves",
        "no-rtm",
        "no-pku",
        "no-lwp",
        "no-mwaitx",
        "no-clzero",
        "no-wbnoinvd",
        "no-ptwrite",
    }
)


def baseline_pragma_toolchains(
    compiler: str, common: list[str], env: dict[str, str], bin_dir: Path, mode: str
) -> Iterator[tuple[str, dict[str, str], str]]:
    version = run_cmd([compiler, "--version"], env, f"{mode}:pragma-version").stdout
    active_version = version.splitlines()[0]
    yield compiler, env, active_version

    wrapper, executable = ("clang", "clang++") if mode == "clang" else ("gcc", "g++")
    seen_versions = {active_version}
    for candidate in sorted(
        Path("/nix/store").glob(f"*-{wrapper}-wrapper-*/bin/{executable}")
    ):
        candidate_path = str(candidate)
        if not shutil.which(candidate_path):
            continue
        # Each Nix wrapper supplies its own compiler and libc search paths.
        candidate_env = {
            key: value
            for key, value in env.items()
            if key not in {"NIX_CFLAGS_COMPILE", "NIX_LDFLAGS"}
        }
        try:
            probe = subprocess.run(
                [candidate_path, "--version"],
                env=candidate_env,
                check=False,
                capture_output=True,
                text=True,
            )
        except OSError:
            continue
        version_lines = probe.stdout.splitlines()
        if probe.returncode or not version_lines or version_lines[0] in seen_versions:
            continue
        if all(
            compiler_sysroot_has_header(
                candidate_path, common, hdr, candidate_env, bin_dir
            )
            for hdr in ("<concepts>", "<cstdint>")
        ):
            seen_versions.add(version_lines[0])
            yield candidate_path, candidate_env, version_lines[0]


def check_baseline_intrinsic_isolation(
    compiler: str,
    common: list[str],
    env: dict[str, str],
    bin_dir: Path,
    label: str,
) -> None:
    flags = [f for f in common if not f.startswith("-march=")] + ["-O2"]
    ver_line = subprocess.check_output([compiler, "--version"], text=True).splitlines()[
        0
    ]
    avx_flags = ("-mavx10.2", "-mavx10.1-512", "-mavx10.1-256", "-mavx512f", "-mavx2")
    supported_flags = {
        flag
        for flag in ("-mpclmul", "-mmovrs", *avx_flags)
        if compiler_supports_flag(compiler, flags, flag, env, bin_dir)
    }
    selected_avx_flags = [flag for flag in avx_flags if flag in supported_flags] or [
        "-mavx2"
    ]
    extra_flags = [flag for flag in ("-mpclmul", "-mmovrs") if flag in supported_flags]
    src = bin_dir / "baseline_pragma_isolation.cpp"
    out = bin_dir / "baseline_pragma_isolation.o"
    includes = (
        "// FILENAME: baseline_pragma_isolation.cpp\n"
        "#include <immintrin.h>\n"
        "#include <theta/arch.hpp>\n"
    )
    push = "THETA_PUSH_X86_BASELINE_TARGET\n"
    pop = "THETA_POP_X86_BASELINE_TARGET\n"

    def write_and_compile(
        body: str, target_flags: list[str], case: str, *, rejected_intrinsic: str = ""
    ) -> None:
        src.write_text(includes + body, encoding="utf-8")
        cmd = [compiler, *flags, *target_flags, "-c", str(src), "-o", str(out)]
        if rejected_intrinsic:
            result = subprocess.run(
                cmd, env=env, check=False, capture_output=True, text=True
            )
            if result.returncode == 0 or rejected_intrinsic not in result.stderr:
                raise RuntimeError(
                    f"[{label}:{case}] Expected rejection of {rejected_intrinsic} "
                    f"(rc={result.returncode}):\n{result.stdout}\n{result.stderr}"
                )
        else:
            run_cmd(cmd, env, f"{label}:{case}")

    avx2_body = (
        "void add_vectors(const __m256i* a, const __m256i* b, __m256i* out) noexcept {\n"
        "  *out = _mm256_add_epi32(*a, *b);\n"
        "}\n"
    )
    avx512f_body = (
        "void add_vectors(const __m512i* a, const __m512i* b, __m512i* out) noexcept {\n"
        "  *out = _mm512_add_epi32(*a, *b);\n"
        "}\n"
    )
    avx10_body = (
        "void abs_vectors(const __m256i* a, __m256i* out) noexcept {\n"
        "  *out = _mm256_abs_epi64(*a);\n"
        "}\n"
    )
    for flag in selected_avx_flags:
        target_flags = [*extra_flags, flag]
        write_and_compile(
            push + "int baseline_scalar() noexcept { return 1; }\n" + pop,
            target_flags,
            f"{flag}-baseline-scalar",
        )
        # LLVM 19's `<avx2intrin.h>` tags `_mm256_add_epi32` with `no-evex512`,
        # which emits `-Winvalid-feature-combination` alongside `-mavx10.1-*`.
        avx2_ctrl_flags = (
            [*target_flags, "-Wno-invalid-feature-combination"]
            if "clang version 19." in ver_line and flag.startswith("-mavx10.1-")
            else target_flags
        )
        write_and_compile(avx2_body, avx2_ctrl_flags, f"{flag}-avx2-outside")
        write_and_compile(
            push + avx2_body + pop,
            avx2_ctrl_flags,
            f"{flag}-avx2-inside",
            rejected_intrinsic="_mm256_add_epi32",
        )
        if flag.startswith("-mavx10."):
            write_and_compile(avx10_body, target_flags, f"{flag}-avx10-outside")
            write_and_compile(
                push + avx10_body + pop,
                target_flags,
                f"{flag}-avx10-inside",
                rejected_intrinsic="_mm256_abs_epi64",
            )
        elif flag == "-mavx512f":
            write_and_compile(avx512f_body, target_flags, f"{flag}-avx512f-outside")
            write_and_compile(
                push + avx512f_body + pop,
                target_flags,
                f"{flag}-avx512f-inside",
                rejected_intrinsic="_mm512_add_epi32",
            )

    if "-mmovrs" in supported_flags:
        movrs_body = (
            "int read_shared(const int* p) noexcept { return _movrs_i32(p); }\n"
        )
        write_and_compile(movrs_body, extra_flags, "movrs-outside")
        write_and_compile(
            push + movrs_body + pop,
            extra_flags,
            "movrs-inside",
            rejected_intrinsic="_movrs_i32",
        )


def check_all_baseline_pragma_branches(
    compiler: str,
    common: list[str],
    env: dict[str, str],
    bin_dir: Path,
    mode: str,
) -> None:
    """Expand the REAL `THETA_PUSH_X86_BASELINE_TARGET` branches via `-undef` and verify exact token sets."""
    ext19_expected = {
        "no-sha512",
        "no-sm3",
        "no-sm4",
        "no-amx-fp16",
        "no-amx-complex",
        "no-avx512cd",
        "no-avx512dq",
        "no-avx512bw",
        "no-avx512vl",
        "no-avx512ifma",
        "no-avx512vbmi",
        "no-avx512vbmi2",
        "no-avx512vnni",
        "no-avx512bitalg",
        "no-avx512vpopcntdq",
        "no-avx512bf16",
        "no-avx512vp2intersect",
        "no-avx512fp16",
        "no-avxvnni",
        "no-avxvnniint8",
        "no-avxvnniint16",
        "no-avxifma",
        "no-avxneconvert",
        "no-cmpccxadd",
        "no-raoint",
        "no-usermsr",
        "no-prefetchi",
        "no-hreset",
        "no-sgx",
        "no-pconfig",
    }
    ext21_expected = {
        "no-amx-fp8",
        "no-amx-movrs",
        "no-amx-avx512",
        "no-movrs",
    }
    clang19_delta_expected = {
        "no-invpcid",
        "no-rdpru",
        "no-egpr",
        "no-ndd",
        "no-ccmp",
        "no-nf",
        "no-cf",
        "no-zu",
        "no-push2pop2",
        "no-ppx",
    }
    gcc_base_delta_expected = {"no-abm", "no-hle", "no-3dnow", "no-3dnowa"}
    modern_common_expected = (
        ext19_expected
        | ext21_expected
        | {
            "no-avx10.1",
            "no-avx10.2",
            "no-apxf",
        }
    )
    expected_branches: dict[str, tuple[list[str], set[str]]] = {
        "CLANG_LEGACY": (
            ["-D__x86_64__=1", "-D__clang__=1", "-D__clang_major__=18"],
            LEGACY_CORE_ALLOWLIST | {"no-invpcid"},
        ),
        "CLANG_19": (
            ["-D__x86_64__=1", "-D__clang__=1", "-D__clang_major__=19"],
            LEGACY_CORE_ALLOWLIST
            | ext19_expected
            | clang19_delta_expected
            | {"no-avx10.1-256", "no-avx10.1-512"},
        ),
        "CLANG_21": (
            ["-D__x86_64__=1", "-D__clang__=1", "-D__clang_major__=21"],
            LEGACY_CORE_ALLOWLIST
            | ext19_expected
            | ext21_expected
            | clang19_delta_expected
            | {
                "no-avx10.1-256",
                "no-avx10.1-512",
                "no-avx10.2-256",
                "no-avx10.2-512",
                "no-amx-tf32",
                "no-amx-transpose",
            },
        ),
        "CLANG_22": (
            ["-D__x86_64__=1", "-D__clang__=1", "-D__clang_major__=22"],
            LEGACY_CORE_ALLOWLIST
            | modern_common_expected
            | clang19_delta_expected
            | {"no-jmpabs", "no-avx512bmm"},
        ),
        "GCC_LEGACY": (
            ["-D__x86_64__=1", "-D__GNUC__=14"],
            LEGACY_CORE_ALLOWLIST | gcc_base_delta_expected,
        ),
        "GCC_15": (
            ["-D__x86_64__=1", "-D__GNUC__=15"],
            LEGACY_CORE_ALLOWLIST
            | modern_common_expected
            | gcc_base_delta_expected
            | {"no-amx-tf32", "no-mwait", "no-amx-transpose"},
        ),
        "GCC_16": (
            ["-D__x86_64__=1", "-D__GNUC__=16"],
            LEGACY_CORE_ALLOWLIST
            | modern_common_expected
            | gcc_base_delta_expected
            | {"no-amx-tf32", "no-mwait"},
        ),
    }

    inc_flags = [f for f in common if f.startswith("-I")]
    pp_src = bin_dir / "pragma_strings_probe.cpp"
    pp_src.write_text(
        "// FILENAME: pragma_strings_probe.cpp\n"
        "#include <theta/arch/detail/defs.hpp>\n"
        "PROBE_LINE = THETA_PUSH_X86_BASELINE_TARGET\n",
        encoding="utf-8",
    )
    for branch_name, (sim_defs, expected_set) in expected_branches.items():
        pp_out = run_cmd(
            [
                compiler,
                "-x",
                "c++",
                "-E",
                "-P",
                "-undef",
                "-Wno-builtin-macro-redefined",
                "-D_Pragma(x)=CAPTURED_PRAGMA(x)",
                *sim_defs,
                *inc_flags,
                str(pp_src),
            ],
            env,
            f"{mode}:pragma-branch-{branch_name}",
        ).stdout
        probe_lines = [
            ln.strip()
            for ln in pp_out.splitlines()
            if ln.strip().startswith("PROBE_LINE =")
        ]
        if len(probe_lines) != 1:
            raise RuntimeError(
                f"[{mode}:pragma-branch-{branch_name}] Missing PROBE_LINE expansion:\n{pp_out}"
            )
        unescaped = probe_lines[0].replace('\\"', '"')
        tm = re.search(r'target\s*\(\s*"([^"]*)"\s*\)', unescaped)
        if tm is None:
            raise RuntimeError(
                f"[{mode}:pragma-branch-{branch_name}] Failed to extract target(...) string from: "
                f"{probe_lines[0]!r}"
            )
        target_str = tm.group(1)
        if "THETA_" in target_str or any(ch.isspace() for ch in target_str):
            raise RuntimeError(
                f"[{mode}:pragma-branch-{branch_name}] Unexpanded token or whitespace: "
                f"{target_str!r}"
            )
        actual_tokens = set(target_str.split(","))
        if actual_tokens != expected_set or len(target_str.split(",")) != len(
            actual_tokens
        ):
            raise RuntimeError(
                f"[{mode}:pragma-branch-{branch_name}] Real THETA_PUSH_X86_BASELINE_TARGET drifted: "
                f"diff={actual_tokens ^ expected_set}"
            )

    for cxx, toolchain_env, version in baseline_pragma_toolchains(
        compiler, common, env, bin_dir, mode
    ):
        check_baseline_intrinsic_isolation(
            cxx, common, toolchain_env, bin_dir, f"{mode}:baseline-pragma:{version}"
        )


def audit_hot_inlining_disasm(disasm: str, label: str) -> None:
    blocks = parse_disasm_functions(disasm)
    spin_seed = [
        idx
        for idx, block in enumerate(blocks)
        if block.name.split("(", 1)[0] == "spin_loop_probe"
    ]
    hot_caps_seed = [
        idx
        for idx, block in enumerate(blocks)
        if block.name.split("(", 1)[0] == "fast_caps_probe"
    ]
    if len(spin_seed) != 1 or len(hot_caps_seed) != 1:
        raise RuntimeError(f"[{label}] Expected spin and capability probes:\n{disasm}")

    spin_blocks = [blocks[idx] for idx in expand_fallthrough_indices(blocks, spin_seed)]
    if not any(
        re.fullmatch(r"(?:pause|rep\s+nop)\s*", asm, re.IGNORECASE)
        for blk in spin_blocks
        for _line, asm, _relocations in blk.instructions()
    ):
        raise RuntimeError(
            f"[{label}] Expected inlined pause in {spin_blocks[0].name}:\n{disasm}"
        )
    for spin in spin_blocks:
        for line, asm, relocations in spin.instructions():
            branch = X86_BRANCH_RE.match(asm)
            if relocations or (
                branch
                and (
                    branch.group("mnemonic").lower().startswith("call")
                    or not is_local_direct_branch(asm, spin_blocks)
                )
            ):
                raise RuntimeError(
                    f"[{label}] Unapproved transfer or relocation in {spin.name}: "
                    f"{line} {relocations}"
                )

    cold_caps_seed = [
        idx
        for idx, block in enumerate(blocks)
        if block.name.split("(", 1)[0] == "fast_caps_probe.cold"
        or block.section.startswith(".text.unlikely.fast_caps_probe")
    ]
    all_caps_indices = expand_fallthrough_indices(
        blocks, [*hot_caps_seed, *(i for i in cold_caps_seed if i not in hot_caps_seed)]
    )
    all_caps_blocks = [blocks[idx] for idx in all_caps_indices]
    allowed_branch_reloc_types = {"R_X86_64_PLT32", "R_X86_64_PC32"}
    for caps in all_caps_blocks:
        for line, asm, relocations, raw_relocs in caps.raw_instructions():
            branch = X86_BRANCH_RE.match(asm)
            if branch is None:
                if any("g_runtime_caps_cache" not in symbol for symbol in relocations):
                    raise RuntimeError(
                        f"[{label}] Unapproved data relocation in {caps.name}: "
                        f"{line} {relocations}"
                    )
                continue
            mnemonic = branch.group("mnemonic").lower().removesuffix("q")
            if raw_relocs:
                for rtype, rtarget in raw_relocs:
                    symbol, _addend = parse_relocation_addend(rtarget)
                    if (
                        has_indirect_branch_operand(asm)
                        or rtype not in allowed_branch_reloc_types
                        or not re.fullmatch(
                            r"(?:[\w:]+::)?init_runtime_caps\(\)(?:@PLT)?-0x4",
                            rtarget,
                        )
                    ):
                        raise RuntimeError(
                            f"[{label}] Unapproved {mnemonic} relocation {symbol} ({rtype} {rtarget}) "
                            f"in {caps.name}: {line}"
                        )
            elif not is_local_direct_branch(asm, all_caps_blocks):
                raise RuntimeError(
                    f"[{label}] Out-of-function or unresolved {mnemonic} in "
                    f"{caps.name}: {line}"
                )


def check_hot_inlining_under_v3(
    compiler: str,
    common: list[str],
    env: dict[str, str],
    bin_dir: Path,
    mode: str,
) -> None:
    check_all_baseline_pragma_branches(compiler, common, env, bin_dir, mode)
    src = bin_dir / "v3_hot_inlining_probe.cpp"
    src.write_text(
        "// FILENAME: v3_hot_inlining_probe.cpp\n"
        "#include <theta/arch.hpp>\n"
        'extern "C" void spin_loop_probe(int n) noexcept {\n'
        "  for (int i = 0; i < n; ++i) {\n"
        "    theta::arch::cpu_relax();\n"
        "  }\n"
        "}\n"
        'extern "C" bool fast_caps_probe() noexcept {\n'
        "  return theta::arch::runtime_caps().has_avx2() &&\n"
        "         theta::arch::avx2::supported();\n"
        "}\n",
        encoding="utf-8",
    )
    base_no_opt = [f for f in common if not f.startswith("-O")]
    no_cold_partition = ["-fno-reorder-blocks-and-partition"] if mode == "gcc" else []
    target_combos = [
        ("v3", ["-O2", "-march=x86-64-v3"]),
        ("znver4", ["-O2", "-march=znver4"]),
        ("v3-mtune-spr", ["-O2", "-march=x86-64-v3", "-mtune=sapphirerapids"]),
    ]
    for tag_suffix, extra_flags in target_combos:
        obj = bin_dir / f"hot_inlining_{tag_suffix}.o"
        run_cmd(
            [
                compiler,
                *base_no_opt,
                "-ffunction-sections",
                *no_cold_partition,
                *extra_flags,
                "-c",
                str(src),
                "-o",
                str(obj),
            ],
            env,
            f"{mode}:hot-inlining-{tag_suffix}-compile",
        )
        label = f"{mode}:hot-inlining-{tag_suffix}"
        audit_hot_inlining_disasm(disassemble(obj, env, label), label)

    negative_src = bin_dir / "hot_inlining_negative.cpp"
    negative_src.write_text(
        "// FILENAME: hot_inlining_negative.cpp\n"
        "#include <immintrin.h>\n"
        "[[gnu::noinline]] unsigned runtime_caps() noexcept {\n"
        "  static volatile unsigned value = 1U;\n"
        "  return value;\n"
        "}\n"
        "[[gnu::noinline]] unsigned supported() noexcept {\n"
        "  static volatile unsigned value = 2U;\n"
        "  return value;\n"
        "}\n"
        'extern "C" void spin_loop_probe() noexcept { _mm_pause(); }\n'
        'extern "C" unsigned fast_caps_probe() noexcept {\n'
        "#if TAIL_CONTROL\n"
        "  return supported();\n"
        "#else\n"
        "  return runtime_caps() + 1U;\n"
        "#endif\n"
        "}\n",
        encoding="utf-8",
    )
    for tail, mnemonic, callee in (
        (0, "call", "runtime_caps"),
        (1, "jmp", "supported"),
    ):
        label = f"{mode}:hot-inlining-negative-{mnemonic}"
        obj = bin_dir / f"hot_inlining_negative_{mnemonic}.o"
        run_cmd(
            [
                compiler,
                *base_no_opt,
                "-O2",
                "-march=x86-64-v3",
                "-ffunction-sections",
                f"-DTAIL_CONTROL={tail}",
                "-c",
                str(negative_src),
                "-o",
                str(obj),
            ],
            env,
            f"{label}-compile",
        )
        expect_disasm_rejection(
            audit_hot_inlining_disasm,
            disassemble(obj, env, label),
            label,
            f"Unapproved {mnemonic} relocation {callee}(",
        )


def check_assembled_disasm_controls(
    compiler: str, env: dict[str, str], bin_dir: Path, mode: str
) -> None:
    def assemble(name: str, body: str, *, demangle: bool = True) -> str:
        src = bin_dir / f"{name}.s"
        obj = bin_dir / f"{name}.o"
        label = f"{mode}:{name}"
        src.write_text(f"# FILENAME: {src.name}\n{body}", encoding="utf-8")
        run_cmd(
            [compiler, "-c", str(src), "-o", str(obj)],
            env,
            f"{label}-assemble",
        )
        return disassemble(obj, env, label, demangle=demangle)

    init = "_ZN5theta4arch6detail17init_runtime_capsEv"
    vector = "  vaddps %xmm0, %xmm1, %xmm2\n"
    split_sections = (
        f'.section .text.{init},"ax",@progbits\n'
        f".type {init}, @function\n"
        f"{init}:\n"
        "  call helper\n"
        "  ret\n"
        '.section .text.helper,"ax",@progbits\n'
        ".globl helper\n"
        ".type helper, @function\n"
        "helper:\n"
        "{helper}"
        "  ret\n"
        '.section .text.unrelated,"ax",@progbits\n'
        ".type unrelated, @function\n"
        "unrelated:\n"
        "  .rept 5\n"
        "  nop\n"
        "  .endr\n"
        "{unrelated}"
        "  ret\n"
    )
    expect_disasm_rejection(
        scan_disasm_reachability,
        assemble(
            "relocated_helper_bad", split_sections.format(helper=vector, unrelated="")
        ),
        f"{mode}:relocated-helper-bad",
        "Non-baseline instruction in helper",
    )
    scan_disasm_reachability(
        assemble(
            "relocated_helper_good", split_sections.format(helper="", unrelated=vector)
        ),
        f"{mode}:relocated-helper-good",
    )

    loop_body = (
        ".text\n"
        f".type {init}, @function\n"
        f"{init}:\n"
        "  movl $2, %ecx\n"
        "  loop helper\n"
        "  ret\n"
        f".size {init}, .-{init}\n"
        ".type helper, @function\n"
        "helper:\n"
        f"{vector}"
        "  ret\n"
    )
    expect_disasm_rejection(
        scan_disasm_reachability,
        assemble("loop_outside_function", loop_body),
        f"{mode}:loop-outside-function",
        "Non-baseline instruction in helper",
    )

    # Plain `.text` cross-section relocation controls (both negative & positive!):
    # local static callees in `.text` emit `R_X86_64_PC32 .text+<off-4>` when called
    # from `.text.<init>`; only the targeted helper in `.text` may be visited, while an
    # unrelated vector function in the same `.text` section must remain unreachable.
    plain_text_callee = (
        ".text\n"
        ".type unrelated_vec, @function\n"
        "unrelated_vec:\n"
        "{unrelated}"
        "  ret\n"
        ".size unrelated_vec, .-unrelated_vec\n"
        ".type local_helper, @function\n"
        "local_helper:\n"
        "{helper}"
        "  ret\n"
        ".size local_helper, .-local_helper\n"
        f'.section .text.{init},"ax",@progbits\n'
        f".type {init}, @function\n"
        f"{init}:\n"
        "  call local_helper\n"
        "  ret\n"
        f".size {init}, .-{init}\n"
    )
    expect_disasm_rejection(
        scan_disasm_reachability,
        assemble(
            "plain_text_reloc_bad",
            plain_text_callee.format(unrelated="", helper=vector),
        ),
        f"{mode}:plain-text-reloc-bad",
        "Non-baseline instruction in local_helper",
    )
    scan_disasm_reachability(
        assemble(
            "plain_text_reloc_good",
            plain_text_callee.format(unrelated=vector, helper=""),
        ),
        f"{mode}:plain-text-reloc-good",
    )

    # Hot-inlining assembled negative controls:
    # 1) clean hot `fast_caps_probe` + `fast_caps_probe.cold` tail-jumping to `supported()`
    # 2) `fast_caps_probe` jumping into interior `init_runtime_caps() + 5`
    hot_cold_tail_bad = (
        '.section .text.spin_loop_probe,"ax",@progbits\n'
        ".type spin_loop_probe, @function\n"
        "spin_loop_probe:\n"
        "  pause\n"
        "  ret\n"
        ".size spin_loop_probe, .-spin_loop_probe\n"
        '.section .text.fast_caps_probe,"ax",@progbits\n'
        ".type fast_caps_probe, @function\n"
        "fast_caps_probe:\n"
        "  movl $1, %eax\n"
        "  ret\n"
        ".size fast_caps_probe, .-fast_caps_probe\n"
        '.section .text.unlikely.fast_caps_probe,"ax",@progbits\n'
        ".type fast_caps_probe.cold, @function\n"
        "fast_caps_probe.cold:\n"
        "  jmp _ZN5theta4arch4avx29supportedEv\n"
        ".size fast_caps_probe.cold, .-fast_caps_probe.cold\n"
    )
    expect_disasm_rejection(
        audit_hot_inlining_disasm,
        assemble("hot_cold_tail_supported", hot_cold_tail_bad),
        f"{mode}:hot-cold-tail-supported",
        "Unapproved jmp relocation theta::arch::avx2::supported()",
    )
    hot_init_interior_bad = (
        '.section .text.spin_loop_probe,"ax",@progbits\n'
        ".type spin_loop_probe, @function\n"
        "spin_loop_probe:\n"
        "  pause\n"
        "  ret\n"
        ".size spin_loop_probe, .-spin_loop_probe\n"
        '.section .text.fast_caps_probe,"ax",@progbits\n'
        ".type fast_caps_probe, @function\n"
        "fast_caps_probe:\n"
        f"  jmp {init} + 5\n"
        ".size fast_caps_probe, .-fast_caps_probe\n"
    )
    expect_disasm_rejection(
        audit_hot_inlining_disasm,
        assemble("hot_init_interior", hot_init_interior_bad),
        f"{mode}:hot-init-interior",
        "Unapproved jmp relocation theta::arch::detail::init_runtime_caps()",
    )

    # Cross-section LOOP with `R_X86_64_PC8 .text.helper` (1-byte harmless fn @ 0,
    # vector_helper @ 1) — both negative & positive controls!
    cross_sec_loop = (
        f'.section .text.{init},"ax",@progbits\n'
        f".type {init}, @function\n"
        f"{init}:\n"
        "  movl $2, %ecx\n"
        "  loop vector_helper\n"
        "  ret\n"
        f".size {init}, .-{init}\n"
        '.section .text.helper,"ax",@progbits\n'
        ".type harmless, @function\n"
        "harmless:\n"
        "{first}"
        "  ret\n"
        ".size harmless, .-harmless\n"
        ".type vector_helper, @function\n"
        "vector_helper:\n"
        "{second}"
        "  ret\n"
        ".size vector_helper, .-vector_helper\n"
    )
    expect_disasm_rejection(
        scan_disasm_reachability,
        assemble("cross_sec_loop_bad", cross_sec_loop.format(first="", second=vector)),
        f"{mode}:cross-sec-loop-bad",
        "Non-baseline instruction in vector_helper",
    )
    scan_disasm_reachability(
        assemble("cross_sec_loop_good", cross_sec_loop.format(first=vector, second="")),
        f"{mode}:cross-sec-loop-good",
    )

    # Far indirect transfer controls (`48 ff 18` `lcallq *(%rax)` in CX16 &
    # `48 ff 28` `ljmpq *(%rax)` in hot probe — raw bytes assemble on both LLVM & GNU as)
    gate_lcall_bad = (
        ".text\n.type _Z13test_isa_gatePooo, @function\n_Z13test_isa_gatePooo:\n"
        "  .byte 0x48, 0xff, 0x18\n"
        "  jmp __atomic_compare_exchange_16\n"
        ".size _Z13test_isa_gatePooo, .-_Z13test_isa_gatePooo\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        assemble("cx16_lcall_indirect", gate_lcall_bad),
        f"{mode}:cx16-lcall-indirect",
        "Indirect call/jump forbidden",
    )
    hot_ljmp_bad = (
        '.section .text.spin_loop_probe,"ax",@progbits\n'
        ".type spin_loop_probe, @function\n"
        "spin_loop_probe:\n"
        "  pause\n"
        "  ret\n"
        ".size spin_loop_probe, .-spin_loop_probe\n"
        '.section .text.fast_caps_probe,"ax",@progbits\n'
        ".type fast_caps_probe, @function\n"
        "fast_caps_probe:\n"
        "  .byte 0x48, 0xff, 0x28\n"
        ".size fast_caps_probe, .-fast_caps_probe\n"
    )
    expect_disasm_rejection(
        audit_hot_inlining_disasm,
        assemble("hot_ljmp_indirect", hot_ljmp_bad),
        f"{mode}:hot-ljmp-indirect",
        "Out-of-function or unresolved ljmp",
    )

    # Rseq callee interior decoder call (`decode_linux_rseq_caps_impl + 5`) rejection
    probe_sym = "_ZN5theta4arch6detail24probe_linux_rseq_runtimeEv"
    decoder_sym = "_ZN5theta4arch6detail27decode_linux_rseq_caps_implEjlbb"
    rseq_callee_tpl = (
        f'.section .text.{init},"ax",@progbits\n'
        f".type {init}, @function\n"
        f"{init}:\n"
        f"  call {probe_sym}\n"
        "  ret\n"
        f".size {init}, .-{init}\n"
        f'.section .text.{probe_sym},"ax",@progbits\n'
        f".type {probe_sym}, @function\n"
        f"{probe_sym}:\n"
        "  call {target}\n"
        "  ret\n"
        f".size {probe_sym}, .-{probe_sym}\n"
    )
    audit_rseq_runtime_callee_disasm(
        assemble(
            "rseq_decoder_entry_good",
            rseq_callee_tpl.format(target=decoder_sym),
            demangle=False,
        ),
        f"{mode}:rseq-decoder-entry-good",
        has_rseq_hdr=True,
    )
    expect_disasm_rejection(
        lambda d, lbl: audit_rseq_runtime_callee_disasm(d, lbl, has_rseq_hdr=True),
        assemble(
            "rseq_decoder_interior_bad",
            rseq_callee_tpl.format(target=f"{decoder_sym} + 5"),
            demangle=False,
        ),
        f"{mode}:rseq-decoder-interior-bad",
        "Non-entrypoint or unapproved decoder relocation",
    )

    # Legacy non-VEX / non-EVEX SSE4.2, SSSE3 & SERIALIZE instructions inside init_runtime_caps
    for legacy_name, legacy_asm in (
        ("legacy_crc32", "  crc32q %rsi, %rax\n"),
        ("legacy_pshufb", "  pshufb %xmm1, %xmm0\n"),
        ("legacy_serialize", "  .byte 0x0f, 0x01, 0xe8\n"),
    ):
        legacy_body = (
            ".text\n"
            f".type {init}, @function\n"
            f"{init}:\n"
            f"{legacy_asm}"
            "  ret\n"
            f".size {init}, .-{init}\n"
        )
        expect_disasm_rejection(
            scan_disasm_reachability,
            assemble(legacy_name, legacy_body),
            f"{mode}:{legacy_name}",
            "Non-baseline instruction",
        )

    gate = "_Z13test_isa_gatePooo"
    gate_header = f".text\n.type {gate}, @function\n{gate}:\n"
    gate_bad = (
        gate_header + "  jne bad_local\n"
        "  jmp __atomic_compare_exchange_16\n"
        f".size {gate}, .-{gate}\n"
        ".type bad_local, @function\n"
        "bad_local:\n"
        "  ud2\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        assemble("cx16_outside_gate", gate_bad),
        f"{mode}:cx16-outside-gate",
        "Out-of-gate conditional branch",
    )
    gate_rexw_indirect = (
        gate_header + "  .byte 0x48, 0xff, 0xe0\n"
        "  jmp __atomic_compare_exchange_16\n"
        f".size {gate}, .-{gate}\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        assemble("cx16_rexw_indirect", gate_rexw_indirect),
        f"{mode}:cx16-rexw-indirect",
        "Indirect call/jump forbidden",
    )
    gate_interior_reloc = (
        gate_header + "  jmp __atomic_compare_exchange_16 + 5\n"
        f".size {gate}, .-{gate}\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        assemble("cx16_interior_reloc", gate_interior_reloc),
        f"{mode}:cx16-interior-reloc",
        "Non-entrypoint or unapproved atomic relocation",
    )
    # Named relocation with nonzero destination offset (`jmp helper + 1` -> `helper-0x3`
    # skipping 1-byte `ret` at `helper` and landing on `vaddps` in `adj_vec`)
    named_offset_reloc_bad = (
        f'.section .text.{init},"ax",@progbits\n'
        f".type {init}, @function\n"
        f"{init}:\n"
        "  jmp helper + 1\n"
        f".size {init}, .-{init}\n"
        '.section .text.helper_pair,"ax",@progbits\n'
        ".globl helper\n"
        ".type helper, @function\n"
        "helper:\n"
        "  ret\n"
        ".size helper, .-helper\n"
        ".type adj_vec, @function\n"
        "adj_vec:\n"
        f"{vector}"
        "  ret\n"
        ".size adj_vec, .-adj_vec\n"
    )
    expect_disasm_rejection(
        scan_disasm_reachability,
        assemble("named_offset_reloc_bad", named_offset_reloc_bad),
        f"{mode}:named-offset-reloc-bad",
        "Non-baseline instruction in adj_vec",
    )

    # Sized-function controls with interior non-function labels (`inner:`)
    cx16_interior_label_bad = (
        f".text\n.type {gate}, @function\n{gate}:\n"
        "  call __atomic_compare_exchange_16\n"
        "inner_gate_lbl:\n"
        "  jne bad_local\n"
        "  ret\n"
        f".size {gate}, .-{gate}\n"
        ".type bad_local, @function\n"
        "bad_local:\n"
        "  ud2\n"
        ".size bad_local, .-bad_local\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        assemble("cx16_interior_label_bad", cx16_interior_label_bad),
        f"{mode}:cx16-interior-label-bad",
        "Out-of-gate conditional branch",
    )
    hot_interior_label_bad = (
        '.section .text.spin_loop_probe,"ax",@progbits\n'
        ".type spin_loop_probe, @function\n"
        "spin_loop_probe:\n"
        "  pause\n"
        "  ret\n"
        ".size spin_loop_probe, .-spin_loop_probe\n"
        '.section .text.fast_caps_probe,"ax",@progbits\n'
        ".type fast_caps_probe, @function\n"
        "fast_caps_probe:\n"
        "  movl $1, %eax\n"
        "inner_caps_lbl:\n"
        "  jmp _ZN5theta4arch4avx29supportedEv\n"
        ".size fast_caps_probe, .-fast_caps_probe\n"
    )
    expect_disasm_rejection(
        audit_hot_inlining_disasm,
        assemble("hot_interior_label_bad", hot_interior_label_bad),
        f"{mode}:hot-interior-label-bad",
        "Unapproved jmp relocation theta::arch::avx2::supported()",
    )

    # Transactional abort branch (`xbegin bad_local`) controls in CX16 & hot-inlining
    cx16_xbegin_bad = (
        f".text\n.type {gate}, @function\n{gate}:\n"
        "  xbegin bad_local\n"
        "  jmp __atomic_compare_exchange_16\n"
        f".size {gate}, .-{gate}\n"
        ".type bad_local, @function\n"
        "bad_local:\n"
        "  ud2\n"
        ".size bad_local, .-bad_local\n"
    )
    expect_disasm_rejection(
        audit_cx16_guarded_disasm,
        assemble("cx16_xbegin_bad", cx16_xbegin_bad),
        f"{mode}:cx16-xbegin-bad",
        "Out-of-gate conditional branch",
    )
    hot_xbegin_bad = (
        '.section .text.spin_loop_probe,"ax",@progbits\n'
        ".type spin_loop_probe, @function\n"
        "spin_loop_probe:\n"
        "  pause\n"
        "  ret\n"
        ".size spin_loop_probe, .-spin_loop_probe\n"
        '.section .text.fast_caps_probe,"ax",@progbits\n'
        ".type fast_caps_probe, @function\n"
        "fast_caps_probe:\n"
        "  xbegin bad_caps_abort\n"
        "  ret\n"
        ".size fast_caps_probe, .-fast_caps_probe\n"
        ".type bad_caps_abort, @function\n"
        "bad_caps_abort:\n"
        "  ud2\n"
        ".size bad_caps_abort, .-bad_caps_abort\n"
    )
    expect_disasm_rejection(
        audit_hot_inlining_disasm,
        assemble("hot_xbegin_bad", hot_xbegin_bad),
        f"{mode}:hot-xbegin-bad",
        "Out-of-function or unresolved xbegin",
    )

    gate_good = (
        gate_header + "  je .Lgate_return\n"
        "  call __atomic_compare_exchange_16\n"
        ".Lgate_return:\n"
        "  ret\n"
        f".size {gate}, .-{gate}\n"
    )
    audit_cx16_guarded_disasm(
        assemble("cx16_local_branch", gate_good), f"{mode}:cx16-local-branch"
    )


def check_compiler(compiler: str, mode: str, src_dir: Path, bin_dir: Path) -> None:
    bin_dir.mkdir(parents=True, exist_ok=True)
    ver_line = subprocess.check_output([compiler, "--version"], text=True).splitlines()[
        0
    ]
    print(f"[{mode}] active compiler: {ver_line} ({compiler})", flush=True)
    env = dict(os.environ)
    env["NIX_HARDENING_ENABLE"] = ""
    env["NIX_HARDENING_ENABLE_x86_64_unknown_linux_gnu"] = ""
    if compiler.startswith(("/usr/", "/bin/")):
        for k in list(env):
            if k.startswith("NIX_") or k in {
                "LD_LIBRARY_PATH",
                "LIBRARY_PATH",
                "CPLUS_INCLUDE_PATH",
                "C_INCLUDE_PATH",
                "CPATH",
            }:
                env.pop(k, None)
        env["PATH"] = "/usr/bin:/bin"
    run_env = dict(env)

    common = [
        "-std=c++23",
        "-O3",
        "-Wall",
        "-Wextra",
        "-Wpedantic",
        "-Werror",
        "-Wundef",
        "-DTHETA_STANDALONE_ODR_MAIN=1",
        f"-I{src_dir / 'include'}",
        f"-I{src_dir / 'tests'}",
    ]
    base_flags = ["-march=x86-64"]
    avx2_flags = ["-march=x86-64-v3", "-mpclmul", "-maes"]
    lto_flags = ["-flto", "-Wodr", "-Werror=odr"]

    # Real compiled C++ regression for 10-byte `movabs $0x58f8c50000000000, %rax`
    # whose trailing immediate bytes (`c5 f8 58`) wrap onto an objdump continuation line.
    movabs_src = bin_dir / "movabs_wrap_reg.cpp"
    movabs_o = bin_dir / "movabs_wrap_reg.o"
    movabs_src.write_text(
        "// FILENAME: movabs_wrap_reg.cpp\n"
        "#include <cstdint>\n"
        "#include <theta/arch/detail/defs.hpp>\n"
        "THETA_PUSH_X86_BASELINE_TARGET\n"
        "std::uint64_t movabs_vex_like_imm_probe(std::uint64_t x) noexcept {\n"
        "  return 0x58f8c50000000000ULL ^ x;\n"
        "}\n"
        "THETA_POP_X86_BASELINE_TARGET\n",
        encoding="utf-8",
    )
    run_cmd(
        [compiler, *common, *avx2_flags, "-c", str(movabs_src), "-o", str(movabs_o)],
        env,
        f"{mode}:movabs-wrap-compile",
    )
    scan_disasm_reachability(
        disassemble(movabs_o, env, f"{mode}:movabs-wrap-disasm"),
        f"{mode}:movabs-wrap-audit",
        extra_roots=("movabs_vex_like_imm_probe(",),
    )
    check_assembled_disasm_controls(compiler, env, bin_dir, mode)

    # Probe -march=diamondrapids support
    dmr_probe_src = bin_dir / "dmr_probe.cpp"
    dmr_probe_o = bin_dir / "dmr_probe.o"
    dmr_probe_src.write_text("int x = 0;\n", encoding="utf-8")
    dmr_proc = subprocess.run(
        [
            compiler,
            "-march=diamondrapids",
            "-c",
            str(dmr_probe_src),
            "-o",
            str(dmr_probe_o),
        ],
        check=False,
        env=env,
        capture_output=True,
        text=True,
    )
    has_dmr = dmr_proc.returncode == 0

    test_cpp = src_dir / "tests" / "mixed_flags_odr_test.cpp"
    avx2_cpp = src_dir / "tests" / "mixed_flags_odr_avx2.cpp"

    base_o = bin_dir / "base.o"
    avx2_o = bin_dir / "avx2.o"
    run_cmd(
        [compiler, *common, *base_flags, "-c", str(test_cpp), "-o", str(base_o)],
        env,
        f"{mode}:compile-base",
    )
    run_cmd(
        [compiler, *common, *avx2_flags, "-c", str(avx2_cpp), "-o", str(avx2_o)],
        env,
        f"{mode}:compile-avx2",
    )

    bin_base_first = bin_dir / "mixed_base_first"
    bin_avx2_first = bin_dir / "mixed_avx2_first"
    run_cmd(
        [compiler, *common, str(base_o), str(avx2_o), "-o", str(bin_base_first)],
        env,
        f"{mode}:link-base-first",
    )
    run_cmd(
        [compiler, *common, str(avx2_o), str(base_o), "-o", str(bin_avx2_first)],
        env,
        f"{mode}:link-avx2-first",
    )

    audit_cold_probe_reachability(bin_base_first, env, f"{mode}:base-first")
    audit_cold_probe_reachability(bin_avx2_first, env, f"{mode}:avx2-first")
    run_cmd([str(bin_base_first)], run_env, f"{mode}:run-base-first")
    run_cmd([str(bin_avx2_first)], run_env, f"{mode}:run-avx2-first")

    # LTO + -Wodr -Werror=odr check
    base_lto_o = bin_dir / "base_lto.o"
    avx2_lto_o = bin_dir / "avx2_lto.o"
    bin_lto = bin_dir / "mixed_lto"
    run_cmd(
        [
            compiler,
            *common,
            *lto_flags,
            *base_flags,
            "-c",
            str(test_cpp),
            "-o",
            str(base_lto_o),
        ],
        env,
        f"{mode}:compile-base-lto",
    )
    run_cmd(
        [
            compiler,
            *common,
            *lto_flags,
            *avx2_flags,
            "-c",
            str(avx2_cpp),
            "-o",
            str(avx2_lto_o),
        ],
        env,
        f"{mode}:compile-avx2-lto",
    )
    run_cmd(
        [
            compiler,
            *common,
            *lto_flags,
            str(avx2_lto_o),
            str(base_lto_o),
            "-o",
            str(bin_lto),
        ],
        env,
        f"{mode}:link-lto",
    )
    audit_cold_probe_reachability(bin_lto, env, f"{mode}:lto")
    run_cmd([str(bin_lto)], run_env, f"{mode}:run-lto")

    # Diamond Rapids APX + AVX10.2 check
    if has_dmr:
        dmr_base_o = bin_dir / "dmr_base.o"
        dmr_enh_o = bin_dir / "dmr_enh.o"
        bin_dmr = bin_dir / "mixed_dmr"
        run_cmd(
            [
                compiler,
                *common,
                "-DTHETA_DIAMONDRAPIDS_MODE=1",
                *base_flags,
                "-c",
                str(test_cpp),
                "-o",
                str(dmr_base_o),
            ],
            env,
            f"{mode}:compile-dmr-base",
        )
        run_cmd(
            [
                compiler,
                *common,
                "-DTHETA_DIAMONDRAPIDS_MODE=1",
                "-march=diamondrapids",
                "-c",
                str(avx2_cpp),
                "-o",
                str(dmr_enh_o),
            ],
            env,
            f"{mode}:compile-dmr-enh",
        )
        run_cmd(
            [compiler, *common, str(dmr_enh_o), str(dmr_base_o), "-o", str(bin_dmr)],
            env,
            f"{mode}:link-dmr",
        )
        audit_cold_probe_reachability(bin_dmr, env, f"{mode}:dmr")
        run_cmd([str(bin_dmr)], run_env, f"{mode}:run-dmr")

    common_plain = [
        f for f in common if not f.startswith("-DTHETA_STANDALONE_ODR_MAIN")
    ]
    check_hot_inlining_under_v3(compiler, common_plain, env, bin_dir, mode)
    check_isa_gate_controls(compiler, common_plain, env, bin_dir, mode, has_dmr)
    check_tsan_and_rseq_odr(
        compiler, common_plain, lto_flags, env, run_env, bin_dir, mode
    )
    if mode == "clang":
        check_darwin_arm64_freestanding(compiler, src_dir, env, bin_dir)


@contextmanager
def build_workspace(build_dir: Path) -> Iterator[Path]:
    build_dir.mkdir(parents=True, exist_ok=True)
    work_dir = Path(tempfile.mkdtemp(prefix="odr_check_", dir=build_dir))
    try:
        yield work_dir
    finally:
        shutil.rmtree(work_dir, ignore_errors=True)


def self_test_safe_builddir() -> None:
    with tempfile.TemporaryDirectory() as base:
        build_dir = Path(base) / "caller_build"
        build_dir.mkdir()
        sentinel = build_dir / "sentinel.txt"
        original = b"keep this file\n"
        sentinel.write_bytes(original)

        with build_workspace(build_dir) as work_dir:
            assert work_dir.parent == build_dir and work_dir != build_dir
            (work_dir / "scratch.txt").write_bytes(b"temporary\n")
        assert not work_dir.exists()
        assert sentinel.is_file()
        assert sentinel.read_bytes() == original


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--mode", choices=["clang", "gcc"], default=None)
    parser.add_argument("--compiler", "--cxx", dest="cxx", default="")
    parser.add_argument("--src-dir", type=Path, default=None)
    parser.add_argument(
        "--bin-dir", "--build-dir", dest="build_dir", type=Path, default=None
    )
    args = parser.parse_args()

    if args.self_test:
        self_test_scanner()
        self_test_safe_builddir()
        print(
            "[SELF-TEST PASS] duplicate-<helper> 0x401003(reject)/0x401008(accept), "
            "CX16 -extra-0x4/+0x4 rejection, -mmovrs probe skip/fatal gate, "
            "rseq rc 0/77 wrapper gate, quote/comma-aware TSAN_OPTIONS, and safe builddir"
        )
        return 0
    if args.src_dir is None or args.build_dir is None:
        parser.error("--src-dir and --bin-dir/--build-dir are required")

    cxx = args.cxx.strip()
    if args.mode == "gcc" and (not cxx or "NOTFOUND" in cxx):
        sys_gxx = Path("/usr/bin/g++")
        cxx = (
            str(sys_gxx) if (sys_gxx.is_file() and os.access(sys_gxx, os.X_OK)) else ""
        )

    if not cxx or "NOTFOUND" in cxx or not shutil.which(cxx):
        if args.mode == "gcc":
            print("Skipping GCC mixed-flags check: g++ not available in environment.")
            return 77
        raise RuntimeError(f"Requested compiler not found: {args.cxx!r}")

    primary_mode = args.mode
    if primary_mode is None:
        ver_out = subprocess.check_output([cxx, "--version"], text=True).lower()
        primary_mode = "clang" if "clang" in ver_out else "gcc"

    self_test_scanner()
    self_test_safe_builddir()
    src_dir = args.src_dir.resolve()

    with build_workspace(args.build_dir.resolve()) as work_dir:
        if args.mode is not None:
            check_compiler(cxx, primary_mode, src_dir, work_dir)
        else:
            check_compiler(cxx, primary_mode, src_dir, work_dir / primary_mode)
            if primary_mode == "clang":
                sys_gxx = Path("/usr/bin/g++")
                if sys_gxx.is_file() and os.access(sys_gxx, os.X_OK):
                    check_compiler(str(sys_gxx), "gcc", src_dir, work_dir / "gcc")

    return 0


if __name__ == "__main__":
    sys.exit(main())

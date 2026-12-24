#!/usr/bin/env python3
"""Is the whole audio path in RAM? Reads llvm-objdump -d of the linked firmware.

  tools/check_audio_ram.py disassembly.txt

The audio interrupt must not need flash: the SDK asks for audio code "and every
callee" to be safe while flash is being written. Starts at vs_render, follows
every call, and fails on a call to flash or a flash address in the code."""
import re, sys

FLASH = range(0x02000120, 0x02100000)      # the ROM region in the SDK's linker.ld.in
RAM = range(0x01c00000, 0x01c80000)
ROOT = "vs_render"


def main():
    funcs, name = {}, None
    for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
        head = re.match(r"([A-Za-z_][\w.$]*):\s*$", line)
        if head:
            name = head[1]
            funcs[name] = []
            continue
        ins = re.match(r"\s*([0-9a-f]+):\s+(.*)", line)
        if ins and name:
            funcs[name].append((int(ins[1], 16), ins[2]))
        elif name and funcs[name]:         # objdump puts some targets on the next line
            at, text = funcs[name][-1]
            funcs[name][-1] = (at, text + " " + line.strip())
    start = {body[0][0]: n for n, body in funcs.items() if body}
    if ROOT not in funcs:
        sys.exit(f"{ROOT} is not in the disassembly")
    bad, seen, todo = [], set(), [ROOT]
    while todo:
        fn = todo.pop()
        if fn in seen:
            continue
        seen.add(fn)
        if funcs[fn][0][0] not in RAM:
            bad.append(f"{fn} itself is at {funcs[fn][0][0]:#x}")
            continue
        for at, text in funcs[fn]:
            # "call -2240 <env_run : 1c0140a >"; a tail call is a goto to another function
            m = re.search(r"\b(?:call|goto)\s+-?\d+\s*(?:}\s*)?<([^>:]*?)(?:\+0x[0-9A-Fa-f]+)?\s*:\s*([0-9a-f]+)\s*>", text)
            if m:
                to = int(m[2], 16)
                if to in FLASH:
                    bad.append(f"{fn} ({at:#x}) calls {m[1].strip()} in flash")
                elif to in start:
                    todo.append(start[to])
            elif re.search(r"\bcall\s+-?\d", text):
                bad.append(f"{fn} ({at:#x}): cannot tell where this call goes: {text}")
            m = re.search(r"\br\d+ = (\d+)\b", text)
            if m and int(m[1]) in FLASH:
                bad.append(f"{fn} ({at:#x}) uses flash address {int(m[1]):#x} (or a number that looks like one)")
    print(f"audio path: {len(seen)} functions: {' '.join(sorted(seen))}")
    if bad:
        sys.exit("NOT all in RAM:\n  " + "\n  ".join(bad))
    print("all in RAM, no calls to flash")


main()

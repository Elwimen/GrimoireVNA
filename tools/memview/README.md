# The memory viewer

An interactive map of what the firmware puts where: addresses, functions, variables, constants, who
uses what, and how deep the stacks can go. It reads the current build and follows it: build again
and the open page shows the new one, with what grew and shrank.

```
pip install -r tools/requirements.txt      # pyelftools, once
make -C firmware
python3 tools/memview/memview.py           # opens http://127.0.0.1:8765/
```

`--baseline DIR` compares with a copy of an older `firmware/build`; `--port`, `--no-browser`, `--build DIR`.

| View | Answers |
|---|---|
| Map | What sits at each address, to scale. The selected symbol's users and what it uses are outlined |
| What eats it | Folders, files and symbols of a region by size |
| Stack | The deepest chain of calls of each thread and of the interrupts, against the stack's size |
| Symbols | Every symbol, sortable: biggest in RAM, biggest frames, functions by RAM they touch, variables no code names |
| Heap | Who allocates while running (nobody, today) |
| Linker constants | Region limits and sizes |
| Changes | Since the build before |

## Where the numbers come from

The map file (places and sizes), the ELF (symbols, types, source lines, bytes), the object files'
relocations (who calls and uses what), gcc's `.su` files (each function's stack frame) and the
disassembly (library functions' frames, calls through a pointer). `check.py` holds them against the
build; run it after changing the analysis or `config.json`.

## The stack figures are an upper limit

A chain may be one that never happens. Calls through a pointer are followed by the rules in
`config.json`: a table's type and member (the entry comes from the machine code), or names. A new
table of functions needs a rule; until then the Stack view says "at least" and names the function.
Interrupts of different priority can stack up on each other; the view shows the deepest single one.
"Uses" means the code names the variable: what is reached only through a pointer does not show.
